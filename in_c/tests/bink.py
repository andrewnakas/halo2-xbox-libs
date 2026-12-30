"""The picture converters of the movie player."""
import ctypes
import struct
from ctypes import Structure, c_int32, c_ubyte, c_uint, c_void_p

from compare import generator, memory_of, same
from ported import addresses

LIBRARY = 'bink'
TABLES = {'g_place': 80, 'g_difference_tables': 0x2000, 'g_gray_16': 0x400, 'g_mmx_gray_to_16': 8, 'g_mmx_scale_16': 8, 'g_mmx_top_16': 8,
          **{f'g_{color}_{what}': 8 for color in ('blue', 'green', 'red') for what in ('place', 'lost')}}
SET_SURFACE = 0x3eab30
SURFACES = {'4444': 7, '5551': 8, '555': 9, '565': 10, '556': 11, '466': 12, '32': 3}
POINTERS = ('to', 'to_2', 'from', 'from_2', 'from_u', 'from_v', 'alpha', 'alpha_2')

# address -> name, bytes of the surface for a pixel of the picture, the surfaces it is tried with (those for YUY2 use no table, so any will do), the
# smallest count of groups of 4 pixels
EVERY_16 = ('5551', '555', '565', '556', '466', '4444')
CONVERTERS = {
    0x3f02e0: ('rgb16_mmx', 2, EVERY_16, 1), 0x3f0530: ('rgb16_odd_mmx', 2, EVERY_16, 1),
    0x3edc20: ('rgb32_mmx', 4, ('32',), 1), 0x3ede70: ('rgb32_odd_mmx', 4, ('32',), 1),
    0x3eeff0: ('rgba32_mmx', 4, ('32',), 1), 0x3ef290: ('rgba32_odd_mmx', 4, ('32',), 1),
    0x3f17b0: ('rgba4444_mmx', 2, ('4444',), 1), 0x3f1a10: ('rgba4444_odd_mmx', 2, ('4444',), 1),
    0x3f2cd0: ('rgba5551_mmx', 2, ('5551',), 1), 0x3f2f30: ('rgba5551_odd_mmx', 2, ('5551',), 1),
    0x3f40e0: ('wide_gray_16_mmx', 4, EVERY_16, 2), 0x3f4220: ('wide_16_mmx', 4, EVERY_16, 1), 0x3f4480: ('wide_odd_16_mmx', 4, EVERY_16, 1),
    0x3f4780: ('gray_16_mmx', 2, EVERY_16, 2), 0x3f4890: ('gray_16_table', 2, EVERY_16, 1),
    0x3f4980: ('wide_gray_32_mmx', 8, ('32',), 2), 0x3f4b40: ('wide_32_mmx', 8, ('32',), 1), 0x3f4dc0: ('wide_odd_32_mmx', 8, ('32',), 1),
    0x3f50e0: ('gray_32_mmx', 4, ('32',), 2),
    0x3f3df0: ('yuy2_mmx', 2, ('32',), 2), 0x3f3ee0: ('yuy2_wide_gray_mmx', 4, ('32',), 1), 0x3f3f80: ('yuy2_wide_mmx', 4, ('32',), 1),
    0x3f4040: ('yuy2_gray_mmx', 2, ('32',), 1)}
GUARD = 32


class Place(Structure):
    _fields_ = [(name, c_void_p) for name in POINTERS] + [('pitch', c_int32), ('surface', c_void_p)]


def set_surface(o, c, surface):
    """Has the original fill its tables for a pixel format, and gives them to the C version."""
    o.call(SET_SURFACE, SURFACES[surface], pops=4)
    at = addresses()
    for table, size in TABLES.items():
        if table != 'g_place':
            c.variable(table, c_ubyte * size)[:] = o.read(at[table], size)


def converters(o, c):
    r = generator('converters')
    at = addresses()['g_place']
    place = c.variable('g_place', Place)
    for surface in SURFACES:
        set_surface(o, c, surface)
        for address, (name, pixel, surfaces, step) in CONVERTERS.items():
            if surface not in surfaces:
                continue
            convert = c.function(name, None, c_uint)
            for case in range(60):
                o.forget()
                fours = step * r.randint(1, 6)
                count = 4 * fours
                # any values, or those near black and white
                pick = (lambda: r.randrange(256), lambda: r.choice((0, 15, 16, 17, 234, 235, 236, 254, 255, 128)))[case % 2]
                sizes = {'to': count * pixel, 'to_2': count * pixel, 'from': count, 'from_2': count, 'from_u': count // 2 + 1,
                         'from_v': count // 2 + 1, 'alpha': 2 * count, 'alpha_2': 2 * count}
                data = {n: bytes(pick() for _ in range(size)) + b'\xee' * GUARD for n, size in sizes.items()}
                theirs = {n: o.place(d, r.randrange(16)) for n, d in data.items()}
                ours = {n: memory_of(d) for n, d in data.items()}
                o.write(at, struct.pack('<8Iii', *(theirs[n] for n in POINTERS), 0, 0))
                for n in POINTERS:
                    setattr(place, n, ctypes.addressof(ours[n]))
                o.call(address, fours, pops=4)
                convert(fours)
                moved = [a - theirs[n] for n, a in zip(POINTERS, struct.unpack('<8I', o.read(at, 32)))]
                mine = [getattr(place, n) - ctypes.addressof(ours[n]) for n in POINTERS]
                if name == 'rgba5551_odd_mmx':      # alpha_2 goes on behind alpha
                    moved[7] = moved[7] + theirs['alpha_2'] - theirs['alpha']
                    mine[7] = mine[7] + ctypes.addressof(ours['alpha_2']) - ctypes.addressof(ours['alpha'])
                same(address, name, moved, mine, f'{surface}, {count} pixels: how far the pointers move')
                for row in ('to', 'to_2'):
                    same(address, name, o.read(theirs[row], len(data[row])), bytes(ours[row]), f'{surface}, {count} pixels, row {row}')


def all_colors(o, c):
    """Each brightness with each U and with each V, for a converter of each of the formats 565, 32 bits and 4444."""
    at = addresses()['g_place']
    place = c.variable('g_place', Place)
    for surface, address in (('565', 0x3f02e0), ('32', 0x3edc20), ('4444', 0x3f17b0)):
        set_surface(o, c, surface)
        name = CONVERTERS[address][0]
        convert = c.function(name, None, c_uint)
        light = bytes(range(256))
        for color in range(256):
            o.forget()
            data = {'to': bytes(1024), 'to_2': bytes(1024), 'from': light, 'from_2': light[::-1], 'from_u': bytes([color] * 128),
                    'from_v': bytes((color * 7 + i) & 255 for i in range(128)), 'alpha': light, 'alpha_2': light}
            theirs = {n: o.place(d) for n, d in data.items()}
            ours = {n: memory_of(d) for n, d in data.items()}
            o.write(at, struct.pack('<8Iii', *(theirs[n] for n in POINTERS), 0, 0))
            for n in POINTERS:
                setattr(place, n, ctypes.addressof(ours[n]))
            o.call(address, 64, pops=4)
            convert(64)
            same(address, name, o.read(theirs['to'], 1024) + o.read(theirs['to_2'], 1024), bytes(ours['to']) + bytes(ours['to_2']), f'U {color}')


GROUPS = [converters, all_colors]
