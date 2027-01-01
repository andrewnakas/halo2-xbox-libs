"""Streams, datagrams and web requests on the side of the made-up servers. A console sends the packets of a stream (TCP, RFC 9293) and datagrams (UDP)
through a channel to a server: `unprotect` takes them out of the channel's own form and `protect` puts them back in, by the comments in
src/xnet/channel_packets.cpp. Stream is one connection, and Web reads requests of HTTP out of it and sends the answers. Only what these runs need is here: a
server listens, and the console connects."""
import struct

import ciphers
from native_console import MILLISECOND, NEVER

SYN, FIN, RST, PSH, ACK = 2, 1, 4, 8, 16
IN_STREAM, IN_DATAGRAM = 1, 4               # the codes of a packet of a stream and of a datagram, plus the bytes for each port, 0 to 2
SHORT_PORT = 1000                           # ports from here on up to 255 more take one byte, and none if both are this one
LARGEST = 1000                              # bytes of data in a packet of ours
SENT_AGAIN = 1000 * MILLISECOND             # after so long without a confirmation


class Packet:
    """A packet of a stream."""

    def __init__(self, source, target, sequence, confirmed, flags, window=8192, data=b'', options=b''):
        self.source, self.target, self.sequence, self.confirmed = source, target, sequence & 0xffffffff, confirmed & 0xffffffff
        self.flags, self.window, self.data, self.options = flags, window, data, options


class Datagram:
    def __init__(self, source, target, data):
        self.source, self.target, self.data = source, target, data


def signed(clear, number, start):
    """What the digest covers besides the encrypted part: a multiple of 4 bytes, with zeros at the end."""
    text = clear + struct.pack('<HH', number & 0xffff, number >> 16) + start
    return text + bytes(-len(text) % 4)


def unprotect(keys, data):
    """The number of a packet and its content: a Packet, a Datagram, or the bytes of a message of the stack itself. None if the digest is wrong."""
    code, padding = data[0] & 31, data[0] >> 5
    if not IN_STREAM <= code < IN_DATAGRAM + 3:
        return ciphers.unprotect(keys, data)
    hash_key, key, vector = keys.receive
    in_stream = code < IN_DATAGRAM
    port_bytes = code - (IN_STREAM if in_stream else IN_DATAGRAM)
    fields = 2 * port_bytes + 12 * in_stream            # the ports, and the head of TCP from the number of the first byte up to the window
    inside = min(padding, fields)           # so many of them lie in the encrypted part, in place of the padding
    end = len(data) - 12 - (fields - inside)
    secret, clear, (number,) = data[4:end], data[end:-12], struct.unpack('<H', data[-12:-10])
    if ciphers.digest(hash_key, signed(clear, number, data[:4]), secret)[:10] != data[-10:]:
        return None
    plain = ciphers.cipher(False, key, ciphers.packet_vector(vector, number), secret)
    head = plain[len(plain) - inside:] + clear
    if port_bytes == 2:
        source, target = struct.unpack('>HH', head[:4])
    else:
        source, target = (SHORT_PORT + b for b in head[:2]) if port_bytes else (SHORT_PORT, SHORT_PORT)
    content = plain[:len(plain) - padding]
    if not in_stream:
        return number, Datagram(source, target, content)
    sequence, confirmed, offset, flags, window = struct.unpack('>IIBBH', head[2 * port_bytes:])
    options = (offset >> 4) * 4 - 20
    return number, Packet(source, target, sequence, confirmed, flags, window, content[options:], content[:options])


def protect(keys, index, number, packet):
    """The other way round, for a Packet or a Datagram to the console."""
    hash_key, key, vector = keys.send
    ports = packet.source - SHORT_PORT, packet.target - SHORT_PORT
    port_bytes = 0 if ports == (0, 0) else 1 if all(0 <= p < 256 for p in ports) else 2
    head = {0: b'', 1: bytes(p & 255 for p in ports), 2: struct.pack('>HH', packet.source, packet.target)}[port_bytes]
    if isinstance(packet, Datagram):
        code, content = IN_DATAGRAM + port_bytes, packet.data
    else:
        code, content = IN_STREAM + port_bytes, packet.options + packet.data
        head += struct.pack('>IIBBH', packet.sequence, packet.confirmed, 5 + len(packet.options) // 4 << 4, packet.flags, packet.window)
    padding = -len(content) % 8
    inside = min(padding, len(head))
    start = bytes([padding << 5 | code]) + index[1:]
    secret = ciphers.cipher(True, key, ciphers.packet_vector(vector, number), content + bytes(padding - inside) + head[:inside])
    return start + secret + head[inside:] + struct.pack('<H', number & 0xffff) + ciphers.digest(hash_key, signed(head[inside:], number, start), secret)[:10]


class Stream:
    """One connection, as the server has it. send: gets a Packet for the console. What comes in order goes to `reader`, which gets this object and bytes;
    no bytes mean that the console has ended its side."""

    def __init__(self, first, send, reader):
        self.own, self.other, self.send, self.reader = first.target, first.source, send, reader
        self.expected = first.sequence + 1 & 0xffffffff
        self.confirmed, self.waiting = 5000, b''        # the number up to which ours is confirmed, and what is not confirmed yet
        self.sent = 0                                   # so much of that has gone out; the end of our side counts as one byte more
        self.ends, self.end_confirmed, self.ended = False, False, False        # we end our side; the console knows it; it has ended its own side
        self.over = False                               # nothing goes on anymore
        self.greeted, self.due, self.window = False, NEVER, first.window
        self.pushes = False                             # the end of what is written asks the console to read it at once (PSH)
        self.greet()

    def greet(self):
        self.send(Packet(self.own, self.other, self.confirmed, self.expected, SYN | ACK, options=struct.pack('>BBH', 2, 4, LARGEST)))

    def receive(self, packet, time):
        if packet.flags & RST:
            self.over, self.due = True, NEVER
            return
        if packet.flags & SYN:                          # once more: our answer was lost
            self.greet()
            return
        self.window = packet.window
        if not self.greeted:
            self.greeted, self.confirmed = True, self.confirmed + 1
        done = packet.confirmed - self.confirmed & 0xffffffff
        if 0 < done <= self.whole:
            self.end_confirmed |= self.ends and done == self.whole
            self.waiting, self.confirmed, self.sent = self.waiting[done:], packet.confirmed, max(self.sent - done, 0)
        has_more = bool(packet.data or packet.flags & FIN)
        if has_more and packet.sequence == self.expected and not self.ended:
            self.expected = self.expected + len(packet.data) & 0xffffffff
            if packet.flags & FIN:
                self.expected, self.ended = self.expected + 1 & 0xffffffff, True
            if packet.data:
                self.reader(self, packet.data, time)
            if packet.flags & FIN:                      # the library ends its side behind each request, and still waits for the answer
                self.reader(self, b'', time)
        self.push(time, confirm=has_more)               # also if a piece is missing in front of it, or if it was there already
        if self.ended and self.end_confirmed:
            self.over, self.due = True, NEVER

    @property
    def whole(self):
        """What is not confirmed, with the end of our side as one byte."""
        return len(self.waiting) + (self.ends and not self.end_confirmed)

    def write(self, data):
        self.waiting += data

    def end(self):
        """Ends our side behind what is still to be sent."""
        self.ends = True

    def push(self, time, confirm=False, again=False):
        """Sends what has not gone out yet, as far as the console has room; with `again` all that is not confirmed, at least one byte. confirm: sends a
        packet in any case, which says what has come."""
        room = self.window
        if again:
            self.sent, room = 0, max(room, 1)
        while self.sent < min(self.whole, room):
            piece = self.waiting[self.sent:min(self.sent + LARGEST, room)]
            last = self.ends and self.sent + len(piece) == len(self.waiting)
            more = PSH if self.pushes and self.sent + len(piece) == len(self.waiting) else 0
            self.send(Packet(self.own, self.other, self.confirmed + self.sent, self.expected, ACK | more | (FIN if last else 0), data=piece))
            self.sent, confirm = self.sent + len(piece) + last, False
        if confirm:
            self.send(Packet(self.own, self.other, self.confirmed + self.sent, self.expected, ACK))
        self.due = time + SENT_AGAIN if self.whole else NEVER


class Request:
    """A request of HTTP (RFC 9112): what stands in its first line, its lines, and its body."""

    def __init__(self, text):
        head, _, self.body = text.partition(b'\r\n\r\n')
        first, *lines = head.decode('latin1').split('\r\n')
        self.method, self.path, _ = first.split(' ')
        self.lines = {name.lower(): value for name, _, value in (line.partition(': ') for line in lines)}

    @staticmethod
    def is_whole(text):
        head, end, body = text.partition(b'\r\n\r\n')
        size = next((int(line.split(b':')[1]) for line in head.lower().split(b'\r\n') if line.startswith(b'content-length:')), 0)
        return bool(end) and len(body) >= size


class Answer:
    """What a server says to a request. after: seconds that pass before it; cut: only so many bytes of it, then the connection ends;
    stops: behind so many bytes, each time, the server waits for half a second, and the console shall read at once what has come."""
    stops = ()

    def __init__(self, body=b'', status=200, lines=(), after=0, cut=None):
        self.body, self.status, self.lines, self.after, self.cut = body, status, lines, after, cut

    def text(self):
        head = [f'HTTP/1.1 {self.status} {"OK" if self.status < 300 else "no"}', f'Content-Length: {len(self.body)}', *self.lines]
        whole = '\r\n'.join(head).encode() + b'\r\n\r\n' + self.body
        return whole[:self.cut]

    def pieces(self):
        """The text as it goes out: what comes before each stop."""
        whole = self.text()
        places = [0, *(place for place in self.stops if place < len(whole)), len(whole)]
        return [whole[begin:end] for begin, end in zip(places, places[1:])]


def answer_or_fault(faults, answer):
    """What a page says: the answer that the function `answer` makes, but the next one of `faults` in its place if there is one: another Answer, None if none
    shall ever come, a number if the right answer comes so many seconds late, break_off(size) if it breaks off after so many bytes, or
    in_pieces(places) if the server stops there."""
    fault = faults.pop(0) if faults else 0
    if fault is None or isinstance(fault, Answer):
        return fault
    right = answer()
    if isinstance(fault, break_off):
        right.cut = fault.size
    elif isinstance(fault, in_pieces):
        right.stops = fault.places
    else:
        right.after = fault
    return right


class break_off:
    def __init__(self, size):
        self.size = size


class in_pieces:
    def __init__(self, places):
        self.places = places


class Web:
    """Reads requests out of one stream. answer: gets a Request and the time and returns an Answer, or None if none shall ever come."""

    def __init__(self, answer):
        self.answer, self.text = answer, b''
        self.later = []                     # what is still to be sent of the answers: (time, text, whether the stream ends behind it)
        self.silent = False                 # there was a request that gets no answer: the stream stays open

    def read(self, stream, data, time):
        self.text += data
        if data and Request.is_whole(self.text):
            request, self.text = Request(self.text), b''
            answer = self.answer(request, time)
            if answer is None:
                self.silent = True
            else:
                begin, pieces, stream.pushes = time + int(answer.after * 1000 * MILLISECOND), answer.pieces(), bool(answer.stops)
                self.later += [(begin + i * 500 * MILLISECOND, piece, answer.cut is not None and i == len(pieces) - 1) for i, piece in enumerate(pieces)]
        self.speak(stream, time)

    def speak(self, stream, time):
        """Sends the answers that are due. Behind the last one it ends the stream if the console has done so."""
        while self.later and self.later[0][0] <= time:
            _, text, is_last = self.later.pop(0)
            stream.write(text)
            if is_last:
                stream.end()
        if stream.ended and not self.later and not self.silent:
            stream.end()

    @property
    def due(self):
        return self.later[0][0] if self.later else NEVER
