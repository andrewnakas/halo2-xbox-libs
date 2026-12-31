"""Writes made-up films for the film decoder (src/bink), bit by bit: the header, sound tracks of both kinds, transparency, brightness and colors, in the
versions f to i of the format, with every type of block and every way to pack a list. The numbers in them are random. Where the decoder reads bits
that decide how many more there are, such as those of a block's coefficients, the writer follows it step by step and chooses each bit by chance.

A picture is in planes, a plane in blocks of 8x8 pixels, and nine lists hold the values for the blocks of a row; src/bink/README.md and lists.c explain
these words. The bits begin with the lowest one of the first byte."""
import math
import struct

from beside import VARIABLES

ALPHA, GRAY = 0x100000, 0x20000                                                     # k_movie_alpha and k_movie_gray, also in the header of a file
SAME, DOUBLED, MOVED, RUNS, MOVED_CHANGED, TRANSFORMED, ONE_COLOR, MOVED_TRANSFORMED, TWO_COLORS, RAW = range(10)      # k_block_
TYPES, DOUBLED_TYPES, COLORS, PATTERNS, MOTION_X, MOTION_Y, FIRST_VALUES, FIRST_DIFFERENCES, RUN_LENGTHS = range(9)    # e_list
TYPE_REPEATS = {12: 4, 13: 8, 14: 12, 15: 32}                                       # symbols that repeat the last type of a block
LIST_EXTRA, MOST_RUNS = 512, 48
NOT_COSINE, IS_COSINE, BITS_16, STEREO = 0x80000000, 0x10000000, 0x40000000, 0x20000000        # of the type of a track
BAND_STARTS = (0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000,
               15500)
RUNS_OF_LINES = (2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64)           # in groups of eight


class Bits:
    """Bits that are collected as a text of 0 and 1, the first one first."""

    def __init__(self, r):
        self.r, self.parts, self.size = r, [], 0

    def put(self, value, count):
        self.code(format(value, f'0{count}b')[::-1] if count else '')

    def code(self, bits):
        self.parts.append(bits)
        self.size += len(bits)

    def chance(self, share=0.5):
        """Puts a bit that is 1 with this chance, and returns it."""
        bit = int(self.r.random() < share)
        self.put(bit, 1)
        return bit

    def number(self, count):
        """Puts a number of so many bits, and returns it."""
        value = self.r.getrandbits(count) if count else 0
        self.put(value, count)
        return value

    def words(self):
        """All bits as whole words of 32 bits."""
        bits = ''.join(self.parts)
        size = -(-len(bits) // 32) * 4
        return int(bits[::-1] or '0', 2).to_bytes(size, 'little')


# ---- the values of a block that stand between the lists, see block_reader.c

def follow_passes(bits, groups, first_pass, last_pass, begins, before=lambda: None):
    """Goes through the groups of places like PASS: chooses in which pass the value of each place begins. begins(count) puts what stands there for a value.
    It is called with the number of the pass, which goes down."""
    share = bits.r.choice((0.03, 0.15, 0.5))
    for count in range(first_pass, last_pass - 1, -1):
        before()
        front, at = [], 0

        def four(place):
            for i in range(4):
                if bits.chance(0.6):
                    front.insert(0, (place + i, 1))
                else:
                    begins(count)
        while at < len(groups):
            if groups[at] and bits.chance(share):
                place, size = groups[at]
                if size == 20:
                    groups[at] = place + 4, 16
                    four(place)
                    continue
                if size == 16:
                    groups[at] = place, 4
                    groups += [(place + 4, 4), (place + 8, 4), (place + 12, 4)]
                    continue
                groups[at] = None
                if size == 4:
                    at += 1
                    four(place)
                    continue
                begins(count)
            at += 1
        groups[:0] = front


def coefficients(bits):
    """All coefficients of a block but the first, and the step size."""
    size = bits.r.choice((0, 1, 2, 3, 4, 5, 6, 8, 11))
    bits.put(size, 4)

    def begins(count):
        bits.number(count)                                                          # the bits below the highest one, and the sign
        bits.chance()
    follow_passes(bits, [(4, 20), (24, 20), (44, 20), (1, 1), (2, 1), (3, 1)], size - 1, 0, begins)
    bits.put(bits.r.randrange(16), 4)


class Enough(Exception):
    """The last change of a block has been reached."""


def differences(bits):
    """The number of the last change, and the differences of a block."""
    last, begun, changes = bits.r.choice((0, 5, 20, 60, 127)), 0, 0
    bits.put(last, 7)
    size = bits.r.randrange(7)
    bits.put(size, 3)

    def change():
        nonlocal changes
        if changes == last:
            raise Enough
        changes += 1

    def more_bits():
        for _ in range(begun):
            if bits.chance(0.4):
                change()

    def begins(count):
        nonlocal begun
        begun += 1
        bits.chance()
        change()
    try:
        follow_passes(bits, [(4, 20), (24, 20), (44, 20), (0, 4)], size, 0, begins, more_bits)
    except Enough:
        pass


# ---- the lists

CODES = []


def read_codes(o):
    """The 16 code tables of the original, for each a list: the symbol -> its code, a text of 0 and 1."""
    for number, size in enumerate((16, 32, 32, 32, 32, 32, 32, 64, 64, 64, 64, 64, 64, 128, 128, 128)):
        table = o.read(VARIABLES[f'g_codes_{number}'], size)
        codes = [''] * 16
        for bits, entry in enumerate(table):
            codes[entry & 15] = format(bits, '08b')[::-1][:entry >> 4]
        CODES.append(codes)


def symbol_codes(bits):
    """Chooses a code table and the order of its symbols, and puts both. Returns a dictionary: the value -> its code."""
    r, table = bits.r, bits.r.randrange(16)
    symbols = list(range(16))
    bits.put(table, 4)
    if table and bits.chance():
        # the first values by themselves, the others in rising order
        first = r.sample(range(16), r.randrange(1, 9))
        bits.put(len(first) - 1, 3)
        for value in first:
            bits.put(value, 4)
        symbols = first + [v for v in range(16) if v not in first]
    elif table:
        # the steps of a merge sort
        levels = r.randrange(4)
        bits.put(levels, 2)
        for i in range(0, 16, 2):
            if bits.chance():
                symbols[i:i + 2] = symbols[i + 1], symbols[i]
        for level in range(1, levels + 1):
            size = 1 << level
            for i in range(0, 16, 2 * size):
                a, b, merged = symbols[i:i + size], symbols[i + size:i + 2 * size], []
                while a and b:
                    merged.append((b if bits.chance() else a).pop(0))
                symbols[i:i + 2 * size] = merged + a + b
    return {value: CODES[table][symbol] for symbol, value in enumerate(symbols)}


class List:
    """A list of a plane. rows: for each row of blocks the values that its blocks take."""

    def __init__(self, kind, bits, width):
        self.kind, self.r = kind, bits.r
        blocks = width // 16 if kind == DOUBLED_TYPES else width // 8
        self.room = blocks * {COLORS: 64, PATTERNS: 8, RUN_LENGTHS: MOST_RUNS}.get(kind, 1) + LIST_EXTRA
        self.count_bits = min(15, (self.room - 1).bit_length())
        self.left, self.ended = 0, False                                            # values that are given and not taken yet
        self.high = [symbol_codes(bits) for _ in range(16)] if kind == COLORS else None
        self.codes = None if kind in (FIRST_VALUES, FIRST_DIFFERENCES) else symbol_codes(bits)
        self.last_high = 0

    def give(self, bits, rows, y):
        """Puts new values in front of row y if the blocks have taken all."""
        if self.ended or self.left:
            self.left -= len(rows[y])
            return
        # at least as many as this row takes, or the next one that takes some; sometimes those of more rows
        values, wanted = [], self.r.choice((1, 1, 2, 5))
        for row in rows[y:]:
            if len(values) + len(row) > min(self.room, (1 << self.count_bits) - 1) or values and wanted <= 0:
                break
            values += row
            wanted -= bool(row)
        bits.put(len(values), self.count_bits)
        self.ended = not values
        self.left = len(values) - len(rows[y])
        if values:
            self.pack(bits, values)

    def pack(self, bits, values):
        if self.kind in (FIRST_VALUES, FIRST_DIFFERENCES):
            return self.pack_differences(bits, values)
        if self.kind == PATTERNS:
            for value in values:
                bits.code(self.codes[value & 15] + self.codes[value >> 4])
            return
        same = len(set(values)) == 1 and self.r.random() < 0.9
        bits.put(same, 1)
        if self.kind == COLORS:
            for value in values[:1] if same else values:
                bits.code(self.high[self.last_high][value >> 4] + self.codes[value & 15])
                self.last_high = value >> 4
            return
        if same:
            bits.put(abs(values[0]), 4)
        elif self.kind in (TYPES, DOUBLED_TYPES):
            last, at = 0, 0
            while at < len(values):
                again = next((i for i, v in enumerate(values[at:]) if v != last), len(values) - at)
                repeats = [symbol for symbol, count in TYPE_REPEATS.items() if count <= again]
                if repeats and self.r.random() < 0.9:
                    symbol = self.r.choice(repeats)
                    bits.code(self.codes[symbol])
                    at += TYPE_REPEATS[symbol]
                else:
                    last = values[at]
                    bits.code(self.codes[last])
                    at += 1
            return
        for value in values[:1] if same else values:
            if not same:
                bits.code(self.codes[abs(value)])
            if self.kind in (MOTION_X, MOTION_Y) and value:
                bits.put(value < 0, 1)

    def pack_differences(self, bits, values):
        value = values[0]
        if self.kind == FIRST_VALUES:
            bits.put(value, 11)
        else:
            bits.put(abs(value), 10)
            if value:
                bits.put(value < 0, 1)
        for i in range(1, len(values), 8):
            group = [b - a for a, b in zip(values[i - 1:], values[i:i + 8])]
            size = max(abs(d) for d in group).bit_length()
            if size and size < 15 and self.r.random() < 0.3:
                size += 1
            bits.put(size, 4)
            for difference in group if size else ():
                bits.put(abs(difference), size)
                if difference:
                    bits.put(difference < 0, 1)


# ---- a plane

DOUBLED_KINDS = (RUNS, TRANSFORMED, ONE_COLOR, TWO_COLORS, RAW)


class Plane:
    """Makes up the blocks of a plane of width x height pixels, both multiples of 8. is_key: nothing is taken from the last picture. kinds: the types of
    blocks to choose from."""

    def __init__(self, r, width, height, is_key, kinds):
        self.r, self.width, self.height = r, width, height
        self.kinds = [k for k in kinds if not (is_key and k in (SAME, MOVED, MOVED_CHANGED, MOVED_TRANSFORMED))] or [ONE_COLOR]
        self.lists = [[[] for _ in range(height // 8)] for _ in range(9)]
        self.color, self.first, self.difference = r.randrange(256), r.randrange(2048), 0
        self.wide_steps = r.random() < 0.3

    def next_color(self):
        if self.r.random() < 0.02:
            self.color = self.r.choice((0, 1, 16, 235, 255))                           # the ends of the converters' tables
            return self.color
        self.color = self.r.randrange(256) if self.wide_steps else (self.color + self.r.choice((-9, -2, -1, 0, 0, 0, 1, 2, 9))) & 0xff
        return self.color

    def block(self, bits, kind, row, x, y):
        """Puts what stands between the lists for a block, and adds its values to the lists."""
        r, lists = self.r, self.lists
        if kind in (MOVED, MOVED_CHANGED, MOVED_TRANSFORMED):
            lists[MOTION_X][row].append(r.randrange(-min(15, x), min(15, self.width - 8 - x) + 1))
            lists[MOTION_Y][row].append(r.randrange(-min(15, y), min(15, self.height - 8 - y) + 1))
        if kind == RUNS:
            bits.put(r.randrange(16), 4)
            pixel = 0
            while pixel < 63:
                count = min(r.choice((1, 2, 5, 16)), 64 - pixel)
                lists[RUN_LENGTHS][row].append(count - 1)
                lists[COLORS][row] += [self.next_color() for _ in range(1 if bits.chance() else count)]
                pixel += count
            if pixel == 63:
                lists[COLORS][row].append(self.next_color())
        elif kind == MOVED_CHANGED:
            differences(bits)
        elif kind == TRANSFORMED:
            self.first = min(2047, max(0, self.first + r.randrange(-90, 91)))
            lists[FIRST_VALUES][row].append(self.first)
            coefficients(bits)
        elif kind == ONE_COLOR:
            lists[COLORS][row].append(self.next_color())
        elif kind == MOVED_TRANSFORMED:
            self.difference = min(1023, max(-1023, r.choice((0, self.difference + r.randrange(-50, 51)))))
            lists[FIRST_DIFFERENCES][row].append(self.difference)
            coefficients(bits)
        elif kind == TWO_COLORS:
            lists[COLORS][row] += [self.next_color(), self.next_color()]
            lists[PATTERNS][row] += [r.getrandbits(8) for _ in range(8)]
        elif kind == RAW:
            lists[COLORS][row] += [self.next_color() for _ in range(64)]

    def packed(self):
        """The plane as bytes."""
        r, between, below = self.r, [], set()                                        # below: columns whose block a doubled one above covers
        kind = r.choice(self.kinds)
        for row in range(self.height // 8):
            bits, covered, column = Bits(r), below, 0
            below = set()
            while column < self.width // 8:
                if column in covered:
                    self.lists[TYPES][row].append(DOUBLED)
                    column += 2
                    continue
                if r.random() < 0.5:
                    kind = r.choice(self.kinds)
                fits = row % 2 == 0 and row + 2 <= self.height // 8 and column + 2 <= self.width // 8
                now = ONE_COLOR if kind == DOUBLED and not fits else kind
                self.lists[TYPES][row].append(now)
                if now == DOUBLED:
                    below.add(column)
                    doubled = r.choice(DOUBLED_KINDS)
                    self.lists[DOUBLED_TYPES][row].append(doubled)
                    self.block(bits, doubled, row, 0, 0)
                    column += 2
                else:
                    self.block(bits, now, row, column * 8, row * 8)
                    column += 1
            between.append(bits)
        bits = Bits(r)
        lists = {}
        for kind in (TYPES, DOUBLED_TYPES, COLORS, PATTERNS, MOTION_X, MOTION_Y, RUN_LENGTHS, FIRST_VALUES, FIRST_DIFFERENCES):
            lists[kind] = List(kind, bits, self.width)
        for row, own in enumerate(between):
            for kind in range(9):
                lists[kind].give(bits, self.lists[kind], row)
            bits.parts += own.parts
        return bits.words()


# ---- sound

class Track:
    """A sound track. ring: bytes of the ring of decoded sound."""

    def __init__(self, r, rate, channels, is_16_bits, is_cosine, ring, number):
        self.r, self.rate, self.channels, self.is_cosine, self.ring, self.id = r, rate, channels, is_cosine, ring, number
        self.type = rate | (STEREO if channels == 2 else 0) | (BITS_16 if is_16_bits else 0) | (IS_COSINE if is_cosine else NOT_COSINE)
        size = 2048 if rate >= 44100 else 1024 if rate >= 22050 else 512
        self.block_bytes = size * channels * 2 * 15 // 16
        self.spectra = channels if is_cosine else 1
        self.lines = size if is_cosine else size * channels
        half = (rate * (1 if is_cosine else channels) + 1) // 2
        self.bands = sum(start < half for start in BAND_STARTS)
        self.level = r.uniform(5, 45)

    def float_29(self, bits, largest):
        bits.put(self.r.randrange(largest), 5)
        bits.number(23)
        bits.chance()

    def block(self):
        r, bits = self.r, Bits(self.r)
        if self.is_cosine:
            bits.number(2)
        self.level = min(60, max(0, self.level + r.gauss(0, 3)))
        for _ in range(self.spectra):
            self.float_29(bits, 13)
            self.float_29(bits, 10)
            for band in range(self.bands):
                bits.put(min(255, max(0, int(self.level - band * 0.7 + r.gauss(0, 4)))), 8)
            line = 2
            while line < self.lines:
                count = 1
                if bits.chance(0.7):
                    number = r.randrange(16)
                    bits.put(number, 4)
                    count = RUNS_OF_LINES[number]
                end = min(self.lines, line + 8 * count)
                size = r.choice((0, 0, 1, 2, 4)) if line > 60 else r.choice((2, 3, 5))
                bits.put(size, 4)
                for _ in range(end - line if size else 0):
                    if bits.number(size):
                        bits.chance()
                line = end
        return bits.words()

    def frame(self, blocks=None):
        """The sound of a frame, with its size in front. blocks: how many, or chance decides."""
        if blocks is None:
            blocks = self.r.choice((0, 1, 1, 2))
        if not blocks:
            return struct.pack('<I', 0)
        size = blocks * self.block_bytes - self.r.choice((0, 0, 4 * self.r.randrange(1, 60)))
        data = struct.pack('<I', size) + b''.join(self.block() for _ in range(blocks))
        return struct.pack('<I', len(data)) + data


# ---- the film

class Film:
    """A made-up film. version: the letter in its first bytes, f to i. flags: ALPHA, GRAY and a size (k_movie_size). lead: the seconds that the sound in
    the file is ahead of its picture; without it each frame has as much sound as chance wants. still: only a few blocks change from one picture to the
    next."""

    def __init__(self, r, version, width, height, frames, flags, tracks, rate=(30, 1), lead=None, still=False):
        self.still = still
        self.r, self.version, self.width, self.height, self.flags, self.tracks, self.rate = r, version, width, height, flags, tracks, rate
        self.is_old = version in 'fgh'
        self.keys = [i == 0 or r.random() < 0.15 for i in range(frames)]

        def sound_before(track, i):
            """How many blocks of a track the file has in front of its frame i: all that is heard until `lead` seconds after that picture comes."""
            seconds = min(i * rate[1] / rate[0] + lead, frames * rate[1] / rate[0]) if i else 0
            return math.ceil(seconds * track.rate * track.channels * 2 / track.block_bytes)          # 2 bytes for each sample
        self.frames = [self.frame(is_key, [None if lead is None else sound_before(track, i + 1) - sound_before(track, i) for track in tracks])
                       for i, is_key in enumerate(self.keys)]

    def plane(self, width, height, is_key):
        """A plane, whose size is rounded up to whole blocks."""
        kinds = list(range(10)) if self.r.random() < 0.5 else self.r.sample(range(10), self.r.randrange(1, 5))
        if self.still:
            kinds = [SAME] * 40 + kinds
        elif self.r.random() < 0.4:
            kinds += [SAME] * 8
        return Plane(self.r, -(-width // 8) * 8, -(-height // 8) * 8, is_key, kinds).packed()

    def frame(self, is_key, blocks):
        """A frame: its sound, then its picture. blocks: how many blocks of each track go into it, see Track.frame."""
        data = b''.join(track.frame(count) for track, count in zip(self.tracks, blocks))
        if self.flags & ALPHA:
            plane = self.plane(self.width, self.height, is_key)
            data += struct.pack('<I', len(plane) + 4) + plane
        plane = self.plane(self.width, self.height, is_key)
        data += plane if self.is_old else struct.pack('<I', len(plane) + 4) + plane
        if not self.flags & GRAY:
            data += b''.join(self.plane((self.width + 1) // 2, (self.height + 1) // 2, is_key) for _ in range(2))
        return data

    def packed(self):
        """The file."""
        frames, start = self.frames, 0x2c + 12 * len(self.tracks) + 4 * (len(self.frames) + 1)
        offsets, at = [], start
        for data, is_key in zip(frames, self.keys):
            offsets.append(at | is_key)
            at += len(data)
        offsets.append(at)
        head = b'BIK' + self.version.encode() + struct.pack('<10I', at - 8, len(frames), max(map(len, frames)), len(frames), self.width, self.height,
                                                            *self.rate, self.flags, len(self.tracks))
        for what in ('ring', 'type', 'id'):
            head += b''.join(struct.pack('<I', getattr(track, what)) for track in self.tracks)
        return head + struct.pack(f'<{len(offsets)}I', *offsets) + b''.join(frames)
