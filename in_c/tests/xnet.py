"""The sums of the network library: the checksum of the protocols of the internet, and the one of the settings on the disk."""
import itertools
import struct
from ctypes import c_uint32, c_void_p

from compare import generator, same

LIBRARY = 'xnet'


def sums(o, c):
    r = generator('sums')
    checksum = c.function('checksum_add', c_uint32, c_uint32, c_void_p, c_uint32)
    dwords = c.function('sum_dwords', c_uint32, c_void_p, c_uint32)

    # Pieces of less than two dwords leave the original early, by the jumps at 3dfe80.
    seen = o.watch(0x3dfe80, 0x3dfe90)
    for case in range(13 * 8 * 6):
        o.forget()
        size, at = case % 13, case // 13 % 8
        data, start = r.randbytes(size) if case % 5 else b'\xff' * size, r.choice((0, 0xffff, r.getrandbits(32)))
        seen.clear()
        result = o.call(0x3dfe90, start, o.place(data, at), size, pops=12)
        same(0x3dfe80 if seen else 0x3dfe90, 'checksum_add', result, checksum(start, data, size), f'{size} bytes at {at}, start {start:x}')
    for case in range(6000):
        o.forget()
        size = r.randint(0, 200) if case % 10 else r.randint(200, 1600)
        # much of ffh and 0, so that carries and sums of exactly ffffh occur
        data = bytes(r.choice((0, 255, 255, r.randrange(256))) for _ in range(size)) if case % 3 else r.randbytes(size)
        if case % 7 == 0:
            data = r.choice((b'\0', b'\xff')) * size
        at = case % 8
        if case % 5 == 0 and size >= 12:
            # The sum of the dwords, its carries added again, comes near to ffffffffh, so that its two halves give one more carry.
            size, at = size & ~3, at & 4
            data = data[:size - 4]
            data += struct.pack('<I', (0xffffffff - r.randint(0, 3) - sum(struct.unpack(f'<{size // 4 - 1}I', data))) % 0xffffffff)
        start = r.choice((0, 0xffff, r.getrandbits(16), r.getrandbits(32)))
        same(0x3dfe90, 'checksum_add', o.call(0x3dfe90, start, o.place(data, at), size, pops=12), checksum(start, data, size),
             f'{size} bytes at {at}, start {start:x}')
        same(0x3cf9ac, 'sum_dwords', o.call(0x3cf9ac, o.place(data, at), size, pops=8), dwords(data, size), f'{size} bytes')

    # n numbers with all bits set and a small one: with the carries added the sum is too large once more. For the checksum `start` then makes a sum
    # that is just too large, too.
    for n, small, change in itertools.product((2, 3, 17, 300), (1, 2), (-1, 0, 1)):
        data, start = b'\xff\xff' * n + struct.pack('<H', small), 0x10000 - small + change & 0xffff
        same(0x3dfe90, 'checksum_add', o.call(0x3dfe90, start, o.place(data), len(data), pops=12), checksum(start, data, len(data)),
             f'{n} times ffffh')
        data = b'\xff' * 4 * n + struct.pack('<I', small + change)
        same(0x3cf9ac, 'sum_dwords', o.call(0x3cf9ac, o.place(data), len(data), pops=8), dwords(data, len(data)),
             f'{n} times ffffffffh')

    # Several pieces give the same as one.
    for _ in range(300):
        data = r.randbytes(2 * r.randint(2, 100))
        cut = 2 * r.randint(0, len(data) // 2)
        same(0x3dfe90, 'checksum_add', o.call(0x3dfe90, 0, o.place(data, 1), len(data), pops=12), checksum(checksum(0, data[:cut], cut), data[cut:],
                                                                                                          len(data) - cut), 'in two pieces')


WITHOUT = {0x3d0c9f: 'calls code that the server has sent, and clears registers after it'}
GROUPS = [sums]
