"""The assembly inside of the voice codecs: three small calculations, the two filters of the speech codec, and the scores of pitches."""
import ctypes
import struct
from ctypes import c_float, c_int, c_short, c_ushort, c_void_p

from compare import KINDS, cancelling, floats, generator, memory_of, near, same, same_floats, unpack
from original import double_of

LIBRARY = 'xvoice'
TABLES = {'g_column_orders': 80, 'g_circle': 4 * 320, 'g_pitches_times_64': 178, 'g_pitch_distances': 356}
CPU_ASKED, CPU_FEATURES, HAS_SSE = 0x4847c0, 0x4847d8, 1 << 25


def as_float(ten):
    """A 10-byte number as the bytes of a float; one that is too large becomes infinite."""
    return bytes(c_float(double_of(ten)))


def small_functions(o, c):
    r = generator('small functions')
    dot = c.function('float_dot_product', c_float, c_void_p, c_void_p, c_short)
    value = c.function('chebyshev_value', c_float, c_float, c_void_p, c_int)
    multiply = c.function('spectrum_multiply', None, c_void_p, c_void_p)
    for case in range(1500):
        o.forget()
        count, kind = r.randint(0, 40) if case % 5 else r.randint(100, 400), (*KINDS, 'cancelling')[case % 6]
        a, b = cancelling(r, count) if kind == 'cancelling' else (floats(r, count, kind), floats(r, count, kind))
        o.call(0x3476eb, o.place(a), o.place(b), count)
        same_floats(0x3476eb, 'float_dot_product', as_float(o.top()), struct.pack('<f', dot(a, b, count)), f'{count}, {kind}')

        order = r.choice((4, 10, 16, 6))
        polynomial = floats(r, order // 2, 'small')
        x = r.uniform(-1, 1)
        x = struct.unpack('<f', struct.pack('<f', x))[0]
        o.call(0x34f788, struct.pack('<f', x), o.place(polynomial), order)
        same(0x34f788, 'chebyshev_value', as_float(o.top()), struct.pack('<f', value(x, polynomial, order)), f'{x}, order {order}')

        a, b = floats(r, 129, KINDS[case % 5]), floats(r, 129, KINDS[case % 5])
        spectrum, ours = o.place(a), memory_of(a)
        by_itself = case % 7 == 0
        o.call(0x34c802, spectrum, spectrum if by_itself else o.place(b))
        multiply(ours, ours if by_itself else b)
        same_floats(0x34c802, 'spectrum_multiply', o.read(spectrum, len(a)), bytes(ours), KINDS[case % 5])


def stable_filter(r, order):
    """The coefficients of a filter that does not grow without end: from reflection coefficients below 1."""
    a = []
    for i in range(order):
        k = r.uniform(-0.9, 0.9) * (0.9 if i < 2 else 0.5)
        a = [x + k * y for x, y in zip(a, reversed(a))] + [k]
    return struct.pack(f'<{order}f', *a)


def filters(o, c):
    r = generator('filters')
    synthesis = c.function('synthesis_filter', None, c_void_p, c_void_p, c_void_p, c_void_p, c_short, c_short, c_short, c_short)
    prediction = c.function('prediction_filter', c_int, c_void_p, c_void_p, c_void_p, c_void_p, c_ushort, c_ushort)
    o.write(CPU_ASKED, struct.pack('<I', 1))
    for case in range(1200):
        o.forget()
        has_sse = case % 3 != 0
        o.write(CPU_FEATURES, struct.pack('<I', HAS_SSE if has_sse else 0))
        order = r.choice((10, 16)) if has_sse or case % 2 else r.randint(0, 20)
        count = 4 * r.randint(1, 45) if has_sse else r.randint(1, 180)
        what = f'{count} samples, order {order}, {"with" if has_sse else "without"} SSE'
        filter_, history, source = stable_filter(r, order), floats(r, order, 'sound'), floats(r, count, 'sound')
        load, save = case // 2 % 2, case // 4 % 2
        room = floats(r, order, 'sound')
        in_place = case // 8 % 2
        to = o.place(room + source)
        their_history = o.place(history)
        o.call(0x342966, to + 4 * order, to + 4 * order if in_place else o.place(source), o.place(filter_), their_history, count, order, load, save)
        ours, mine = memory_of(room + source), memory_of(history)
        place = ctypes.addressof(ours) + 4 * order
        synthesis(place, place if in_place else source, filter_, mine, count, order, load, save)
        theirs, both = o.read(to, 4 * (order + count)) + o.read(their_history, 4 * order), bytes(ours) + bytes(mine)
        if has_sse or order not in (10, 16):
            same_floats(0x342966, 'synthesis_filter', theirs, both, what)
        else:       # The original takes one sample at a time here. C still groups four when possible.
            size = max(abs(x) for x in unpack(theirs))
            near(0x342966, 'synthesis_filter', unpack(theirs), unpack(both), size, 2e-5, what, 'of the largest sample without SSE, equal with it')

        in_place = case % 4 == 0
        their_history, theirs = o.place(history), o.place(source)
        to = theirs if in_place else o.place(bytes(4 * count))
        result = o.call(0x342d86, to, theirs, o.place(filter_), their_history, count, order)
        a, mine = memory_of(source), memory_of(history)
        b = a if in_place else memory_of(bytes(4 * count))
        same(0x342d86, 'prediction_filter', result, prediction(b, a, filter_, mine, count, order), what)
        if has_sse:
            same_floats(0x342d86, 'prediction_filter', o.read(to, 4 * count) + o.read(their_history, 4 * order), bytes(b) + bytes(mine), what)
        else:       # the coefficients in the other order
            size = sum(abs(x) for x in unpack(filter_)) * 32768 + 32768
            near(0x342d86, 'prediction_filter', unpack(o.read(to, 4 * count)), unpack(bytes(b)), size, 2 ** -20, what,
                 'of the largest possible sample without SSE, equal with it')


def pitches(o, c):
    r = generator('pitches')
    rate = c.function('pitch_rate', c_float, c_float, c_void_p, c_int, c_void_p, c_int, c_float)
    rate_all = c.function('pitch_rate_all', None, c_void_p, c_void_p, c_int, c_void_p, c_int, c_float)
    for case in range(500):
        o.forget()
        count = r.randint(0, 128)
        levels = struct.pack('<129f', *(abs(r.gauss(0, 1)) * r.choice((1, 1, 100, 0)) for _ in range(129)))
        places = sorted(r.sample(range(0, 128), r.randint(0, 30)))
        peaks = struct.pack(f'<{len(places) + 4}i', *places, *[0x7fff] * 4)
        scale = r.uniform(0.001, 2)
        their_peaks, their_levels, scale_bytes = o.place(peaks), o.place(levels), struct.pack('<f', scale)
        what = f'{len(places)} peaks, {count} places'
        scores, ours = o.place(bytes(89 * 4)), memory_of(bytes(89 * 4))
        o.call(0x3669a0, scores, their_peaks, len(places), their_levels, count, scale_bytes)
        rate_all(ours, peaks, len(places), levels, count, scale)
        same_floats(0x3669a0, 'pitch_rate_all', o.read(scores, 356), bytes(ours), what)
        for _ in range(8):
            # with 16 and its multiples a peak can lie exactly at the end of a window
            pitch = struct.unpack('<f', struct.pack('<f', r.choice((r.uniform(8, 160), 16.0, 32.0, 64.0, 128.0, 8.0))))[0]
            o.call(0x366890, struct.pack('<f', pitch), their_peaks, len(places), their_levels, count, scale_bytes)
            same(0x366890, 'pitch_rate', as_float(o.top()), struct.pack('<f', rate(pitch, peaks, len(places), levels, count, scale)),
                 f'{pitch}, {what}')


MACHINE = 'switches to another stack; in C a plain call'
WITHOUT = {0x336d39: MACHINE, 0x33721a: MACHINE, 0x337241: MACHINE, 0x348810: 'asks the processor what it can do (cpuid)'}
GROUPS = [small_functions, filters, pitches]
