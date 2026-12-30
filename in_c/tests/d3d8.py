"""The assembly of the graphics library: calculations, and commands for the chip."""
import ctypes
import math
import struct
from ctypes import Structure, c_float, c_int, c_ubyte, c_uint32, c_void_p

from compare import KINDS, Different, floats, generator, memory_of, same, same_floats
from original import double_of

LIBRARY = 'd3d8'
CONSTANTS_SIZE = 192 * 16        # bytes of all vertex constants
TABLES = {'g_shader_constants': CONSTANTS_SIZE}
DEVICE, SHADER_CONSTANTS, MAKE_SPACE = 0x404fe0, 0x407738, 0x3fac20


class PushBuffer(Structure):
    _fields_ = [('put', c_void_p), ('limit', c_void_p)]


def single(x):
    return c_float(x).value


def calculations(o, c):
    r = generator('calculations')
    if not o.use_host_coprocessor(0x3fcf00, 0x3fcfe0):
        raise Different('the emulator does not calculate powers as exactly as the original; an x86 is needed')
    to_int = c.function('d3d_float_to_int', c_int, c_float)
    one = {0x3fcf10: 'd3d_exponential', 0x3fcf70: 'd3d_logarithm', 0x3fcf80: 'd3d_inverse_square_root'}
    functions = {a: c.function(n, c_float, c_float) for a, n in one.items()}
    transform = c.function('d3d_transform_vector', None, c_void_p, c_void_p, c_float, c_void_p)
    multiply = c.function('d3d_multiply_matrices', None, c_void_p, c_void_p, c_void_p)
    for case in range(4000):
        o.forget()
        x = single(r.choice((r.uniform(-100, 100), r.choice((-1, 1)) * math.ldexp(1 + r.random(), r.randint(-40, 40)), 0.0, 2147483520.0,
                             -2147483648.0, 2147483648.0, float(r.randint(-5, 5)))))
        if case % 20 == 0:
            x = r.choice((math.inf, -math.inf, math.nan, 1e30, -1e30, single(3.4028234e38), single(-3.4028234e38), 1e-42, -0.0, 100.0, -100.0))
        same(0x3fcf00, 'd3d_float_to_int', c_int(o.call(0x3fcf00, struct.pack('<f', x), pops=4)).value, to_int(x), repr(x))
        for address, name in one.items():
            y = x if address == 0x3fcf10 else r.choice((x, abs(x), abs(x), single(math.ldexp(1 + r.random(), r.randint(-126, 127)))))
            o.call(address, struct.pack('<f', y), pops=4)
            theirs, ours = single(double_of(o.top())), functions[address](y)
            if address == 0x3fcf80 and 1.2e-38 < y < math.inf and not -0.00006 < theirs * math.sqrt(y) - 1 < 1e-7:
                raise Different(f'd3d_inverse_square_root is less exact than its comment says for {y}: {theirs * math.sqrt(y)}')
            same_floats(address, name, struct.pack('<f', theirs), struct.pack('<f', ours), repr(y))

        kind = KINDS[case % 5]
        vector, matrix, other, w = floats(r, 3, kind), floats(r, 16, kind), floats(r, 16, kind), single(r.uniform(-2, 2))
        # the vector, 4 bytes of nothing, the matrix; the result comes behind them, over the vector, or anywhere in the matrix
        both, at = vector + b'\xee' * 4 + matrix + b'\xee' * 16, (80, 0, 16 + 4 * r.randrange(14))[case % 3]
        theirs, ours = o.place(both), memory_of(both)
        o.call(0x3fd020, theirs + at, theirs, struct.pack('<f', w), theirs + 16, pops=16)
        mine = ctypes.addressof(ours)
        transform(mine + at, mine, w, mine + 16)
        same_floats(0x3fd020, 'd3d_transform_vector', o.read(theirs, len(both)), bytes(ours), f'{kind}, result at byte {at}')
        a, b = o.place(matrix), o.place(other)
        which = case % 3
        result = (o.place(bytes(64)), a, b)[which]
        mine = memory_of(matrix), memory_of(other), memory_of(bytes(64))
        o.call(0x3fd080, result, a, b, pops=12)
        target = (mine[2], mine[0], mine[1])[which]
        multiply(target, mine[0], mine[1])
        same_floats(0x3fd080, 'd3d_multiply_matrices', o.read(result, 64), bytes(target), kind)


def commands(o, c):
    """What is written into the push buffer, with room and without. If there is none, new room is made at another place."""
    r = generator('commands')
    ours = c.variable('g_push_buffer', PushBuffer)
    next_room = c.variable('g_next_room', PushBuffer)
    made, full = c.variable('g_rooms_made', c_int), c.variable('g_full', PushBuffer)
    copy = c.variable('g_shader_constants', c_ubyte * CONSTANTS_SIZE)
    simple = c.function('set_render_state_simple', None, c_uint32, c_uint32)
    some = c.function('set_vertex_constants', None, c_uint32, c_void_p, c_uint32, c_int)
    many = c.function('set_many_vertex_constants', None, c_uint32, c_void_p, c_uint32)
    size = 4096
    state = {}

    def make_space(_):
        state['made'] += 1
        state['full'] = struct.unpack('<I', o.read(DEVICE, 4))[0]
        o.write(DEVICE, struct.pack('<II', state['second'], state['second'] + 2048))
        return state['second']
    o.replace(MAKE_SPACE, make_space)
    for case in range(1500):
        o.forget()
        blank = b'\xcd' * size
        first, state['second'] = o.place(blank), o.place(blank)
        state['made'] = made.value = 0
        mine = memory_of(blank), memory_of(blank)
        room = 4 * r.choice((r.randint(-1, 20), r.randint(-1, 70), 256))
        put, my_put = first + 16, ctypes.addressof(mine[0]) + 16
        o.write(DEVICE, struct.pack('<II', put, put + room))
        ours.put, ours.limit = my_put, my_put + room
        next_room.put, next_room.limit = ctypes.addressof(mine[1]), ctypes.addressof(mine[1]) + 2048
        kept = r.randbytes(CONSTANTS_SIZE)
        o.write(SHADER_CONSTANTS, kept)
        copy[:] = kept
        values, index = r.randbytes(4 * 160), r.randint(0, 188)
        source = o.place(values, 4 * (case % 4))
        which = case % 5
        if which == 0:
            header, value = r.getrandbits(32), r.getrandbits(32)
            address, name = 0x3f5cf0, 'set_render_state_simple'
            o.call(address, registers={'ecx': header, 'edx': value})
            simple(header, value)
        elif which < 4:
            address, constants, keep = ((0x3f71d0, 1, 1), (0x3f7230, 1, 0), (0x3f7280, 4, 1))[which - 1]
            name = 'set_vertex_constants'
            o.call(address, registers={'ecx': index, 'edx': source})
            some(index, values, constants, keep)
        else:
            count = r.choice((r.randint(0, 15), 16, 32, 48, r.randint(16, 160)))
            address, name = 0x3f7330, 'set_many_vertex_constants'
            o.call(address, count, registers={'ecx': index, 'edx': source}, pops=4)
            many(index, values, count)
        put = struct.unpack('<I', o.read(DEVICE, 4))[0]
        base, my_base = (state['second'], ctypes.addressof(mine[1])) if state['made'] else (first, ctypes.addressof(mine[0]))
        what = f'room for {room // 4} dwords'
        same(address, name, (state['made'], put - base), (made.value, ours.put - my_base), what)
        if state['made']:
            same(address, name, state['full'] - first, full.put - ctypes.addressof(mine[0]), what + ': `put` when it is full')
        same(address, name, o.read(first, size) + o.read(state['second'], size), bytes(mine[0]) + bytes(mine[1]), what)
        same(address, name, o.read(SHADER_CONSTANTS, CONSTANTS_SIZE), bytes(copy), what + ': the copy')


WITHOUT = {0x3feab0: 'reads the clock counter of the processor', 0x3f7400: 'stops in the debugger'}
GROUPS = [calculations, commands]
