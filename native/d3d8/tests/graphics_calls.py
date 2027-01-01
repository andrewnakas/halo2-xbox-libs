"""What the runs of the graphics library do again and again: they make a device, textures, shaders and streams, and choose values for states. Begin with
make_device. The numbers here are public ones, or stand in include/d3d8_lib.h."""
import random
import struct


# numbers of the public list of formats, the chip's own
A1R5G5B5, X1R5G5B5, R5G6B5, A8R8G8B8, X8R8G8B8, P8, DXT1, DXT3, DXT5 = 0x02, 0x03, 0x05, 0x06, 0x07, 0x0b, 0x0c, 0x0e, 0x0f
LINEAR_R5G6B5, LINEAR_A8R8G8B8, LINEAR_L8, LINEAR_G8B8, LINEAR_X1R5G5B5, LINEAR_X8R8G8B8 = 0x11, 0x12, 0x13, 0x17, 0x1c, 0x1e
D24S8, F24S8, D16, F16, LINEAR_D24S8, LINEAR_F24S8, LINEAR_D16, LINEAR_F16 = range(0x2a, 0x32)
SWIZZLED = (0, 1, A1R5G5B5, X1R5G5B5, 4, R5G6B5, A8R8G8B8, X8R8G8B8, P8, DXT1, DXT3, DXT5, 0x19, 0x1a, 0x27, 0x28, 0x29, D24S8, F24S8, D16, F16, 0x32,
            0x33, 0x38, 0x39, 0x3a, 0x3b, 0x3c)
LINEAR = (0x10, LINEAR_R5G6B5, LINEAR_A8R8G8B8, LINEAR_L8, 0x16, LINEAR_G8B8, 0x1b, LINEAR_X1R5G5B5, 0x1d, LINEAR_X8R8G8B8, 0x1f, 0x20, 0x24, 0x25,
          LINEAR_D24S8, LINEAR_F24S8, LINEAR_D16, LINEAR_F16, 0x35, 0x37, 0x3d, 0x3e, 0x3f, 0x40, 0x41)
TARGETS = (X1R5G5B5, R5G6B5, A8R8G8B8, X8R8G8B8, LINEAR_R5G6B5, LINEAR_A8R8G8B8, LINEAR_L8, LINEAR_G8B8, LINEAR_X1R5G5B5, LINEAR_X8R8G8B8)
TEXTURE, VOLUME, CUBE = 3, 4, 5                        # public numbers of the kinds of textures
POINTS, LINES, LINE_LOOP, LINE_STRIP, TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN, QUADS, QUAD_STRIP, POLYGON = range(1, 11)
CLEAR_ALL, CLEAR_COLORS, CLEAR_DEPTHS = 0xf3, 0xf0, 3     # flags of D3DDevice_Clear: everything, only the colors, or only depths and stencil
# render states that runs set by themselves, by their _rs_ numbers in include/d3d8_lib.h
SPECULAR, POINT_SIZE, POINT_SPRITE, POINT_SCALE, POINT_SIZE_MOST, INTERVAL, VERTEX_BLEND, TWO_SIDED, STENCIL = 103, 116, 118, 119, 123, 127, 137, 141, 144
DEPTH_FUNCTION, OFFSET_SLOPE, OFFSET_UNITS, OFFSET_AREAS, DEPTH_CLIP, FOG, DEPTH_TEST, STENCIL_FAIL, Z_BIAS, SHADOW_FUNCTION = (
    57, 77, 78, 81, 82, 92, 143, 145, 149, 156)
# and some of their values: how two numbers are compared, by the numbers of OpenGL; what DEPTH_TEST goes by; and that a stencil stays as it is
NEVER, EQUAL, AT_MOST, GREATER = 0x200, 0x202, 0x203, 0x204
POLYGON_MODES = 0x1b00, 0x1b01, 0x1b02                  # numbers of OpenGL: only the corners of a figure, only its edges, all of it
BY_Z, BY_W = 1, 2
KEEP = 0x1e00
# methods of the chip's object for drawing, by their public names, see chip_words.py
SET_POLY_OFFSET_FILL_ENABLE, SET_POLYGON_OFFSET_SCALE_FACTOR, SET_POLYGON_OFFSET_BIAS = 0x338, 0x384, 0x388
CLEAR_REPORT_VALUE, SET_BEGIN_END, INLINE_ARRAY = 0x17c8, 0x17fc, 0x1818
PROGRAM_CONSTANTS = 0x11                               # 192 constants, and none for the viewport: how the game has it
# numbers of vertices for a list in memory. None is from 100 to 1ff: behind another one that would look like the address of a function, in whose place Sameness
# would put something else (see plain_bytes in runs.py)
PLAIN_INDICES = [index for index in range(4096) if not 0x100 <= index < 0x200]


# ---- what a run does again and again

def make_parameters(width=640, height=480, form=A8R8G8B8, buffers=1, samples=0, effect=1, depth=D24S8, flags=1, refresh=0, interval=0x80000000):
    """What a device is made with, by default the game's own values."""
    return [width, height, form, buffers, samples, effect, 0, 0, int(depth != 0), depth or D24S8, flags, refresh, interval, 0, 0, 0, 0]


def make_device(g, pure=False, **different):
    """Makes the device. different: see make_parameters. Returns the parameters."""
    parameters = make_parameters(**different)
    result = g.call('Direct3D_CreateDevice', 0, 1, 0, 0x10 if pure else 0x40, g.place(parameters), g.place([0]))
    g.expect('there is no device', result == 0)
    return parameters


def make_texture(g, width=64, height=64, form=A8R8G8B8, levels=1, kind=TEXTURE, depth=1, usage=0):
    texture = g.call('D3DDevice_CreateTexture2', width, height, depth, levels, usage, form, kind)
    g.expect('there is no texture', texture != 0)
    return texture


def own_surface(g, width, height, form, memory=0):
    """A surface in rows, with 32 bits for a pixel, whose header the game makes itself, so that no texture belongs to it. The width has to be a multiple of 16.
    memory: the address of its pixels, or 0 for new memory. The header is an s_surface of include/d3d8_lib.h."""
    memory = memory or g.physical([0] * (width * height))
    one_surface = 0x50001                              # what it is, and one reference to it
    flat = 0x10029 | form << 8                         # one level, two dimensions, no border of its own
    pitch = 4 * width // 64                            # from row to row, in the chip's units
    return g.place([one_surface, memory & 0xfffffff, 0, flat, width - 1 | height - 1 << 12 | pitch - 1 << 24, 0])


def head(method, count, repeated=False):
    """The dword in front of a command in the push buffer: how many values follow, and for which method the first is. repeated: the others are for the same one,
    and not for those after it."""
    return repeated << 30 | count << 18 | method


def write_commands(g, *words):
    """The game writes these dwords into the push buffer itself."""
    push = g.call('D3DDevice_BeginPush', len(words))
    g.memory.write(push, struct.pack(f'<{len(words)}I', *words))
    g.call('D3DDevice_EndPush', push + 4 * len(words))


def count_visible_pixels(g):
    """From now on the chip counts the visible pixels, beginning at 0. The game has to tell it so itself."""
    write_commands(g, head(CLEAR_REPORT_VALUE, 2), 1, 1)


def program(count, r=None):
    """A vertex program of `count` instructions, as the tools for such programs write it: a head, then four dwords for each. The numbers are made up, but
    for the first dword, which is 0, and the bit that ends the program. The library only passes them on. None has the highest bit, so that none looks like the
    address of a function or of a stack (Sameness in console_memory.py)."""
    r = r or random.Random('a program')
    code = []
    for i in range(count):
        code += [0, r.getrandbits(29), r.getrandbits(32) & 0x7fffffff, r.getrandbits(32) & 0x7ffffffe | (i == count - 1)]
    return struct.pack(f'<HH{4 * count}I', 0x2078, count, *code)


def slots(*elements):
    """The 16 inputs of the chip for the vertices: (stream, offset, format) for the first ones, nothing for the others."""
    record = [value for element in elements for value in (*element, 0)]
    return record + [0, 0, 2, 0] * (16 - len(elements))


def floats(number):
    """The format of so many floats."""
    return number << 4 | 2


def identity(*scale):
    x, y, z = scale or (1.0, 1.0, 1.0)
    return [x, 0.0, 0.0, 0.0, 0.0, y, 0.0, 0.0, 0.0, 0.0, z, 0.0, 0.0, 0.0, 0.0, 1.0]


def projection(near=0.1, far=1000.0):
    """An ordinary projection: w becomes the distance from the viewer."""
    q = far / (far - near)
    return [1.3, 0.0, 0.0, 0.0, 0.0, 1.7, 0.0, 0.0, 0.0, 0.0, q, 1.0, 0.0, 0.0, -q * near, 0.0]


# ---- values by chance, for states, shaders, streams and matrices

def any_float(r):
    return r.choice((0.0, 1.0, 0.5, r.uniform(0, 4), r.uniform(-100, 100), r.uniform(0, 1)))


# render state, by its _rs_ number in include/d3d8_lib.h -> what it can be; a function gets the random numbers. Those of 0 to 56 are the pixel
# shader's and go to the chip as they are
STATES = {57: range(0x200, 0x208), 58: range(0x200, 0x208), 59: (0, 1), 60: (0, 1), 61: range(256),
          62: (0, 1, 0x300, 0x301, 0x302, 0x303, 0x304, 0x305, 0x306), 63: (0, 1, 0x300, 0x301, 0x302, 0x303), 64: (0, 1), 65: (0, 1), 66: (0x1d00, 0x1d01),
          67: (0, 0x1010101, 0x10101, 0x1000000), 68: (0x1e00, 0x1e01, 0x150a), 69: (0x1e00, 0x1e02, 0x8507), 70: range(0x200, 0x208), 71: range(256),
          72: range(256), 73: range(256), 74: (0x8006, 0x800a, 0x800b, 0x8007), 75: lambda r: r.getrandbits(32), 76: (0, 1, 2, 3, 4, 15), 77: any_float,
          78: any_float, 79: (0, 1), 80: (0, 1), 81: (0, 1), 82: (0, 1, 0x10), 83: (0, 1), 92: (0, 1), 93: (0, 1, 2, 3), 94: any_float, 95: any_float,
          96: lambda r: r.random(), 97: (0, 1), 98: (0, 0x1000000), 99: (0, 0x1000000), 100: (0,), 101: (0,), 102: (0, 1), 103: (0, 1), 104: (0, 1),
          105: (0, 1), **dict.fromkeys(range(106, 114), (0, 1, 2)),
          114: lambda r: r.getrandbits(32), 115: lambda r: r.getrandbits(32), 116: lambda r: r.uniform(0.5, 80), 117: lambda r: r.uniform(0, 1), 118: (0, 1),
          119: (0, 1), 120: lambda r: r.random(), 121: lambda r: r.random(), 122: lambda r: r.random(), 123: lambda r: r.uniform(8, 100), 126: (1, 2, 4, 5),
          127: (0, 1, 2, 4, 0x80000000), 136: lambda r: sum(r.choice((0, 1, 2, 3)) << 5 * i for i in range(4)), 137: (0, 1, 2, 3, 4, 5, 6),
          138: lambda r: r.getrandbits(32), 139: POLYGON_MODES, 140: POLYGON_MODES, 141: (0, 1), 142: (0, 1), 143: (0, 1, 2),
          144: (0, 1), 145: (0x1e00, 0x1e01, 0x150a), 146: (0x900, 0x901), 147: (0, 0x900, 0x901), 148: lambda r: r.getrandbits(32), 149: range(17),
          150: (0, *range(0x1500, 0x1510)), 151: (0, 1), 152: (0, 1), 153: lambda r: r.getrandbits(16), 154: (0, 1, 2), 155: (0, 1, 2),
          156: range(0x200, 0x208), 157: lambda r: r.uniform(0.5, 70), 158: (0, 0x10, 0x100), 159: (0, 1), 160: (0, 1), 161: (0, 1), 162: (0, 1), 163: (0, 1),
          164: (0, 1), 165: (0, 1)}
# the functions that the game can call by name for one of these
NAMES = {138: 'FogColor', 139: 'FillMode', 140: 'BackFillMode', 141: 'TwoSidedLighting', 142: 'NormalizeNormals', 143: 'ZEnable', 144: 'StencilEnable',
         145: 'StencilFail', 146: 'FrontFace', 147: 'CullMode', 148: 'TextureFactor', 149: 'ZBias', 150: 'LogicOp', 151: 'EdgeAntiAlias',
         152: 'MultiSampleAntiAlias', 153: 'MultiSampleMask', 154: 'MultiSampleMode', 155: 'MultiSampleRenderTargetMode', 156: 'ShadowFunc', 157: 'LineWidth',
         158: 'SampleAlpha', 159: 'Dxt1NoiseEnable', 160: 'YuvEnable', 161: 'OcclusionCullEnable', 162: 'StencilCullEnable', 163: 'RopZCmpAlwaysRead',
         164: 'RopZRead', 165: 'DoNotCullUncompressed', 137: 'VertexBlend'}


def any_value(r, choices):
    return choices(r) if callable(choices) else r.choice(list(choices))


def any_argument(r):
    """An argument of a texture stage: where it comes from, perhaps turned round, perhaps only its alpha."""
    return r.randrange(6) | r.choice((0, 0, 0x10)) | r.choice((0, 0, 0x20))


# the same for the states of a texture stage, by their _ts_ numbers
STAGE_STATES = {0: range(1, 6), 1: range(1, 6), 2: range(1, 6), 3: range(1, 6), 4: range(1, 6), 5: range(3), 6: lambda r: r.uniform(-20, 20), 7: range(8),
                8: range(6), 9: range(4), 10: lambda r: r.choice((0, 0x10000000, 0xf0000000)), 11: (0, 4), 12: range(1, 27), 13: any_argument,
                14: any_argument, 15: any_argument, 16: range(1, 25), 17: any_argument, 18: any_argument, 19: any_argument, 20: (1, 5), 22: any_float,
                23: any_float, 24: any_float, 25: any_float, 26: any_float, 27: any_float, 29: lambda r: r.getrandbits(32), 30: lambda r: r.getrandbits(32)}


def set_any_state(g, r):
    """A render state, by its number or by the function that it has."""
    state = r.choice(list(STATES) + list(range(57)))
    value = any_value(r, STATES[state]) if state in STATES else r.getrandbits(32)
    if state in NAMES and r.random() < 0.5:
        g.call('D3DDevice_SetRenderState_' + NAMES[state], value)
    else:
        g.call('D3DDevice_SetRenderStateNotInline', state, value)


def set_any_stage_state(g, r):
    """A state of a texture stage. The transform fits the source of the coordinates, for which the chip has only a few combinations."""
    stage, state = r.randrange(4), r.choice([*STAGE_STATES, 21, 28])
    if state in (21, 28):
        source = r.choice((stage, r.randrange(4), 0x10000 | stage, 0x20000 | stage, 0x30000 | stage, 0x40000 | stage))
        g.call('d3d_set_stage_state', stage, 21, 0 if r.random() < 0.4 else r.choice((2, 3, 0x103, 0x104)))
        g.call('d3d_set_stage_state', stage, 28, source)
    else:
        g.call('d3d_set_stage_state', stage, state, any_value(r, STAGE_STATES[state]))


def make_shader(g, r, flags, loads=0):
    """A record of a vertex shader, as the tools make it, and its handle: with a program, or with constants for the fixed rules."""
    commands = []
    if flags & 0x10:
        for _ in range(loads):
            count = r.randrange(1, 5)
            commands += [1 << 18 | 0x1ea4, r.randrange(180), 4 * count << 18 | 0xb80, *(any_float(r) for _ in range(4 * count))]
        code = [r.getrandbits(31) for _ in range(4 * r.randrange(1, 9))]
        commands += [len(code) << 18 | 0xb00, *code]
    elements = [(0, 0, floats(3)), (0, 12, floats(1)), (0, 16, floats(3)), (0, 28, 0x40), (0, 32, 0x40), (0, 0, 2), (0, 0, 2), (0, 36, 0x40), (0, 40, 0x40),
                (0, 44, floats(2)), (0, 52, floats(3))]
    record = g.place([1, flags, 0, len(commands), 0x0302, *slots(*elements), *commands, 0])
    return record | 1


def make_streams(g, r, count):
    """Buffers of vertices, as records that name them, their strides and distances."""
    streams = []
    for _ in range(count):
        buffer = g.place([1, g.physical([r.random() for _ in range(256)]) & 0xfffffff, 0])
        streams += [buffer, r.randrange(4, 64, 4), r.randrange(0, 64, 4)]
    return g.place(streams)


def any_matrix(r):
    """A matrix that has an inverse: it turns, stretches and moves."""
    a, b, c = (r.uniform(-3, 3) for _ in range(3))
    return [1.0 + a * a, a * b, a * c, 0.0, b * a, 1.0 + b * b, b * c, 0.0, c * a, c * b, 1.0 + c * c, 0.0,
            r.uniform(-50, 50), r.uniform(-50, 50), r.uniform(1, 90), 1.0]
