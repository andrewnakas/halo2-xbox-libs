"""Packs a made-up file by LZX, the method of cabinet files, as the public description of that format has it. This is the other direction of
src/xonline/lzx.cpp, and only as good as the runs need: it uses each kind of block, each way to write a distance, and the calls of x86 code.

The file is packed in blocks of the cabinet with 32 KB; each begins at a new 16 bits of the output, and no match goes over its end."""
import heapq
import struct

from machines import Neighbor

FRAME = 0x8000
WINDOW = 0x10000
VERBATIM, ALIGNED, PLAIN = 1, 2, 3
EXTRA = [0, 0, 0, 0] + [bits for bits in range(1, 17) for _ in range(2)]        # bits after each slot of distances
SLOTS = next(count for count in range(5, 40) if 4 + sum(1 << EXTRA[i] for i in range(4, count)) >= WINDOW)
FIRST = [-2, -1, 0]                         # the first distance of each slot
for _slot in range(3, SLOTS + 1):
    FIRST.append(FIRST[-1] + (1 << EXTRA[_slot - 1]))


class Bits:
    """The output: words of 16 bits, the low byte first, and in each the highest bit first."""

    def __init__(self):
        self.done, self.value, self.count = bytearray(), 0, 0

    def put(self, value, count):
        self.value, self.count = self.value << count | value, self.count + count
        while self.count >= 16:
            self.count -= 16
            self.done += struct.pack('<H', self.value >> self.count & 0xffff)

    def align(self):
        if self.count:
            self.put(0, 16 - self.count)


def code_lengths(counts, limit):
    """The lengths of a Huffman code. It is always complete: with less than two symbols others get a code, too."""
    counts = list(counts)
    for i in range(len(counts)):
        if sum(c > 0 for c in counts) >= 2:
            break
        counts[i] = counts[i] or 1
    while True:
        heap = [(c, i, (i,)) for i, c in enumerate(counts) if c]
        heapq.heapify(heap)
        lengths, number = [0] * len(counts), len(counts)
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            for symbol in a[2] + b[2]:
                lengths[symbol] += 1
            number += 1
            heapq.heappush(heap, (a[0] + b[0], number, a[2] + b[2]))
        if max(lengths) <= limit:
            return lengths
        counts = [c and c // 4 + 1 for c in counts]     # flatter


def codes_of(lengths):
    codes, code = {}, 0
    for length in range(1, 17):
        for symbol, own in enumerate(lengths):
            if own == length:
                codes[symbol] = code, length
                code += 1
        code <<= 1
    return codes


def put_lengths(bits, new, old):
    """Writes the lengths of a code as differences from those of the block before, in a small code of their own."""
    symbols, at = [], 0
    while at < len(new):
        run = 1
        while at + run < len(new) and new[at + run] == new[at] and run < 51:
            run += 1
        difference = (old[at] - new[at]) % 17
        if new[at] == 0 and run >= 20:
            symbols.append((18, run - 20, 5, None))
        elif new[at] == 0 and run >= 4:
            run = min(run, 19)
            symbols.append((17, run - 4, 4, None))
        elif run >= 4:
            run = min(run, 5)
            symbols.append((19, run - 4, 1, difference))
        else:
            run = 1
            symbols.append((difference, 0, 0, None))
        at += run
    counts = [0] * 20
    for symbol, _, _, then in symbols:
        counts[symbol] += 1
        if then is not None:
            counts[then] += 1
    small = code_lengths(counts, 15)
    for length in small:
        bits.put(length, 4)
    codes = codes_of(small)
    for symbol, more, count, then in symbols:
        bits.put(*codes[symbol])
        bits.put(more, count)
        if then is not None:
            bits.put(*codes[then])


class Packer:
    """blocks: a list of (kind, how many bytes)."""

    def __init__(self, data, blocks, calls):
        self.plain, self.calls = data, calls
        self.data = self.absolute_calls(data) if calls else data
        self.last, self.seen, self.at = [1, 1, 1], {}, 0
        self.main, self.long = [0] * (256 + 8 * SLOTS), [0] * 249
        self.bits, self.frames, self.begin = Bits(), [], 0
        self.used = set()                   # the ways in which a distance was written
        self.bits.put(1 if calls else 0, 1)
        if calls:
            self.bits.put(len(data) >> 16, 16)
            self.bits.put(len(data) & 0xffff, 16)
        for kind, size in blocks:
            self.block(kind, size)
        assert self.at == len(data)

    def absolute_calls(self, data):
        """Turns the distance in each call of x86 code into the place that is called, so that equal calls look equal."""
        out = bytearray(data)
        for start in range(0, len(data), FRAME):
            at, end = start, min(start + FRAME, len(data)) - 6
            while at < end:
                if out[at] != 0xe8:
                    at += 1
                    continue
                distance, = struct.unpack_from('<i', out, at + 1)
                if -at <= distance < len(data):
                    struct.pack_into('<i', out, at + 1, distance + at if distance < len(data) - at else distance - len(data))
                at += 5
        return bytes(out)

    def end_of_frame(self):
        """Ends a block of the cabinet, if the data have come to one."""
        if self.at % FRAME == 0 or self.at == len(self.data):
            self.bits.align()
            self.frames.append(bytes(self.bits.done[self.begin:]))
            self.begin = len(self.bits.done)

    def find(self, end):
        """The longest match here: (length, distance), or none. One with a distance that was just used is better than another of the same length."""
        most, best = min(257, end - self.at, FRAME - self.at % FRAME), None
        places = self.seen.get(self.data[self.at:self.at + 3], [])[-16:]
        for distance in [*self.last, *(self.at - place for place in reversed(places))]:
            if not 0 < distance <= min(self.at, WINDOW - 3):
                continue
            length = 0
            while length < most and self.data[self.at + length] == self.data[self.at - distance + length]:
                length += 1
            if length >= 3 and (best is None or length > best[0]):
                best = length, distance
        return best

    def step(self, length):
        for _ in range(length):
            self.seen.setdefault(self.data[self.at:self.at + 3], []).append(self.at)
            self.at += 1

    def slot(self, distance):
        if distance in self.last:
            slot = self.last.index(distance)
            self.last[0], self.last[slot] = self.last[slot], self.last[0]
            return slot, 0
        self.last = [distance, *self.last[:2]]
        slot = next(s for s in range(3, SLOTS) if FIRST[s] <= distance < FIRST[s] + (1 << EXTRA[s]))
        return slot, distance - FIRST[slot]

    def block(self, kind, size):
        """Writes a block of LZX: its kind, its size, and the next `size` bytes in the way of this kind."""
        end = self.at + size
        self.bits.put(kind, 3)
        self.bits.put(size, 24)
        if kind == PLAIN:
            self.plain_bytes(end, size)
        else:
            self.packed_bytes(kind, *self.symbols(kind, end))
        self.at = end

    def plain_bytes(self, end, size):
        self.bits.put(0, 16 - self.bits.count)          # up to the next word, or a whole one
        self.bits.done += struct.pack('<3I', *self.last)
        while self.at < end:
            part = min(end - self.at, FRAME - self.at % FRAME)
            self.bits.done += self.data[self.at:self.at + part]
            self.step(part)
            if self.at == end and size % 2:
                self.bits.done += b'\0'
            self.end_of_frame()

    def symbols(self, kind, end):
        """Decides how the bytes up to `end` are written. Returns the symbols, each as (symbol of the main code, symbol of the code for long matches or None,
        slot of the distance, what is left of it), or a number where a block of the cabinet ends; and how often each symbol of the three codes comes."""
        found, main, long, low = [], [0] * len(self.main), [0] * len(self.long), [0] * 8
        while self.at < end:
            match = self.find(end)
            if match is None:
                symbol, more = self.data[self.at], None
                found.append((symbol, None, 0, 0))
                self.step(1)
            else:
                length, distance = match
                slot, rest = self.slot(distance)
                self.used.add((kind, slot if slot < 3 else 'near' if EXTRA[slot] < 3 else 'far'))
                symbol, more = 256 + 8 * slot + min(length - 2, 7), length - 9 if length >= 9 else None
                found.append((symbol, more, slot, rest))
                self.step(length)
                if kind == ALIGNED and EXTRA[slot] >= 3:
                    low[rest & 7] += 1
            main[symbol] += 1
            if more is not None:
                long[more] += 1
            if self.at % FRAME == 0 or self.at == len(self.data):
                found.append(self.at)
        return found, main, long, low

    def packed_bytes(self, kind, symbols, main, long, low):
        """Writes the lengths of the codes, then the symbols."""
        # without long matches the code for them has no symbol at all
        main, long, low = code_lengths(main, 16), code_lengths(long, 16) if any(long) else [0] * len(long), code_lengths(low, 7)
        if kind == ALIGNED:
            for length in low:
                self.bits.put(length, 3)
        put_lengths(self.bits, main[:256], self.main[:256])
        put_lengths(self.bits, main[256:], self.main[256:])
        put_lengths(self.bits, long, self.long)
        self.main, self.long = main, long
        main_codes, long_codes, low_codes = codes_of(main), codes_of(long), codes_of(low)
        for one in symbols:
            if isinstance(one, int):                    # a block of the cabinet ends here
                self.at = one
                self.end_of_frame()
                continue
            symbol, more, slot, rest = one
            self.bits.put(*main_codes[symbol])
            if more is not None:
                self.bits.put(*long_codes[more])
            if kind == ALIGNED and EXTRA[slot] >= 3:
                self.bits.put(rest >> 3, EXTRA[slot] - 3)
                self.bits.put(*low_codes[rest & 7])
            else:
                self.bits.put(rest, EXTRA[slot])


class PackageServer(Neighbor):
    """Gives the packed blocks piece by piece: a question is the number of a block and where in it to begin."""

    def __init__(self, own_mac, packer):
        super().__init__('package server', own_mac, '192.0.2.88')
        self.frames, self.size = packer.frames, len(packer.data)

    def receive_udp(self, packet, time):
        if packet.target_port != 7003:
            return None
        block, offset = struct.unpack('<II', packet.data)
        if block == 0xffffffff:
            return b''.join(struct.pack('<II', min(FRAME, self.size - i * FRAME), len(frame)) for i, frame in enumerate(self.frames))
        return self.frames[block][offset:offset + 1200]


def made_up_file(size):
    """Words, code with calls, and bytes without any order, so that everything in the packer has something to do."""
    out, n = bytearray(), 1
    words = [b'packet ', b'console ', b'cable ', b'router ', b'the ', b'answer ', b'waits ', b'\r\n']
    while len(out) < size:
        n = n * 1103515245 + 12345 & 0x7fffffff
        kind = n >> 16 & 63
        if kind < 48:
            out += words[kind % 8]
        elif kind < 58:
            called = (n >> 8) % size // 97 * 97 if n >> 22 & 7 else size        # one place of a few, or the end of the file
            distance = called - len(out) if n >> 25 & 7 else size                # or a number that is no call: the first one too large for one
            out += b'\xe8' + struct.pack('<i', distance) + b'\x83\xc4\x04'
        elif kind < 62:
            out += bytes((n >> 3) * i >> 7 & 0xff for i in range(1, 40))
        else:
            out += bytes([n >> 9 & 0xff]) * (300 + kind)
    return bytes(out[:size])


def repeating_file(size):
    """The same 5,000 bytes again and again, but for one byte of each seven or eight: every match is short and reaches back as far as the last one."""
    n, parts, out = 7, bytearray(), bytearray()
    for _ in range(5000):
        n = n * 1103515245 + 12345 & 0x7fffffff
        parts.append(n >> 16 & 0xff)
    at = 0
    while len(out) < size:
        n = n * 1103515245 + 12345 & 0x7fffffff
        for _ in range(7 + (n >> 16 & 1)):
            out.append(parts[at % len(parts)])
            at += 1
        out.append(n >> 20 & 0xff)
        at += 1
    return bytes(out[:size])
