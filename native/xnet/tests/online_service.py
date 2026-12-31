"""A small internet with a made-up online service: two servers, and a home router in front of each console. No name, address or key in here is a real
one; the tickets are those of native/xnet/console/online_client.cpp.

A home router lets a packet in only if its console has sent something to that sender before. So two consoles behind such routers cannot begin to talk
by themselves: the server of the logon passes an invitation on, as src/xnet/README.md says."""
import struct

import ciphers
from machines import IP, Neighbor, address, udp_packet
from native_console import NEVER

CHANNELS = 3074
PRESENCE, PROBE = 1, 20                     # numbers of services
# messages, k_message_... in xnet.h
ASK_SERVER, ANSWER_SERVER, ASK_DIRECT, ANSWER_DIRECT = 0x5802, 0x5803, 0x5808, 0x5809
CLOSE, ALIVE, TELL_PRESENCE, PASS_ON, RENEW, RENEWED, PROBE_IN_CHANNEL, PROBE_ANSWER, NOTICES, CHALLENGE_ANSWER, ECHO, ECHO_ANSWER = (
    0x5300, 0x5301, 0x5302, 0x5304, 0x5305, 0x5306, 0x5307, 0x5308, 0x5309, 0x530a, 0x530b, 0x530c)
NUMBER, TICKET, TICKET_ANSWER, CHALLENGE = 0x5880, 0x5882, 0x5883, 0x5887       # the parts of the messages above, k_attribute_... in xnet.h
SIGNED = {ASK_SERVER: 0x7c, ASK_DIRECT: 0x20}       # so many bytes of a question lie in front of its ticket, which has their digest
TIMES = 300, 20                                     # seconds: when a silent channel is lost, and when it says that it is still there
CHALLENGE_SIZE = 0x118                              # without code and without a sector of the disc


def attributes(message):
    """The parts of a message: type -> content."""
    found, at = {}, 0
    while at < len(message):
        kind, size = struct.unpack_from('<HH', message, at)
        found[kind] = message[at + 4:at + size]
        at += size
    return found


def attribute(kind, content):
    return struct.pack('<HH', kind, 4 + len(content)) + content


def session_key(service):
    return bytes(service * 16 + i & 0xff for i in range(16))


class Internet:
    """Brings UDP packets to whoever has the address."""

    def __init__(self):
        self.hosts = {}
        self.consoles = {}                  # number of a console -> the server of its logon, and its channel to that

    def add(self, host, public_address):
        host.public_address, host.internet = address(public_address), self
        self.hosts[host.public_address] = host
        return host

    def send(self, source, source_port, target, target_port, data, time):
        host = self.hosts.get(target)
        return host.from_internet(source, source_port, target_port, data, time) if host else []

    def due(self):
        """When a server wants to do something by itself."""
        return min((host.wakes_at for host in self.hosts.values() if isinstance(host, Server)), default=NEVER)

    def wake(self, time):
        return [frame for host in self.hosts.values() if isinstance(host, Server) and host.wakes_at <= time for frame in host.wake(time)]


class HomeRouter(Neighbor):
    """The router of one console. another_port: it gives each target a port of its own. closed: it lets nobody in who was not asked."""

    def __init__(self, name, own_mac, own_address, cable, another_port=False, closed=True):
        super().__init__(name, own_mac, own_address)
        self.cable, self.another_port, self.closed = cable, another_port, closed
        self.ports, self.asked = {}, set()  # (address, port of the console, target) -> port outside; (port outside, address, port of the target)

    @property
    def due(self):
        return self.internet.due()

    def wake(self, time):
        return self.internet.wake(time)

    def receive_ip(self, frame, time):
        if frame[:6] != self.mac or frame[23] != 17:
            return []
        size = 14 + (frame[14] & 15) * 4
        source, target = frame[26:30], frame[30:34]
        source_port, target_port, length = struct.unpack_from('>HHH', frame, size)
        key = source, source_port, target if self.another_port else None
        port = self.ports.setdefault(key, 40001 + len(self.ports))
        self.asked.add((port, target, target_port))
        return self.internet.send(self.public_address, port, target, target_port, frame[size + 8:size + length], time)

    def from_internet(self, source, source_port, target_port, data, time):
        if self.closed and (target_port, source, source_port) not in self.asked:
            return []
        for (inside, port, _), outside in self.ports.items():
            if outside == target_port and inside in self.known:
                return [(self, self.frame(self.known[inside], IP, udp_packet(source, source_port, inside, port, data)))]
        return []


class Channel:
    """A channel to one console, as the server has it."""

    def __init__(self, number, console, place):
        self.index, self.console, self.place = bytes([0, 0, number, 7]), console, place         # `place`: its address and port
        self.sent, self.keys, self.remote_index, self.received = 0, None, None, []


class Server:
    """A server of the online service. services: for which it has tickets. with_challenge: at the logon it asks a question first. direct_key: the program
    knows this key of the server."""
    wakes_at = NEVER                        # when it wants to do something by itself, with wake(time)
    echoes = True                           # whether its answer to an echo gets through

    def __init__(self, services, with_challenge=False, direct_key=None):
        self.services, self.with_challenge, self.direct_key, self.channels = services, with_challenge, direct_key, {}
        self.private = int.from_bytes(bytes(range(96)), 'little')
        self.log = []                       # what the consoles have said in their channels: (console, type, content)

    def from_internet(self, source, source_port, target_port, data, time):
        if data[:4] == bytes(4):
            answers = self.open_message(source, source_port, data[4:])
        else:
            channel = self.channels.get(bytes([0]) + data[1:4])
            found = self.unprotect(channel, data) if channel else None
            if found is None or found[0] in channel.received:
                return []
            channel.received.append(found[0])
            channel.place = source, source_port
            answers = self.in_channel(channel, *found, time)
        return self.sent_out(answers, time)

    def unprotect(self, channel, data):
        """The number of a packet and what is in it, or None if its digest is wrong."""
        return ciphers.unprotect(channel.keys, data)

    def in_channel(self, channel, number, content, time):
        return self.message(channel, number, content, time)

    def sent_out(self, answers, time):
        """Sends packets for (place, bytes) through the internet."""
        made = []
        for place, packet in answers:
            made += self.internet.send(self.public_address, CHANNELS, *place, packet, time)
        return made

    def say(self, channel, kind, content=b''):
        """A message through a channel."""
        channel.sent += 1
        return channel.place, ciphers.protect(channel.keys, channel.remote_index, channel.sent, attribute(kind, content))

    # ---- opening a channel

    def read_ticket(self, ticket, signed):
        """Reads the ticket that goes with a question, whose digest it has. Returns the number of the console, the service, the key of the ticket, and a
        function that makes the answer to the ticket with the digest of ours in it; or None if something is wrong."""
        console, moment, signature = struct.unpack('<I8s20s', ticket)
        service = next((s for s in self.services if signature == ciphers.digest(session_key(s), moment, ciphers.digest(session_key(s), signed))), None)
        return None if service is None else (console, service, session_key(service), lambda digest: moment + digest)

    def open_message(self, source, source_port, message):
        """Answers a question for a channel. One that is not good gets no answer."""
        kind, = struct.unpack_from('<H', message)
        parts = attributes(message)
        if kind not in SIGNED or TICKET not in parts:
            return []
        found = self.read_ticket(parts[TICKET], message[:SIGNED[kind]])
        if found is None:
            return []
        console, service, key, reply_with = found
        index, nonce = struct.unpack_from('<4s8s', message, 8 if kind == ASK_SERVER else 16)
        channel = self.channel_for(console, nonce)
        channel.place, channel.remote_index = (source, source_port), index
        if kind == ASK_SERVER:
            answer = self.answer_with_exchange(channel, key, parts[NUMBER], struct.unpack_from('<H', message, 6)[0])
        else:
            answer = self.answer_with_known_key(channel, key, message[8:16])
        answer += attribute(TICKET_ANSWER, reply_with(ciphers.digest(key, answer)))
        if service == PRESENCE:
            self.internet.consoles[console] = self, channel
        return [(channel.place, bytes(4) + answer)]

    def channel_for(self, console, nonce):
        """The channel for a question with this random number: a new one, or for the same question once more that with the same numbers."""
        channel = next((c for c in self.channels.values() if c.console == console and c.nonce == nonce), None)
        if channel is None:
            number = len(self.channels) + 1
            channel = Channel(number, console, None)
            channel.nonce, channel.answer_nonce = nonce, bytes([number] * 8)
            self.channels[channel.index] = channel
        return channel

    def answer_with_exchange(self, channel, key, number, wants_challenge):
        """Makes the keys of a channel from the ticket's key and an exchange of public numbers, as two consoles do. Returns the answer up to its ticket: it
        also says from where the console's packets seem to come."""
        shared = pow(int.from_bytes(number, 'little'), self.private, ciphers.PRIME).to_bytes(96, 'little')
        numbers = channel.nonce + channel.answer_nonce
        channel.keys = ciphers.ChannelKeys(key, shared, numbers, 24)
        address, port = channel.place
        seen = bytes([channel.console + 1] * 20) + address + struct.pack('>H', port) + struct.pack('<HHH', *TIMES, 0)

        def secret(content):
            return ciphers.cipher(True, channel.keys.whole_send_key, channel.answer_nonce, content)
        answer = struct.pack('<HHHH4s4s', ANSWER_SERVER, 0x40, 0, 2, channel.remote_index, channel.index) + numbers + secret(seen)
        answer += attribute(NUMBER, pow(2, self.private, ciphers.PRIME).to_bytes(96, 'little'))
        return answer + (attribute(CHALLENGE, secret(bytes(CHALLENGE_SIZE))) if self.with_challenge and wants_challenge else b'')

    def answer_with_known_key(self, channel, key, key_id):
        """The same with a key that the program knows: half of it comes from that key, and half from the ticket. Returns the answer up to its ticket."""
        known = ciphers.digest(self.direct_key, key_id, self.direct_key)[:16]
        numbers = channel.nonce + channel.answer_nonce
        channel.keys = ciphers.ChannelKeys(known, key, numbers, 8)
        return (struct.pack('<HHHH4s4s', ANSWER_DIRECT, 0x24, 0, 1, channel.remote_index, channel.index) + numbers + struct.pack('<HH', *TIMES))

    # ---- what comes through a channel

    def message(self, channel, number, message, time):
        kind, _ = struct.unpack_from('<HH', message)
        content = message[4:]
        self.log.append((channel.console, kind, content))
        if kind == CLOSE:
            del self.channels[channel.index]
        elif kind == ECHO:
            return [self.say(channel, ECHO_ANSWER)] if self.echoes else []
        elif kind == CHALLENGE_ANSWER:      # the answer is taken as it is: the first packet of the server says that the logon is done
            return [self.say(channel, ALIVE)]
        elif kind == RENEW:
            return [self.say(channel, RENEWED, content[4:12])]
        elif kind == TELL_PRESENCE and channel.console in self.internet.consoles and self.internet.consoles[channel.console][1] is channel:
            # confirms the news, and tells one of its own: a notice for the user, with the stamp 1 and one dword at place 0
            user = content[5:13] if len(content) > 4 else struct.pack('<Q', 100 + channel.console)
            return [self.say(channel, NOTICES, struct.pack('<I8sIII', number, user, 0x101, 0x1234, 0))]
        elif kind == PASS_ON:
            other = self.internet.consoles.get(content[0] - 1)
            return [self.say(other[1], PASS_ON, bytes([channel.console + 1] * 20) + content[20:])] if other else []
        elif kind == PROBE_IN_CHANNEL:
            set_id, target, probe, flags = struct.unpack_from('<8sHBB', content)
            if flags & 2:                   # only the data is wanted
                return [self.say(channel, PROBE_ANSWER, struct.pack('<8sHBBII', set_id, target, probe, 4, 0, 0) + b'a server')]
            return [self.say(channel, PROBE_ANSWER, struct.pack('<8sHBBII', set_id, target, probe, flags & 1, 100, 150))]
        return []
