"""Says in words what a packet is, for people. No test looks at these words."""
import struct

from machines import ACK, DECLINE, DISCOVER, INFORM, MESSAGE, NAK, OFFER, REQUEST, WANTED_ADDRESS, dhcp_options

DHCP = {DISCOVER: 'discover', OFFER: 'offer', REQUEST: 'request', DECLINE: 'decline', ACK: 'ack', NAK: 'nak', INFORM: 'inform'}
CHANNELS = 3074                             # the port of the library's own messages
MESSAGES = {0x5800: 'asks for a channel', 0x5801: 'answers: the channel can be opened', 0x5802: 'asks a server for a channel', 0x5803: 'server answers',
            0x5804: 'invitation', 0x5805: 'the answer to an invitation', 0x5806: 'probe', 0x5807: 'answer to a probe', 0x5808: 'asks a server for a channel',
            0x5809: 'server answers'}
# PPP over Ethernet: the search for a server (RFC 2516), then what goes through the session
SEARCH = {0x09: 'who is a server?', 0x07: 'here is one', 0x19: 'asks for a session', 0x65: 'the session is open', 0xa7: 'the session is over'}
LAYERS = {0xc021: 'link', 0x8021: 'addresses', 0xc023: 'password', 0xc223: 'digest of the password'}
STEPS = {1: 'wants options', 2: 'agrees', 3: 'wants other values', 4: 'refuses an option', 5: 'ends it', 6: 'has ended it', 7: 'does not know the message',
         8: 'does not know the protocol', 9: 'are you there?', 10: 'yes'}
PASSWORD_STEPS = {0xc023: {1: 'here it is', 2: 'good', 3: 'wrong'}, 0xc223: {1: 'a number to digest it with', 2: 'here it is', 3: 'good', 4: 'wrong'}}
CONTROL = {0: 'answer to an echo request', 3: 'cannot be reached', 5: 'there is a better router', 8: 'echo request', 11: 'was on its way for too long'}


def dotted(data):
    return '.'.join(map(str, data))


def flags_of(flags):
    return ' '.join(name for bit, name in ((2, 'SYN'), (1, 'FIN'), (4, 'RST'), (0x10, 'ACK')) if flags & bit) or 'data'


def dns(data):
    labels, at = [], 12
    while at < len(data) and data[at]:
        labels.append(data[at + 1:at + 1 + data[at]].decode('latin1'))
        at += 1 + data[at]
    flags, _, answers = struct.unpack_from('>HHH', data, 2)
    if not flags & 0x8000:
        return f'asks for the address of {".".join(labels)}'
    return f'{".".join(labels)}: ' + ('there is no such name' if flags & 15 == 3 else f'{answers} answer{"s" * (answers != 1)}')


def udp(source, target, data, everybody):
    source_port, target_port, size = struct.unpack_from('>HHH', data)
    data = data[8:size]
    if 67 in (source_port, target_port):
        options = dhcp_options(data)
        kind = DHCP.get(options[MESSAGE][0], '?')
        offered = f' {dotted(data[16:20])}' if data[16:20] != bytes(4) else ''
        wanted = f', wants {dotted(options[WANTED_ADDRESS])}' if WANTED_ADDRESS in options else ''
        return f'DHCP {kind}{offered}{wanted}'
    if 53 in (source_port, target_port):
        return 'DNS ' + dns(data)
    if CHANNELS in (source_port, target_port):
        index = data[:4]
        if index == bytes(4):
            kind, = struct.unpack_from('<H', data, 4)
            return 'open message: ' + MESSAGES.get(kind, f'{kind:x}')
        code = (index[0] & 31)
        what = 'message of the stack' if code == 0 else 'stream' if code < 4 else 'datagram' if code < 7 else 'datagram with a clear part'
        return f'protected {what}, {len(data)} bytes' + (' to everybody' if everybody else f', channel {dotted(bytes(1) + index[1:])}')
    return f'UDP {dotted(source)}:{source_port} to {dotted(target)}:{target_port}, {len(data)} bytes'


def ip_packet(packet, everybody):
    head = (packet[0] & 15) * 4
    size, number, fragment = struct.unpack_from('>HHH', packet, 2)
    protocol, source, target = packet[9], packet[12:16], packet[16:20]
    data = packet[head:size]
    if fragment & 0x3fff:
        return f'piece of packet {number}: {len(data)} bytes from byte {(fragment & 0x1fff) * 8} on' + (', more follow' if fragment & 0x2000 else ', the last')
    if protocol == 17:
        return udp(source, target, data, everybody)
    if protocol == 6:
        source_port, target_port, sequence, confirmed, offset, flags, window = struct.unpack_from('>HHIIBBH', data)
        length = len(data) - (offset >> 4) * 4
        return (f'TCP {dotted(source)}:{source_port} to {dotted(target)}:{target_port} {flags_of(flags)}'
                + f' number {sequence:x}' + (f', {length} bytes' if length else '')
                + (f', confirms {confirmed:x}' if flags & 0x10 else '') + f', window {window}')
    if protocol == 1:
        return f'ICMP {CONTROL.get(data[0], data[0])}, from {dotted(source)} to {dotted(target)}, {len(data)} bytes'
    return f'IP protocol {protocol}, {len(data)} bytes'


def ppp(kind, frame):
    code, session, size, layer, step = struct.unpack_from('>xBHHHB', frame, 14)
    if kind == 0x8863:
        return f'PPP {SEARCH.get(code, f"{code:x}")}'
    if layer == 0x0021:
        return 'PPP ' + ip_packet(frame[22:], False)
    return f'PPP {LAYERS.get(layer, f"{layer:x}")}: {PASSWORD_STEPS.get(layer, STEPS).get(step, step)}'


def words(frame):
    """An Ethernet packet."""
    kind, = struct.unpack_from('>H', frame, 12)
    everybody = frame[:6] == b'\xff' * 6
    if kind == 0x0806:
        operation, _, sender, _, target = struct.unpack_from('>6xH6s4s6s4s', frame, 14)
        if operation == 1:
            return f'ARP who has {dotted(target)}?' + (f' ({dotted(sender)} asks)' if sender != bytes(4) else '')
        return f'ARP {dotted(sender)} is me' + (', to everybody' if everybody else '')
    if kind in (0x8863, 0x8864):
        return ppp(kind, frame)
    return ip_packet(frame[14:], everybody) if kind == 0x0800 else f'type {kind:04x}'


FATES = {'.': '', 'L': '   LOST', 'D': '   arrives twice', 'S': '   arrives late'}


def told(log, devices):
    """A log of world.py as texts, one for each entry. devices: for a console with more devices, a kind of entry -> (a name, a function that makes lines of
    the entry); such a text has several lines."""
    for time, name, kind, data in log:
        if kind == 'M':
            text = f'  {len(data) // 8} words in the memory of the libraries have changed'
        elif kind in devices:
            device, lines = devices[kind]
            text = '\n        '.join([f'  {device}:', *lines(data)])
        else:
            text = words(data) + FATES[kind[1]] if kind[0] == 'F' else {'N': f'  "{data}"', 'C': f'  the cable is {data}', 'X': f'  STOPPED: {data}'}[kind]
        yield f'{time / 1e7:10.4f}  {name:12} {text}'
