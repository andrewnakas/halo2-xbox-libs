"""zlib: data of many kinds is packed and unpacked, also with too little room, cut off, altered, and with settings that it refuses."""
import struct

from beside import Cases, block, cases, number

PACK, UNPACK = 0x2cb510, 0x2cb5b0
WORDS = ('the', 'signal', 'of', 'a', 'packet', 'is', 'lost', 'and', 'nobody', 'waits', 'for', 'it', 'any', 'longer', 'than', 'one', 'second')


def original(o, pack, level, room, own_memory, data):
    """Calls the original, whose arguments are partly in registers because it was linked together with the game."""
    source, target = o.place(data + b'\xab' * 16), o.place(b'\xee' * room + b'\xab' * 16)
    length = o.place(struct.pack('<I', room))
    if own_memory and not hasattr(o, 'give'):
        o.give = o.callback(lambda a: o.allocate(a(1) * a(2)), 12)
        o.take_back = o.callback(lambda a: 0, 8)
    memory = (o.give, o.take_back) if own_memory else (0, 0)
    registers = {'eax': source, 'ecx': len(data), 'edx': target}
    if pack:
        result = o.call(PACK, length, level, *memory, 0, pops=20, registers=registers)
    else:
        result = o.call(UNPACK, *memory, 0, pops=12, registers={**registers, 'edi': length})
    return [('the result', result), ('the length', struct.unpack('<I', o.read(length, 4))[0]), ('the room', o.read(target, room))]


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
    """Bytes in which three neighbors come back after about 4,096 bytes: from there on zlib does not take so short a match."""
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


@cases(280)
def unpacking(o, r, turn):
    if turn >= 220:                 # bytes that never were packed, behind a header that is right
        return run(o, 'any bytes behind the header', 0, 0, 4000, 1, b'\x78\x9c' + r.randbytes(r.randint(0, 200)))
    data = sample(r, KINDS[turn % 5], r.choice((0, 1, 5, 300, 2000, 9000)) if turn > 4 else 70000)
    _, length, packed = (v for _, v in original(o, 1, r.randint(0, 9), len(data) + len(data) // 500 + 64, 1, data))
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


TESTS = Cases('zlib', [packing, unpacking])
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('adler32.c', '#define BASE 65521L', '#define BASE 65519L',
     'the checksum is made with another number'),
    ('deflate.c', '#  define TOO_FAR 4096', '#  define TOO_FAR 4095',
     'a match of three bytes that lies 4,096 bytes back is not taken'),
    ('trees.c', 'if (static_lenb <= opt_lenb) opt_lenb', 'if (static_lenb <= opt_lenb + 8) opt_lenb',
     "the fixed codes are taken although codes of the block's own are shorter"),
]
