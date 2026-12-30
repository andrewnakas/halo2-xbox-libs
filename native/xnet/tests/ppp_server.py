"""A made-up server for connections by PPP over Ethernet (RFC 2516, 1661, 1332, 1334 and 1994). Behind it is a name server; other packets that come
through a connection are lost."""
import hashlib
import struct

from machines import NameServer, Udp, address, udp_packet
from world import Machine

SEARCH, SESSION = 0x8863, 0x8864            # kinds of packets
WHO_IS_THERE, OFFER, OPEN, OPENED, CLOSED = 0x09, 0x07, 0x19, 0x65, 0xa7          # codes of the search, RFC 2516, and its tags:
SERVICE, SERVER_NAME, OF_THE_CONSOLE, COOKIE = 0x0101, 0x0102, 0x0103, 0x0104
LINK, ADDRESSES, PLAIN, DIGEST, IP = 0xc021, 0x8021, 0xc023, 0xc223, 0x0021       # the protocols of a session
REQUEST, ACK, NAK, REJECT, ECHO, ECHO_ANSWER = 1, 2, 3, 4, 9, 10                  # codes of LINK and ADDRESSES; PLAIN has the first three, too
CHALLENGE, RESPONSE, RIGHT, WRONG = 1, 2, 3, 4                                    # codes of DIGEST


def options_of(data):
    """The options of a message: a list of (type, value)."""
    found, at = [], 0
    while at < len(data):
        found.append((data[at], data[at + 2:at + data[at + 1]]))
        at += data[at + 1]
    return found


def made_of(options):
    return b''.join(bytes([kind, 2 + len(value)]) + value for kind, value in options)


class PppServer(Machine):
    """users: name -> password. plain: it wants the password as it is, else a digest of it. silent_after: it says nothing more after this time."""
    name = 'ppp server'
    challenge = bytes(range(16))

    def __init__(self, own_mac, users, names, plain=False, silent_after=None):
        self.mac, self.users, self.plain, self.silent_after = own_mac, users, plain, silent_after
        self.session, self.number = 0x1234, 0
        self.names = NameServer(own_mac, names)
        self.gives = {3: address('203.0.113.7'), 0x81: address('203.0.113.53'), 0x83: address('203.0.113.54')}      # the address, and two name servers
        # what the server itself wants for the link: an option that the console does not know, so that it refuses it; the largest packet; how the password
        # comes; and a number by which a side recognizes its own packets
        self.wants = [(7, b''), (1, struct.pack('>H', 1492)), (3, b'\xc0\x23' if plain else b'\xc2\x23\x05'), (5, b'\x01\x02\x03\x04')]
        self.agreed = {LINK: set(), ADDRESSES: set()}       # who has agreed to the options of the other side

    def receive(self, frame, time):
        kind, = struct.unpack_from('>H', frame, 12)
        if kind not in (SEARCH, SESSION) or (self.silent_after is not None and time > self.silent_after):
            return []
        self.console = frame[6:12]
        code, session, size = struct.unpack_from('>xBHH', frame, 14)
        data = frame[20:20 + size]
        answers = self.search(code, data) if kind == SEARCH else self.message(data)
        return [(self, self.console + self.mac + answer) for answer in answers]

    def search(self, code, data):
        """The search for a server: an offer for the first question, a session for the second."""
        tags, at = {}, 0
        while at < len(data):
            tag, size = struct.unpack_from('>HH', data, at)
            tags[tag] = data[at + 4:at + 4 + size]
            at += 4 + size
        if code not in (WHO_IS_THERE, OPEN):
            return []
        back = {SERVICE: tags[SERVICE], SERVER_NAME: b'made-up', OF_THE_CONSOLE: tags[OF_THE_CONSOLE], COOKIE: b'cookie'}
        made = b''.join(struct.pack('>HH', tag, len(value)) + value for tag, value in back.items())
        answer, session = (OFFER, 0) if code == WHO_IS_THERE else (OPENED, self.session)
        return [struct.pack('>HBBHH', SEARCH, 0x11, answer, session, len(made)) + made]

    def packet(self, protocol, data):
        return struct.pack('>HBBHHH', SESSION, 0x11, 0, self.session, len(data) + 2, protocol) + data

    def control(self, protocol, code, data, number=None):
        if number is None:
            self.number += 1
            number = self.number
        return self.packet(protocol, struct.pack('>BBH', code, number, 4 + len(data)) + data)

    def message(self, data):
        """A packet of the session."""
        protocol, = struct.unpack_from('>H', data)
        data = data[2:]
        if protocol == IP:
            packet = Udp(bytes(14) + data)
            answer = self.names.receive_udp(packet, 0)
            return [self.packet(IP, udp_packet(packet.target, packet.target_port, packet.source, packet.source_port, answer))] if answer else []
        code, number, size = struct.unpack_from('>BBH', data)
        data = data[4:size]
        if protocol == LINK and code == ECHO:
            return [self.control(LINK, ECHO_ANSWER, b'\x01\x02\x03\x04' + data[4:], number)]
        if protocol in self.agreed and code in (REQUEST, ACK, NAK, REJECT):
            return self.options(protocol, code, number, data)
        if protocol == PLAIN and code == REQUEST:
            user, password = data[1:1 + data[0]], data[2 + data[0]:]
            good = self.users.get(user.decode()) == password.decode()
            return [self.control(PLAIN, ACK if good else NAK, b'\0', number)]
        if protocol == DIGEST and code == RESPONSE:
            digest, user = data[1:17], data[17:].decode()
            good = digest == hashlib.md5(bytes([number]) + self.users.get(user, '').encode() + self.challenge).digest()
            return [self.control(DIGEST, RIGHT if good else WRONG, b'', number)]
        return []

    def options(self, protocol, code, number, data):
        """Each side asks for its options until the other one agrees. The server asks for its own whenever the console has asked."""
        answers, agreed, had = [], self.agreed[protocol], set(self.agreed[protocol])
        if code == REQUEST:
            better = [(kind, self.gives[kind]) for kind, value in options_of(data) if protocol == ADDRESSES and value != self.gives[kind]]
            if better:                      # the console asks for the address 0.0.0.0: it does not know what it can have
                answers.append(self.control(protocol, NAK, made_of(better), number))
            else:
                answers.append(self.control(protocol, ACK, data, number))
                agreed.add('server')
            if 'console' not in agreed:
                answers.append(self.control(protocol, REQUEST, made_of(self.wants if protocol == LINK else [(3, address('203.0.113.1'))])))
        elif code == REJECT:
            refused = {kind for kind, _ in options_of(data)}
            self.wants = [option for option in self.wants if option[0] not in refused]
            answers.append(self.control(protocol, REQUEST, made_of(self.wants)))
        elif code == ACK:
            agreed.add('console')
        if protocol == LINK and len(agreed) == 2 and len(had) < 2 and not self.plain:
            answers.append(self.control(DIGEST, CHALLENGE, bytes([len(self.challenge)]) + self.challenge + b'made-up'))
        return answers

    def end_session(self):
        """The packet with which the server ends the session."""
        return self.console + self.mac + struct.pack('>HBBHH', SEARCH, 0x11, CLOSED, self.session, 0)
