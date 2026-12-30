"""The other machines on the cable: a DHCP server, a name server, a router between two networks, and a machine that only has an address. They know as
much of the protocols as the runs need, and make only good packets."""
import struct

from world import Machine

EVERYBODY = b'\xff' * 6
IP, ARP = 0x0800, 0x0806


def address(text):
    return bytes(map(int, text.split('.')))


def checksum(data):
    """The checksum of the internet (RFC 1071), as it stands in a packet."""
    total = sum(struct.unpack(f'>{(len(data) + 1) // 2}H', data + b'\0' * (len(data) % 2)))
    while total >> 16:
        total = (total & 0xffff) + (total >> 16)
    return ~total & 0xffff


def ip_packet(source, target, protocol, data, number=0, fragment=0):
    head = struct.pack('>BBHHHBBH4s4s', 0x45, 0, 20 + len(data), number, fragment, 64, protocol, 0, source, target)
    return head[:10] + struct.pack('>H', checksum(head)) + head[12:] + data


def udp_packet(source, source_port, target, target_port, data):
    head = struct.pack('>HHHH', source_port, target_port, 8 + len(data), 0)
    made = checksum(source + target + struct.pack('>HH', 17, 8 + len(data)) + head + data) or 0xffff
    return ip_packet(source, target, 17, head[:6] + struct.pack('>H', made) + data)


class Udp:
    """A UDP packet, taken apart."""

    def __init__(self, frame):
        size = (frame[14] & 15) * 4
        self.mac = frame[6:12]
        self.source, self.target = frame[26:30], frame[30:34]
        self.source_port, self.target_port, length = struct.unpack_from('>HHH', frame, 14 + size)
        self.data = frame[14 + size + 8:14 + size + length]


class Neighbor(Machine):
    """A machine with an address: it answers when somebody asks for that (ARP). The others are made from it. A silent one does not answer."""

    def __init__(self, name, own_mac, own_address):
        self.name, self.mac, self.address = name, own_mac, address(own_address)
        self.known = {}                     # hardware addresses of others

    def frame(self, target, kind, data):
        return target + self.mac + struct.pack('>H', kind) + data

    def receive(self, frame, time):
        kind, = struct.unpack_from('>H', frame, 12)
        if kind == ARP:
            operation, sender_mac, sender, _, target = struct.unpack_from('>6xH6s4s6s4s', frame, 14)
            if sender != bytes(4):
                self.known[sender] = sender_mac
            if operation == 1 and target == self.address:
                return [(self, self.frame(sender_mac, ARP, struct.pack('>HHBBH6s4s6s4s', 1, IP, 6, 4, 2, self.mac, self.address, sender_mac, sender)))]
        elif kind == IP and frame[:6] in (self.mac, EVERYBODY):
            self.known.setdefault(frame[26:30], frame[6:12])
            return self.receive_ip(frame, time)
        return []

    def receive_ip(self, frame, time):
        if frame[23] == 17 and frame[20:22] == b'\0\0':
            packet = Udp(frame)
            answer = self.receive_udp(packet, time)
            if answer is not None:
                return [(self, self.frame(packet.mac, IP, udp_packet(self.address, packet.target_port, packet.source, packet.source_port, answer)))]
        return []

    def receive_udp(self, packet, time):
        return None


class DhcpServer(Neighbor):
    """Lends addresses (RFC 2131). offers: the addresses that it offers, one after the other; each console keeps the one that it was lent. `silent_until`:
    it answers nothing before this time. `refuses_old`: it refuses a request for an address that it has not offered in this run."""

    def __init__(self, own_mac, offers, seconds=1200, router='192.0.2.254', name_server='192.0.2.53', silent_until=0, refuses_old=False):
        super().__init__('dhcp server', own_mac, '192.0.2.67')
        self.offers, self.seconds, self.router, self.name_server = [address(o) for o in offers], seconds, address(router), address(name_server)
        self.silent_until, self.refuses_old = silent_until, refuses_old
        self.lent = {}                      # hardware address -> address

    def receive_ip(self, frame, time):
        if frame[23] != 17 or time < self.silent_until:
            return []
        packet = Udp(frame)
        if packet.target_port != 67:
            return []
        message, options, at = packet.data, {}, 240
        while message[at] != 255:
            if message[at] == 0:
                at += 1
                continue
            options[message[at]] = message[at + 2:at + 2 + message[at + 1]]
            at += 2 + message[at + 1]
        kind, owner = options[53][0], message[28:34]
        if kind == 1:                       # discover: an offer
            answer, given = 2, self.lent.get(owner) or self.offers[0]
        elif kind == 3:                     # request: a confirmation, or a refusal
            given = options.get(50) or message[12:16]
            if self.refuses_old and given not in self.offers[:1] and self.lent.get(owner) != given:
                answer, given = 6, bytes(4)
            else:
                answer = 5
                self.lent[owner] = given
        elif kind == 4:                     # decline: the address is taken, so this one is not offered again
            self.lent.pop(owner, None)
            self.offers = [o for o in self.offers if o != options[50]]
            return []
        else:                               # inform: only the lists
            answer, given = 5, bytes(4)
        made = struct.pack('>BBBB4s4s4s4s4s4s16s64x128x4s', 2, 1, 6, 0, message[4:8], bytes(4), message[12:16], given, self.address, bytes(4),
                           owner + bytes(10), b'\x63\x82\x53\x63')
        made += bytes([53, 1, answer, 54, 4]) + self.address
        if answer != 6:
            made += bytes([1, 4, 255, 255, 255, 0, 3, 4]) + self.router + bytes([6, 4]) + self.name_server
            if kind != 8:
                made += bytes([51, 4]) + struct.pack('>I', self.seconds)
        made += b'\xff'
        # the console has no address yet, so the packet names the one that it gets, and goes to its hardware address
        target = given if given != bytes(4) else message[12:16] if message[12:16] != bytes(4) else address('255.255.255.255')
        goes_to = EVERYBODY if target == address('255.255.255.255') else packet.mac
        return [(self, self.frame(goes_to, IP, udp_packet(self.address, 67, target, 68, made)))]


class NameServer(Neighbor):
    """Knows the addresses of a few names (RFC 1035). names: a name in small letters -> its addresses, or another name for which it stands. For
    the names in `silent` it gives no answer."""

    def __init__(self, own_mac, names, silent=()):
        super().__init__('name server', own_mac, '192.0.2.53')
        self.names, self.silent = names, silent

    def receive_udp(self, packet, time):
        if packet.target_port != 53:
            return None
        labels, at = [], 12
        while packet.data[at]:
            labels.append(packet.data[at + 1:at + 1 + packet.data[at]].decode())
            at += 1 + packet.data[at]
        question, name = packet.data[12:at + 5], '.'.join(labels).lower()
        if name in self.silent:
            return None
        answers, place = [], b'\xc0\x0c'    # the name of the question, which lies 12 bytes after the start of the message
        found = self.names.get(name)
        if isinstance(found, str):
            other = b''.join(bytes([len(part)]) + part.encode() for part in found.split('.')) + b'\0'
            answers.append(place + struct.pack('>HHIH', 5, 1, 60, len(other)) + other)
            place = struct.pack('>H', 0xc000 | 12 + len(question) + 12)
            found = self.names[found]
        for one in found or ():
            answers.append(place + struct.pack('>HHIH4s', 1, 1, 60, 4, address(one)))
        return packet.data[:2] + struct.pack('>HHHHH', 0x8180 if found else 0x8183, 1, len(answers), 0, 0) + question + b''.join(answers)


class Router(Neighbor):
    """One side of a router between two networks; `other_side` is the other one. It passes packets on, in pieces if they are larger than the way behind it
    allows, and the pieces in an order that makes work: the last one first."""
    largest = 576

    def __init__(self, name, own_mac, own_address, cable):
        super().__init__(name, own_mac, own_address)
        self.cable, self.other_side, self.waiting, self.number = cable, None, [], 0

    def receive(self, frame, time):
        answers = super().receive(frame, time)
        # a hardware address that was missing may be known now
        waiting, self.waiting = self.waiting, []
        for packet in waiting:
            answers += self.pass_on(packet)
        return answers

    def receive_ip(self, frame, time):
        if frame[:6] == self.mac and frame[30:33] == self.other_side.address[:3]:
            size, = struct.unpack_from('>H', frame, 16)
            return self.other_side.pass_on(frame[14:14 + size])
        return []

    def pass_on(self, packet):
        """Sends a packet to a machine of this side's network, or asks for its hardware address first."""
        target = packet[16:20]
        if target not in self.known:
            self.waiting.append(packet)
            return [(self, self.frame(EVERYBODY, ARP, struct.pack('>HHBBH6s4s6s4s', 1, IP, 6, 4, 1, self.mac, self.address, bytes(6), target)))]
        data, unit = packet[20:], (self.largest - 20) // 8 * 8
        self.number += 1
        pieces = [(at, data[at:at + unit]) for at in range(0, len(data), unit)]
        sent = [self.frame(self.known[target], IP, ip_packet(packet[12:16], target, packet[9], piece, self.number,
                                                          at // 8 | (0x2000 if at + unit < len(data) else 0))) for at, piece in pieces]
        return [(self, frame) for frame in sent[::-1]]
