"""Check push words using the nouveau and nxdk NV097 methods in native/d3d8/chip/graphics_chip.c."""
import struct

# A packet on subchannel zero advances one method per word unless bit 30 is set.
SET_BEGIN_END, ARRAY_ELEMENT16, ARRAY_ELEMENT32, DRAW_ARRAYS = 0x17fc, 0x1800, 0x1808, 0x1810
SET_VERTEX_DATA2F_M, SET_VERTEX_DATA4UB = 0x1880, 0x1940
SET_ZSTENCIL_CLEAR_VALUE, SET_CLEAR_RECT_HORIZONTAL = 0x1d8c, 0x1d98
SET_SURFACE_CLIP_HORIZONTAL, SET_WINDOW_CLIP_TYPE = 0x200, 0x2b4
SET_WINDOW_CLIP_HORIZONTAL, SET_WINDOW_CLIP_VERTICAL = 0x2c0, 0x2e0
SET_COMPOSITE_MATRIX, SET_TEXTURE_MATRIX, SET_TEXTURE_MATRIX_ENABLE = 0x680, 0x6c0, 0x420
SET_TEXGEN_S, SET_VERTEX4F, BREAK_VERTEX_BUFFER_CACHE, SET_TRANSFORM_PROGRAM_START = 0x3c0, 0x1518, 0x1710, 0x1ea0


def packet(method, *values, repeat=False):
    header = method | len(values) << 18 | int(repeat) << 30
    return struct.pack('<I', header) + b''.join(struct.pack('<f' if isinstance(v, float) else '<I', v) for v in values)


def edges(first, stop):
    return first | (stop - 1) << 16


def rectangles():
    """Window registers use last pixels. Surface clip uses width and height."""
    yield packet(SET_SURFACE_CLIP_HORIZONTAL, 640 << 16, 480 << 16)
    yield packet(SET_WINDOW_CLIP_TYPE, 1)
    for i, (x, y, right, bottom) in enumerate(((13, 21, 77, 65), (200, 99, 320, 175))):
        yield packet(SET_WINDOW_CLIP_HORIZONTAL + 4 * i, edges(x, right))
        yield packet(SET_WINDOW_CLIP_VERTICAL + 4 * i, edges(y, bottom))
    yield packet(SET_SURFACE_CLIP_HORIZONTAL, 64 << 16 | 13, 44 << 16 | 21)
    yield packet(SET_WINDOW_CLIP_TYPE, 0)
    yield packet(SET_WINDOW_CLIP_HORIZONTAL, 640 << 16)
    yield packet(SET_WINDOW_CLIP_VERTICAL, 480 << 16)
    for x, y in ((edges(20, 77), edges(21, 65)), (edges(200, 220), edges(99, 132))):
        yield packet(SET_CLEAR_RECT_HORIZONTAL, x, y)
        yield packet(SET_ZSTENCIL_CLEAR_VALUE, 0, 20 << 11 | 23 << 5 | 31, 0xf0)


def transforms():
    """The chip multiplies column vectors. Projected texture coordinates divide S and T by W."""
    columns = list(zip(*[range(i, i + 4) for i in (1, 5, 9, 13)]))
    yield packet(SET_COMPOSITE_MATRIX, *(float(v) for row in columns for v in row))
    yield packet(SET_VERTEX_DATA4UB + 11 * 4, 0xff000000)
    yield packet(SET_TEXGEN_S + 2 * 16, 0x2401, 0x2401, 0x2401)
    for stage in range(4):
        yield packet(SET_TEXTURE_MATRIX_ENABLE + stage * 4, int(stage == 2))
        if stage == 2:
            rows = (columns[0], columns[1], (0, 0, 0, 0), columns[2])
            yield packet(SET_TEXTURE_MATRIX + stage * 64, *(float(v) for row in rows for v in row))


def picture(program):
    """A clear includes the last pixel. Each position completes one vertex with the preceding RGBA color."""
    from own_answers import answer
    begin, end = packet(SET_BEGIN_END, 5), packet(SET_BEGIN_END, 0)
    expected = packet(SET_CLEAR_RECT_HORIZONTAL, 639 << 16, 479 << 16)
    expected += packet(SET_ZSTENCIL_CLEAR_VALUE, 0, 0xff183060, 0xf0)
    expected += begin + packet(0x1900 + 9 * 4, 0x7fff8000)
    for rgba, x, y in ((0xff204080, 20., 30.), (0xff563412, 120., 90.)):
        expected += packet(SET_VERTEX_DATA4UB + 3 * 4, rgba) + packet(SET_VERTEX_DATA2F_M, x, y)
    expected += packet(SET_VERTEX_DATA4UB + 3 * 4, 0xff01cdab) + packet(SET_VERTEX4F, 20., 90., 0., 1.)
    expected += end + packet(BREAK_VERTEX_BUFFER_CACHE, 0)
    # DRAW_ARRAYS holds a 24-bit first vertex and an 8-bit count minus one. The last batch has one vertex.
    expected += begin + packet(DRAW_ARRAYS, 0xff000011, 0xff000111, 529, repeat=True) + end
    # Each pair shares a word. The odd index uses the 32-bit method.
    expected += begin + packet(ARRAY_ELEMENT16, 3 | 7 << 16, repeat=True) + packet(ARRAY_ELEMENT32, 2) + end
    expected += packet(SET_TRANSFORM_PROGRAM_START, 7)
    expected += b''.join(rectangles()) + b''.join(transforms())
    actual = answer(program, b'')
    for i in range(0, max(len(actual), len(expected)), 4):
        if actual[i:i + 4] != expected[i:i + 4]:
            return f'word {i // 4} expected {expected[i:i + 4].hex()}, got {actual[i:i + 4].hex()}'
    return ''
