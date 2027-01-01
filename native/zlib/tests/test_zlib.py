"""Compare program.cpp with the original. Start with packing for one call or pieces for a stream.
Without the game, own_answers.compression borrows sample and KINDS. See own_streams.py for the other checks."""
import struct

from beside import Cases, block, cases, number

PACK, UNPACK = 0x2cb510, 0x2cb5b0
# functions of zlib itself, which these two call; src/zlib/one_call.cpp lists them
BEGIN_PACKING, PACK_PIECE, END_PACKING, BEGIN_UNPACKING, UNPACK_PIECE, END_UNPACKING = 0x2cb640, 0x2cb960, 0x2cbbf0, 0x2cc8d0, 0x2cc9d0, 0x2cc890
VERSION_TEXT = 0x45d934
NO_FLUSH, PARTIAL_FLUSH, SYNC_FLUSH, FULL_FLUSH, FINISH = range(5)
STREAM_END, BUFFER_ERROR, UNKNOWN = 1, -5, 2
STREAM_SIZE = 0x38                  # bytes of a z_stream, and the places in it
NEXT_IN, AVAIL_IN, TOTAL_IN, NEXT_OUT, AVAIL_OUT, TOTAL_OUT, STATE, CHECKSUM = 0, 4, 8, 0xc, 0x10, 0x14, 0x1c, 0x30
DATA_TYPE = 0x1c                    # in the state for packing
WORDS = ('the', 'signal', 'of', 'a', 'packet', 'is', 'lost', 'and', 'nobody', 'waits', 'for', 'it', 'any', 'longer', 'than', 'one', 'second')


OWNER = 5                           # the word with which a caller's functions for memory know whose it is


class Memory:
    """The caller's functions for memory, as addresses for the original. left: see g_left_behind in native/zlib/program.cpp."""

    def __init__(self, o):
        self.o, self.left = o, 0
        self.functions = o.callback(self.allocate, 12), o.callback(self.release, 8)

    def allocate(self, a):
        self.left += 1 if a(0) == OWNER else 1000
        return self.o.allocate(a(1) * a(2))

    def release(self, a):
        self.left += -1 if a(0) == OWNER else 1000


def original(o, pack, level, room, own_memory, data):
    """Calls the original, whose arguments are partly in registers because it was linked together with the game."""
    source, target = o.place(data + b'\xab' * 16), o.place(b'\xee' * room + b'\xab' * 16)
    length = o.place(struct.pack('<I', room))
    memory = Memory(o)
    functions = memory.functions if own_memory else (0, 0)
    registers = {'eax': source, 'ecx': len(data), 'edx': target}
    if pack:
        result = o.call(PACK, length, level, *functions, OWNER, pops=20, registers=registers)
    else:
        result = o.call(UNPACK, *functions, OWNER, pops=12, registers={**registers, 'edi': length})
    return [('the result', result), ('the length', struct.unpack('<I', o.read(length, 4))[0]), ('the room', o.read(target, room)),
            ('memory left behind', memory.left)]


def sample(r, kind, size):
    """Data to pack."""
    if kind == 'text':
        text = ' '.join(r.choice(WORDS) for _ in range(size // 3 + 1))
        return text[:size].encode()
    if kind == 'any bytes':
        return r.randbytes(size)
    if kind == 'one byte':
        return bytes([r.randrange(256)]) * size
    if kind == 'records':           # as a game has them: numbers of 32 bits that change little from one to the next
        return b''.join(struct.pack('<If', i // 3, 1.5 * (i % 7)) for i in range(size // 8 + 1))[:size]
    parts = b''                     # pieces of all kinds, with repeats that lie far apart
    while len(parts) < size:
        at = r.randrange(len(parts)) if parts else 0
        parts += r.choice((r.randbytes(r.randint(1, 300)), parts[at:at + r.randint(3, 600)], bytes(r.randint(1, 400))))
    return parts[:size]


KINDS = ('text', 'any bytes', 'one byte', 'records', 'mixed')


def run(o, name, pack, level, room, own_memory, data):
    message = number(pack) + number(level) + number(room) + number(own_memory) + block(data)
    return name, message, original(o, pack, level, room, own_memory, data)


def far_triples(r, size):
    """Repeat triples at distances around 4,096 bytes. deflate_slow discards three-byte matches beyond that distance."""
    data = bytearray(r.randbytes(size))
    for at in range(4097, size - 3, 5):
        back = r.choice((4095, 4096, 4097))
        data[at:at + 3] = data[at - back:at - back + 3]
    return bytes(data)


@cases(116)
def packing(o, r, turn):
    kind = KINDS[turn % 5]
    if turn >= 108:
        return run(o, f'far matches of three bytes, level {turn - 106}', 1, turn - 106, 8000, 1, far_triples(r, 7000))
    if turn < 55:
        level, size = turn // 5 - 1, r.choice((0, 1, 2, 3, 258, 259, 1000, 4000, 9000))
        return run(o, f'{size} bytes of {kind}, level {level}', 1, level, size + size // 500 + 64, r.randrange(2), sample(r, kind, size))
    if turn < 60:                   # longer than the window of 32 KB
        return run(o, f'70000 bytes of {kind}', 1, r.choice((1, 4, 6, 9)), 80000, 1, sample(r, kind, 70000))
    if turn < 63:
        level = (-2, 10, 100)[turn - 60]
        return run(o, f'level {level}, which it refuses', 1, level, 100, 1, b'abc')
    data = sample(r, kind, r.randint(1, 3000))
    room = r.choice((0, 1, 2, 5, 11, 12, len(data) // 4, len(data) // 2))
    return run(o, f'{len(data)} bytes into {room}', 1, r.randint(0, 9), room, 1, data)


# what the first two bytes say, and those that say it: they are one number, which has to be a multiple of 31
HEADERS = (('a dictionary, and its checksum', b'\x78\xbb\1\2\3\4'), ('half of its checksum', b'\x78\xbb\1\2'), ('no multiple of 31', b'\x78\x9d'),
           ('another way to pack', b'\x79\x9d'), ('a window of 64 KB', b'\x88\x1c'), ('a window of 256 bytes', b'\x08\x1d'), ('nothing more', b'\x78'))


@cases(280 + len(HEADERS))
def unpacking(o, r, turn):
    if turn >= 280:
        what, header = HEADERS[turn - 280]
        return run(o, f'header: {what}', 0, 0, 500, 1, header + b'\3\0\0\0\0\1' * (len(header) > 4 or what.startswith('a window')))
    if turn >= 220:                 # bytes that never were packed, behind a header that is right
        return run(o, 'any bytes behind the header', 0, 0, 4000, 1, b'\x78\x9c' + r.randbytes(r.randint(0, 200)))
    data = sample(r, KINDS[turn % 5], r.choice((0, 1, 5, 300, 2000, 9000)) if turn > 4 else 70000)
    _, length, packed, _ = (v for _, v in original(o, 1, r.randint(0, 9), len(data) + len(data) // 500 + 64, 1, data))
    packed = bytearray(packed[:length])
    what = ('whole', 'whole, with bytes behind it', 'cut off', 'one bit changed', 'several bytes changed', 'little room')[turn % 6]
    if what == 'whole, with bytes behind it':
        packed += r.randbytes(9)
    elif what == 'cut off':
        packed = packed[:r.randrange(len(packed))]
    elif what == 'one bit changed':
        packed[r.randrange(len(packed))] ^= 1 << r.randrange(8)
    elif what == 'several bytes changed':
        for _ in range(r.randint(2, 6)):
            packed[r.randrange(len(packed))] = r.randrange(256)
    room = len(data) + r.choice((0, 0, 1, 50))
    if what == 'little room':
        room = r.randint(0, len(data))
    o.forget()
    return run(o, f'{len(packed)} packed bytes, {what}', 0, 0, room, r.randrange(2), bytes(packed))


class Stream:
    """A z_stream of the original."""

    def __init__(self, o):
        self.o, self.memory = o, Memory(o)
        self.at = o.place(bytes(32) + struct.pack('<3I', *self.memory.functions, OWNER) + bytes(STREAM_SIZE - 44))

    def number(self, place):
        return struct.unpack('<I', self.o.read(self.at + place, 4))[0]

    def give(self, data, size, count, to, room):
        """The next piece of input, after what has been used, and the room for the output."""
        used, written = self.number(TOTAL_IN), self.number(TOTAL_OUT)
        self.o.write(self.at + NEXT_IN, struct.pack('<2I', data + used, min(count, size - used)))
        self.o.write(self.at + NEXT_OUT, struct.pack('<2I', to + written, room))

    def left(self):
        return [('input left', self.number(AVAIL_IN)), ('room left', self.number(AVAIL_OUT))]


WANTS_DICTIONARY = b'\x78\xbb\x81\x72\x63\x54\0\0'         # the head of a stream that asks for a dictionary with this checksum


def signed(status):
    """Interpret the original's 32-bit return value as a signed zlib status."""
    return status - (1 << 32) if status >> 31 else status


def in_pieces(o, level, window_bits, memory_level, strategy, is_unknown, data, steps, unpack_steps):
    """run_pieces of native/zlib/program.cpp, with the original."""
    stream, size = Stream(o), len(data)
    result = signed(o.call(BEGIN_PACKING, level, 8, memory_level, strategy, STREAM_SIZE, pops=20,
                           registers={'eax': VERSION_TEXT, 'ecx': window_bits, 'edx': stream.at}))
    found = [('beginning to pack', result & 0xffffffff)]
    if result:
        result = o.call(BEGIN_UNPACKING, STREAM_SIZE, pops=4, registers={'eax': VERSION_TEXT, 'ecx': window_bits, 'esi': stream.at})
        found.append(('beginning to unpack', result))
        if not result:
            place = o.place(WANTS_DICTIONARY)
            for _ in WANTS_DICTIONARY:
                stream.give(place, len(WANTS_DICTIONARY), 1, o.place(b'0'), 1)
                found += [('wanting a dictionary', o.call(UNPACK_PIECE, registers={'eax': stream.at, 'edx': SYNC_FLUSH})), ('which', stream.number(CHECKSUM))]
            o.call(END_UNPACKING, registers={'eax': stream.at})
        return found + [('memory left behind', stream.memory.left)]
    source, room = o.place(data), 2 * size + 1000 + 20 * len(steps)
    packed, unpacked, state = o.place(bytes(room)), o.place(bytes(size + 1)), stream.number(STATE)
    if is_unknown:
        o.write(state + DATA_TYPE, bytes([UNKNOWN]))
    for count, flush, piece in steps + [(size, FINISH, room)] * 5:
        stream.give(source, size, count, packed, min(piece, room - stream.number(TOTAL_OUT)))
        result = signed(o.call(PACK_PIECE, flush, pops=4, registers={'ebx': stream.at}))
        found += [('packing', result & 0xffffffff), *stream.left()]
        if result == STREAM_END:
            break
    length = stream.number(TOTAL_OUT)
    found += [('kind of data', o.read(state + DATA_TYPE, 1)[0]), ('end of packing', o.call(END_PACKING, registers={'esi': stream.at})),
              ('packed', o.read(packed, length))]
    result = signed(o.call(BEGIN_UNPACKING, STREAM_SIZE, pops=4, registers={'eax': VERSION_TEXT, 'ecx': window_bits, 'esi': stream.at}))
    found.append(('beginning to unpack', result & 0xffffffff))
    for count, piece, flush in unpack_steps + [(length, size + 1, FINISH)] * 5:
        if result < 0 or result == STREAM_END:
            break
        stream.give(packed, length, count, unpacked, min(piece, size + 1 - stream.number(TOTAL_OUT)))
        result = signed(o.call(UNPACK_PIECE, registers={'eax': stream.at, 'edx': flush}))
        found += [('unpacking', result & 0xffffffff), *stream.left()]
        result = 0 if result == BUFFER_ERROR else result
    back = o.read(unpacked, stream.number(TOTAL_OUT))
    if back != data:
        raise ValueError('the original does not give the data back')
    return found + [('unpacked', back), ('end of unpacking', o.call(END_UNPACKING, registers={'eax': stream.at})), ('memory left behind', stream.memory.left)]


# level, bits of the window, memory, strategy, whether the kind of data is unknown: no such window, one that is too small, no such memory, strategy, level
REFUSED = (6, 16, 8, 0, 0), (6, 7, 8, 0, 0), (6, 15, 10, 0, 0), (6, 15, 8, 3, 0), (10, 15, 8, 0, 0)


@cases(80)
def pieces(o, r, turn):
    """Packing and unpacking piece by piece, with all kinds of flushes, windows, sizes of the state and strategies, which one_call.cpp never asks
    for. Each packing flush is requested twice. The second step offers no input and more room for output."""
    kind, level, window_bits = KINDS[turn % 5], r.randrange(-1, 10), r.choice((9, 10, 12, 15))
    data = sample(r, kind, r.choice((0, 10, 700, 5000, 20000)))
    if turn % 3 == 0:
        window_bits = -window_bits
    is_unknown = turn % 2
    if is_unknown:                  # zlib finds out whether it is text: so some of the bytes become such as no text has, more or fewer
        share = r.choice((0, 0.05, 0.1, 0.15, 0.3))
        data = bytes(r.randrange(128, 256) if r.random() < share else one for one in data)
    settings = level, window_bits, r.randrange(1, 10), r.randrange(3), is_unknown
    is_refused = turn >= 80 - len(REFUSED)
    if is_refused:
        settings = REFUSED[turn - 80]
    steps, unpack_steps = [], []
    while not is_refused and len(steps) < 60:
        flush = r.choice((NO_FLUSH, NO_FLUSH, PARTIAL_FLUSH, SYNC_FLUSH, FULL_FLUSH))
        steps.append((r.choice((0, 1, 50, 1000, 4000)), flush, r.choice((1, 7, 300, 3000))))
        if flush != NO_FLUSH:
            steps.append((0, flush, 40000))
    for _ in range(r.randrange(60)):
        unpack_steps.append((r.choice((1, 2, 3, 20, 500)), r.choice((0, 1, 100, 3000)), SYNC_FLUSH if r.randrange(3) else FINISH))
    if turn % 5 == 2:               # offer one byte at a time for up to 1,000 steps, then finish with the rest
        unpack_steps = [(1, 3000, SYNC_FLUSH)] * 1000
    message = number(2) + b''.join(number(n) for n in settings) + block(data)
    message += block(b''.join(map(number, sum(steps, ())))) + block(b''.join(map(number, sum(unpack_steps, ()))))
    return f'{len(data)} bytes of {kind}, level {level}, window {window_bits}', message, in_pieces(o, *settings, data, steps, unpack_steps)


TESTS = Cases('zlib', [packing, unpacking, pieces])
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('adler32.c', '#define BASE 65521L', '#define BASE 65519L',
     'the checksum is made with another number'),
    ('deflate.c', '#  define TOO_FAR 4096', '#  define TOO_FAR 4095',
     'a match of three bytes that lies 4,096 bytes back is not taken'),
    ('trees.c', 'if (static_lenb <= opt_lenb) opt_lenb', 'if (static_lenb <= opt_lenb + 8) opt_lenb',
     "the fixed codes are taken although codes of the block's own are shorter"),
    ('trees.c', 'if (1 + s->last_eob_len + 10 - s->bi_valid < 9) {', 'if (0) {', 'after a partial flush the other side sometimes waits for the last bytes'),
]
