"""The Fourier transforms of the voice library, their tables and their memory. Begin with `real`, which tests the functions that a program calls."""
import ctypes
import struct
from ctypes import Structure, c_float, c_int, c_uint, c_ubyte, c_void_p

from compare import KINDS, Different, floats, generator, memory_at, memory_of, near, note, same, same_floats, unpack
from original import image

FORWARD, INVERSE = 1, -1
TABLES = {'g_column_orders': 80}
MALLOC, FREE = 0x322e16, 0x324c91


class Vector(Structure):
    _fields_ = [('re', c_void_p), ('im', c_void_p), ('step', c_int)]


class Spec(Structure):
    _fields_ = [('kind', c_int), ('order', c_int), ('scale_forward', c_int), ('scale_inverse', c_int), ('factor', c_float), ('hint', c_int),
                ('work_bytes', c_uint), ('element_order', c_void_p), ('pass_factors', c_void_p), ('joining_factors', c_void_p),
                ('real_factors', c_void_p), ('spectrum_factors', c_void_p), ('column_factors', c_void_p * 3), ('matrix_factors', c_void_p * 3)]


def pairs(memory):
    at = ctypes.addressof(memory)
    return Vector(at, at + 4, 2)


def arrays(re, im):
    return Vector(ctypes.addressof(re), ctypes.addressof(im), 1)


def split(data):
    """Pairs to an array of real and one of imaginary parts."""
    return b''.join(data[i:i + 4] for i in range(0, len(data), 8)), b''.join(data[i + 4:i + 8] for i in range(0, len(data), 8))


def joined(re, im):
    return b''.join(re[i:i + 4] + im[i:i + 4] for i in range(0, len(re), 4))


def grouped(data):
    """Pairs to groups of four real and four imaginary parts, as the assembly has them."""
    re, im = split(data)
    return b''.join(re[i:i + 16] + im[i:i + 16] for i in range(0, len(re), 16))


def ungrouped(data):
    return b''.join(joined(data[i:i + 16], data[i + 16:i + 32]) for i in range(0, len(data), 32))


def grouped_turns(data):
    """The turns by k, 2k and 3k of the C version to the assembly's order: for four k the first of the three, then the second, the third."""
    out = []
    for i in range(0, len(data), 96):
        block = data[i:i + 96]
        for which in range(3):
            out.append(grouped(b''.join(block[k * 24 + which * 8:k * 24 + which * 8 + 8] for k in range(4))))
    return b''.join(out)


def with_allocation(o):
    """malloc and free for the originals. Returns what is allocated now: address -> size. If it has a number under 'refuse', the allocation that
    this counts down to gives null."""
    allocated = {}

    def malloc(argument):
        if 'refuse' in allocated:
            allocated['refuse'] -= 1
            if allocated['refuse'] == 0:
                del allocated['refuse']
                return 0
        address = o.place(b'\xcd' * argument(0), 4, 16)
        allocated[address] = argument(0)
        return address

    def free(argument):
        if allocated.pop(argument(0), None) is None:
            raise Different(f'free of {argument(0):x}, which is not allocated')
    o.replace(MALLOC, malloc)
    o.replace(FREE, free)
    return allocated


def short_transforms(o, c):
    r = generator('short')
    fft = {n: c.function(f'fft_{n}', None, Vector, Vector, c_float, *([c_int] if n > 2 else [])) for n in (1, 2, 4, 8)}
    # length, direction, scaled -> the original for pairs, for two arrays
    originals = {
        (1, 0, 0): (0x352b78, 0x353c08), (1, 0, 1): (0x352b98, 0x353c28), (2, 0, 0): (0x352bc8, 0x353c68), (2, 0, 1): (0x352c18, 0x353cc8),
        (4, 1, 0): (0x352c88, 0x353d38), (4, -1, 0): (0x352d48, 0x353e08), (4, 1, 1): (0x352e08, 0x353ed8), (4, -1, 1): (0x352ef8, 0x353fc8),
        (8, 1, 0): (0x352fe8, 0x3540b8), (8, -1, 0): (0x3532c8, 0x354368), (8, 1, 1): (0x3535a8, 0x354618), (8, -1, 1): (0x3538d8, 0x354908)}
    for (n, direction, is_scaled), (in_pairs, in_arrays) in originals.items():
        for case in range(120):
            o.forget()
            data = floats(r, 2 * n, KINDS[case % len(KINDS)])
            factor = r.choice((0.125, 1 / 3, 1.0, -7.25)) if is_scaled else 1.0
            more = ([struct.pack('<f', factor)] if is_scaled else [])
            in_place = case % 3 == 0
            source = o.place(data, 4 * (case % 4))
            dest = source if in_place else o.place(bytes(8 * n), 4 * (case // 4 % 4))
            o.call(in_pairs, source, dest, *more)
            a = memory_of(data)
            b = a if in_place else memory_of(bytes(8 * n))
            fft[n](pairs(a), pairs(b), factor, *([direction] if n > 2 else []))
            same_floats(in_pairs, f'fft_{n}', o.read(dest, 8 * n), bytes(b), f'case {case}')

            re, im = split(data)
            sources = o.place(re), o.place(im)
            dests = sources if in_place else (o.place(bytes(4 * n)), o.place(bytes(4 * n)))
            o.call(in_arrays, *sources, *dests, *more)
            a = memory_of(re), memory_of(im)
            b = a if in_place else (memory_of(bytes(4 * n)), memory_of(bytes(4 * n)))
            fft[n](arrays(*a), arrays(*b), factor, *([direction] if n > 2 else []))
            same_floats(in_arrays, f'fft_{n}', o.read(dests[0], 4 * n) + o.read(dests[1], 4 * n), bytes(b[0]) + bytes(b[1]), f'case {case}')

    reals = {'fft_real_1': (1, 0x355d98, 0x355d78), 'fft_real_2': (2, 0x354bf8, 0x354c28), 'fft_real_forward_4': (4, 0x354c68, 0x354d38),
             'fft_real_inverse_4': (4, 0x354cc8, 0x354da8), 'fft_real_forward_8': (8, 0x354e28, 0x355058),
             'fft_real_inverse_8': (8, 0x354f28, 0x355188)}
    for name, (n, plain, with_factor) in reals.items():
        f = c.function(name, None, c_void_p, c_void_p, c_float)
        for case in range(200):
            o.forget()
            data = floats(r, n, KINDS[case % len(KINDS)])
            is_scaled = case // 5 % 2
            factor = r.choice((0.125, 1 / 3, -7.25)) if is_scaled else 1.0
            source = o.place(data)
            dest = source if case % 3 == 0 else o.place(bytes(4 * n))
            a = memory_of(data)
            b = a if case % 3 == 0 else memory_of(bytes(4 * n))
            address = with_factor if is_scaled else plain
            o.call(address, source, dest, *([struct.pack('<f', factor)] if is_scaled else []))
            f(a, b, factor)
            same_floats(address, name, o.read(dest, 4 * n), bytes(b), f'case {case}')


def order(o, c):
    r = generator('order')
    make = c.function('fft_make_swap_table', c_void_p, c_int)
    swap = c.function('swap_order', None, c_void_p, c_int, c_uint, c_void_p)
    copy = c.function('copy_order', None, c_void_p, c_void_p, c_int, c_uint, c_void_p)
    release = c.function('signal_free', None, c_void_p)
    # Where the elements are moved as numbers, a signaling NaN would change; so these get numbers, the others any bits.
    swaps = {0x35eb50: 4, 0x35ec40: 8, 0x35edd0: 16, 0x35ef60: 8, 0x35f0d0: 8, 0x35f170: 16}
    copies = {0x35f240: 4, 0x35f320: 8, 0x35f480: 16, 0x35f6d0: 4, 0x35f790: 8, 0x35f990: 8, 0x35fa50: 16}
    as_doubles = (0x35f0d0, 0x35f170, 0x35f990, 0x35fa50)

    def elements(address, bytes_):
        if address in as_doubles:
            return struct.pack(f'<{bytes_ // 8}d', *(r.uniform(-1e9, 1e9) for _ in range(bytes_ // 8)))
        return floats(r, bytes_ // 4, 'wide') if address in (0x35ef60, 0x35f6d0, 0x35f790) else r.randbytes(bytes_)
    for order_ in range(0, 11):
        count = 1 << order_
        table = make(order_)
        entries = max(count // 4, 0) + 1
        values = c.bytes_at(table, 4 * entries) if order_ >= 2 else bytes(4)
        for at in (0, 4, 8, 12):
            for address, size in swaps.items():
                o.forget()
                data = elements(address, count * size)
                vector = o.place(data + b'\xee' * 16, at)
                o.call(address, vector, count, o.place(values + b'\x7f' * 8))
                ours = memory_of(data)
                swap(ours, count, size, table)
                same(address, 'swap_order', o.read(vector, len(data) + 16), bytes(ours) + b'\xee' * 16, f'{count} elements at {at}')
            for address, size in copies.items():
                o.forget()
                data = elements(address, count * size)
                source, dest = o.place(data, at), o.place(b'\xee' * (len(data) + 16), at if order_ % 2 else 0)
                o.call(address, source, dest, count, o.place(values + b'\x7f' * 8))
                ours = memory_of(b'\xee' * (len(data) + 16))
                copy(data, ours, count, size, table)
                same(address, 'copy_order', o.read(dest, len(data) + 16), bytes(ours), f'{count} elements at {at}')
        release(table)


def tables_by_order(c, order_):
    """The tables of the C version for complex transforms of 2^order numbers, as bytes: pass factors, order table."""
    make_sine = c.function('fft_make_sine_table', c_void_p, c_int)
    make_factors = c.function('fft_make_pass_factors', c_void_p, c_int, c_void_p, c_int)
    make_order = c.function('fft_make_order_table', c_void_p, c_int)
    release = c.function('signal_free', None, c_void_p)
    sine = make_sine(order_)
    factors = make_factors(order_, sine, order_)
    size = 0
    pass_ = 4 + (order_ & 1)
    while pass_ <= order_:
        size += 24 * (1 << pass_ >> 2)
        pass_ += 2
    turns = c.bytes_at(factors, size, 4)
    table = make_order(order_)
    entries = c.bytes_at(table, 4 * ((1 << order_ >> 2) + 1))
    for memory in (sine, factors, table):
        release(memory)
    return turns, entries


def radix4(o, c):
    r = generator('radix4')
    fft = c.function('fft_radix4', None, Vector, c_int, c_void_p, c_int)
    fft_to = c.function('fft_radix4_to', None, Vector, Vector, c_int, c_void_p, c_void_p, c_int)
    split_fft = c.function('fft_split_radix4', None, c_void_p, c_void_p, c_int, c_void_p, c_int)
    split_fft_to = c.function('fft_split_radix4_to', None, c_void_p, c_void_p, c_void_p, c_void_p, c_int, c_void_p, c_void_p, c_int)
    for order_ in range(3, 11):
        count = 1 << order_
        turns, entries = tables_by_order(c, order_)
        for direction, in_place, to, split_in_place, split_to in ((FORWARD, 0x360710, 0x35fba0, 0x363450, 0x3629e0),
                                                                  (INVERSE, 0x361e30, 0x3612c0, 0x364ae0, 0x364070)):
            for case in range(12 if order_ < 8 else 4):
                kind = KINDS[case % len(KINDS)]
                data = floats(r, 2 * count, kind)
                what = f'{count} numbers, {kind}'
                o.forget()
                factors = o.place(grouped_turns(turns))
                table = o.place(entries)
                buffer = o.place(bytes(8 * count + 16))

                at = (0, 4, 8, 12)[case % 4]
                interleaved = case // 2 % 2
                vector = o.place(data, at)
                o.call(in_place, vector, count, factors, buffer, interleaved)
                ours = memory_of(data)
                fft(pairs(ours), count, turns, direction)
                result = o.read(vector, 8 * count)
                same_floats(in_place, 'fft_radix4', result if interleaved else ungrouped(result), bytes(ours), what)

                source = o.place(data, at)
                dest = source if case % 3 == 0 else o.place(bytes(8 * count), 4 * (case // 3 % 4))
                o.call(to, source, dest, count, factors, table, buffer)
                a = memory_of(data)
                b = a if case % 3 == 0 else memory_of(bytes(8 * count))
                fft_to(pairs(a), pairs(b), count, turns, entries, direction)
                same_floats(to, 'fft_radix4_to', o.read(dest, 8 * count), bytes(b), what)

                re, im = split(data)
                places = o.place(re, at), o.place(im, 4 * (case // 2 % 4))
                o.call(split_in_place, *places, count, factors, buffer)
                a = memory_of(re), memory_of(im)
                split_fft(*a, count, turns, direction)
                same_floats(split_in_place, 'fft_split_radix4', o.read(places[0], 4 * count) + o.read(places[1], 4 * count),
                            bytes(a[0]) + bytes(a[1]), what)

                places = o.place(re, at), o.place(im, 4 * (case // 2 % 4))
                dests = places if case % 3 == 0 else (o.place(bytes(4 * count), at), o.place(bytes(4 * count)))
                o.call(split_to, *places, *dests, count, factors, table, buffer)
                a = memory_of(re), memory_of(im)
                b = a if case % 3 == 0 else (memory_of(bytes(4 * count)), memory_of(bytes(4 * count)))
                split_fft_to(*a, *b, count, turns, entries, direction)
                same_floats(split_to, 'fft_split_radix4_to', o.read(dests[0], 4 * count) + o.read(dests[1], 4 * count), bytes(b[0]) + bytes(b[1]),
                            what)


def columns(o, c):
    r = generator('columns')
    to_rows = c.function('fft_columns_to_rows', None, Vector, c_void_p, c_void_p, c_int, c_int, c_int)
    to_columns = c.function('fft_rows_to_columns', None, Vector, c_void_p, c_int, c_int)
    join = c.function('fft_join_halves', None, Vector, c_int, c_void_p, c_int)
    for case in range(60):
        o.forget()
        count, stride, kind = 4 * r.randint(1, 9), 4 * r.randint(1, 6), KINDS[case % len(KINDS)]
        direction, at = r.choice((FORWARD, INVERSE)), 4 * (case % 4)
        matrix = floats(r, 2 * count * stride, kind)
        turns = floats(r, 8 * count, 'small')
        what = f'{count} rows of {stride}, {kind}'

        source, dest = o.place(grouped(matrix), at), o.place(bytes(32 * count))
        o.call(0x36a180, source, dest, o.place(grouped(turns)), 1 if direction == FORWARD else 0, stride, count)
        a, b = memory_of(matrix), memory_of(bytes(32 * count))
        to_rows(pairs(a), b, turns, direction, stride, count)
        same_floats(0x36a180, 'fft_columns_to_rows', o.read(dest, 32 * count), bytes(b), what)
        re, im = split(matrix)
        dest = o.place(bytes(32 * count))
        o.call(0x36a700, o.place(re, at), o.place(im, 4 * (case // 4 % 4)), dest, o.place(grouped(turns)), 1 if direction == FORWARD else 0,
               stride, count)
        same_floats(0x36a700, 'fft_columns_to_rows', o.read(dest, 32 * count), bytes(b), what + ', two arrays')

        rows = floats(r, 8 * count, kind)
        interleaved = case % 2
        dest = o.place(matrix if interleaved else grouped(matrix), at)
        o.call(0x36acf0, dest, o.place(grouped(rows)), stride, count, interleaved)
        a = memory_of(matrix)
        to_columns(pairs(a), rows, stride, count)
        result = o.read(dest, len(matrix))
        same_floats(0x36acf0, 'fft_rows_to_columns', result if interleaved else ungrouped(result), bytes(a), what)
        places = o.place(re, at), o.place(im)
        o.call(0x36aea0, *places, o.place(grouped(rows)), stride, count)
        a = memory_of(re), memory_of(im)
        to_columns(arrays(*a), rows, stride, count)
        same_floats(0x36aea0, 'fft_rows_to_columns', o.read(places[0], len(re)) + o.read(places[1], len(im)), bytes(a[0]) + bytes(a[1]), what)

        count = 16 * r.randint(1, 8)
        data, turns = floats(r, 2 * count, kind), floats(r, count // 2, 'small')
        what = f'{count} numbers, {kind}'
        whole, apart = (0x36af90, 0x36b810) if direction == FORWARD else (0x36b3d0, 0x36ba60)
        vector = o.place(grouped(data), at)
        o.call(whole, vector, count, o.place(grouped(turns)), interleaved)
        a = memory_of(data)
        join(pairs(a), count, turns, direction)
        result = o.read(vector, 8 * count)
        same_floats(whole, 'fft_join_halves', result if interleaved else ungrouped(result), bytes(a), what)
        re, im = split(data)
        places = o.place(re, at), o.place(im, 4 * (case // 4 % 4))
        o.call(apart, *places, count, o.place(grouped(turns)))
        same_floats(apart, 'fft_join_halves', joined(o.read(places[0], 4 * count), o.read(places[1], 4 * count)), bytes(a), what)


def multiply(o, c):
    r = generator('multiply')
    scale = c.function('scale_floats', None, c_float, c_void_p, c_int)
    product = c.function('multiply_complex', None, c_void_p, c_void_p, c_void_p, c_int)
    counts = list(range(0, 40)) + [4096, 4103, 4104, 4120, 5001]
    for case, count in enumerate(counts * 4):
        o.forget()
        kind = KINDS[case % len(KINDS)]
        data = floats(r, count, kind)
        vector = o.place(data + b'\xee' * 16, 4 * (case % 4))
        factor = r.uniform(-3, 3)
        o.call(0x365700, struct.pack('<f', factor), vector, count)
        a = memory_of(data)
        scale(factor, a, count)
        same_floats(0x365700, 'scale_floats', o.read(vector, len(data) + 16), bytes(a) + b'\xee' * 16, f'{count} numbers, {kind}')
    for case, count in enumerate(list(range(0, 20)) * 8 + [515, 516, 517, 519, 600] * 8):
        o.forget()
        kind = KINDS[case % len(KINDS)]
        x, y = floats(r, 2 * count, kind), floats(r, 2 * count, kind)
        a, b = o.place(x, 4 * (case % 4)), o.place(y, 4 * (case // 4 % 4))
        which = case // 7 % 3
        dest = (o.place(bytes(8 * count), 8 * (case % 2)), a, b)[which]
        o.call(0x365790, a, b, dest, count)
        ours = memory_of(x), memory_of(y), memory_of(bytes(8 * count))
        product(ours[0], ours[1], (ours[2], ours[0], ours[1])[which], count)
        same_floats(0x365790, 'multiply_complex', o.read(dest, 8 * count), bytes((ours[2], ours[0], ours[1])[which]), f'{count} numbers, {kind}')


def recombine(o, c):
    r = generator('recombine')
    in_place = c.function('fft_recombine_real', None, c_void_p, c_int, c_int, c_void_p)
    to = c.function('fft_recombine_real_to', None, c_void_p, c_void_p, c_int, c_int, c_void_p)
    for case in range(200):
        o.forget()
        count, kind, direction = 1 << r.randint(0, 7), KINDS[case % len(KINDS)], (FORWARD, INVERSE)[case // 5 % 2]
        if count == 4:
            kind = 'sound'
        data, factors = floats(r, 2 * count, kind), floats(r, max(count, 4), 'small')
        table = o.place(grouped(factors) if count > 4 else factors)
        what = f'{count} numbers, {kind}, direction {direction}'

        vector = o.place(data, 8 * (case % 2))
        o.call(0x3659b0, vector, count, direction, table)
        a = memory_of(data)
        in_place(a, count, direction, factors)
        compare_recombined(0x3659b0, 'fft_recombine_real', count, o.read(vector, 8 * count), bytes(a), what)

        source = o.place(data, 8 * (case % 2))
        same_place = case % 3 == 0
        dest = source if same_place else o.place(bytes(8 * count))
        o.call(0x365c20, source, dest, count, direction, table)
        a = memory_of(data)
        b = a if same_place else memory_of(bytes(8 * count))
        to(a, b, count, direction, factors)
        compare_recombined(0x365c20, 'fft_recombine_real_to', count, o.read(dest, 8 * count), bytes(b), what)


def compare_recombined(address, name, count, theirs, ours, what):
    # For 4 elements the original calculates with 53 bits, the C version with 24 as always.
    if count == 4:
        near(address, name, unpack(theirs), unpack(ours), max(map(abs, unpack(theirs))), 2 ** -21, what, 'of the largest number, for 4 elements')
    else:
        same_floats(address, name, theirs, ours, what)


def tables(o, c):
    allocated = with_allocation(o)
    release = c.function('signal_free', None, c_void_p)
    allocate = c.function('signal_allocate', c_void_p, c_int, c_int)
    for size, address in ((1, 0x35e6b4), (4, 0x35e6f4)):
        for count in (-5, 0, 1, 2, 31, 32, 33, 1000):
            o.forget()
            theirs, ours = o.call(address, count, pops=4), allocate(count, size)
            if (theirs == 0) != (not ours) or theirs % 32 or (ours or 0) % 32:
                raise Different(f'allocation of {count} elements of {size}')
            o.call(0x35e734, theirs, pops=4)
            release(ours)
            if allocated:
                raise Different('something stays allocated')
            note(address, 'signal_allocate')
            note(0x35e734, 'signal_free')

    make_swap, make_order = (c.function(f'fft_make_{n}_table', c_void_p, c_int) for n in ('swap', 'order'))
    make_sine = c.function('fft_make_sine_table', c_void_p, c_int)
    make_factors = c.function('fft_make_pass_factors', c_void_p, c_int, c_void_p, c_int)
    make_real = c.function('fft_make_real_factors', c_void_p, c_int, c_void_p)
    make_spectrum = c.function('fft_make_spectrum_factors', c_void_p, c_int, c_void_p)
    for order_ in range(0, 16):
        o.forget()
        entries = (1 << order_ >> 2) + 1
        for address, make, name in ((0x35cdc4, make_swap, 'fft_make_swap_table'), (0x35cec4, make_order, 'fft_make_order_table')):
            theirs, ours = o.call(address, order_), make(order_)
            if order_ >= 2:
                same(address, name, o.read(theirs, 4 * entries), c.bytes_at(ours, 4 * entries), f'order {order_}')
            release(ours)
        theirs, ours = o.call(0x35cf74, order_), make_sine(order_)
        same_floats(0x35cf74, 'fft_make_sine_table', o.read(theirs, 4 * entries), c.bytes_at(ours, 4 * entries, 4), f'order {order_}')
        for smaller in range(max(0, order_ - 3), min(order_, 11)):
            a, b = o.call(0x35e1d4, smaller, theirs, order_), make_factors(smaller, ours, order_)
            size, pass_ = 0, 4 + (smaller & 1)
            while pass_ <= smaller:
                size += 24 * (1 << pass_ >> 2)
                pass_ += 2
            same_floats(0x35e1d4, 'fft_make_pass_factors', o.read(a, size), grouped_turns(c.bytes_at(b, size, 4)), f'order {smaller} of {order_}')
            release(b)
        for address, make, name in ((0x35e764, make_real, 'fft_make_real_factors'), (0x35e994, make_spectrum, 'fft_make_spectrum_factors')):
            a, b = o.call(address, order_, theirs), make(order_, ours)
            size = 8 * (1 << order_ >> 2)
            mine = c.bytes_at(b, size, 4)
            same_floats(address, name, o.read(a, size), grouped(mine) if order_ > 3 else mine, f'order {order_}')
            release(b)
        release(ours)
    o.forget()


SPEC_WORDS = 19


def real(o, c):
    r = generator('real')
    allocated = with_allocation(o)
    init = c.function('ippsFFTInitAlloc_R_32f', c_int, c_void_p, c_int, c_int, c_int)
    free = c.function('ippsFFTFree_R_32f', c_int, c_void_p)
    size_of = c.function('ippsFFTGetBufSize_R_32f', c_int, c_void_p, c_void_p)
    forward = c.function('ippsFFTFwd_RToCCS_32f', c_int, c_void_p, c_void_p, c_void_p, c_void_p)
    inverse = c.function('ippsFFTInv_CCSToR_32f', c_int, c_void_p, c_void_p, c_void_p, c_void_p)
    signed = ctypes.c_int
    INIT, FREE_SPEC, SIZE, FORWARD_, INVERSE_ = 0x3554b8, 0x355d38, 0x355cf8, 0x355708, 0x3559f8

    # wrong arguments
    blocks = c.variable('g_memory_blocks', c_int)
    blocks.value = 0        # an earlier group in the same process may have kept some
    result = o.place(bytes(4))
    ours = c_void_p()
    for arguments in ((0, 3, 8, 0), (1, -1, 8, 0), (1, 31, 8, 0), (1, 3, 3, 0), (1, 6, 0, 0), (1, 3, 16, 0)):
        a = signed(o.call(INIT, result if arguments[0] else 0, *arguments[1:], pops=16)).value
        b = init(ctypes.byref(ours) if arguments[0] else None, *arguments[1:])
        same(INIT, 'ippsFFTInitAlloc_R_32f', a, b, str(arguments))
    if allocated or blocks.value:
        raise Different('a failed ippsFFTInitAlloc_R_32f keeps memory')
    wrong = Spec(kind=5)
    theirs = o.place(bytes(wrong)[:76])
    some = o.place(bytes(64))
    mine = memory_of(bytes(64))
    for a, b in ((0, None), (theirs, ctypes.byref(wrong))):
        same(FREE_SPEC, 'ippsFFTFree_R_32f', signed(o.call(FREE_SPEC, a, pops=4)).value, free(b))
        same(SIZE, 'ippsFFTGetBufSize_R_32f', signed(o.call(SIZE, a, some, pops=8)).value, size_of(b, mine))
        same(FORWARD_, 'ippsFFTFwd_RToCCS_32f', signed(o.call(FORWARD_, some, some, a, 0, pops=16)).value, forward(mine, mine, b, None))
        same(INVERSE_, 'ippsFFTInv_CCSToR_32f', signed(o.call(INVERSE_, some, some, a, 0, pops=16)).value, inverse(mine, mine, b, None))

    spec = o.place(struct.pack('<19i', 6, 3, *[0] * 17))        # a good one, for which nothing is allocated
    my_spec = Spec(kind=6, order=3)
    for a, b in ((0, some), (some, 0)):
        same(SIZE, 'ippsFFTGetBufSize_R_32f', signed(o.call(SIZE, spec if a else 0, b, pops=8)).value,
             size_of(ctypes.byref(my_spec) if a else None, mine if b else None))
        same(FORWARD_, 'ippsFFTFwd_RToCCS_32f', signed(o.call(FORWARD_, a, b, spec, 0, pops=16)).value,
             forward(mine if a else None, mine if b else None, ctypes.byref(my_spec), None))
        same(INVERSE_, 'ippsFFTInv_CCSToR_32f', signed(o.call(INVERSE_, a, b, spec, 0, pops=16)).value,
             inverse(mine if a else None, mine if b else None, ctypes.byref(my_spec), None))

    # The last four have another table of column orders, on both sides: with the true one the rows of a matrix are halved, or a matrix
    # themselves, only from 2^21 numbers on.
    ways = [(order_, {}) for order_ in range(0, 17)] + [(15, {14: 3}), (15, {14: 4}), (16, {15: 4}), (17, {16: 3, 13: 5})]
    for order_, changed in ways:
        for flag in (1, 2, 4, 8) if order_ < 13 else (r.choice((1, 2, 4)), 8):
            column_orders = list(COLUMN_ORDERS)
            for which, value in changed.items():
                column_orders[which - 11] = value
            set_column_orders(o, c, column_orders)
            o.forget()
            allocated.clear()
            n = 1 << order_
            result = o.place(bytes(4))
            same(INIT, 'ippsFFTInitAlloc_R_32f', o.call(INIT, result, order_, flag, 77, pops=16), init(ctypes.byref(ours), order_, flag, 77))
            theirs = struct.unpack('<I', o.read(result, 4))[0]
            words = struct.unpack(f'<{SPEC_WORDS}I', o.read(theirs, 4 * SPEC_WORDS))
            spec = c.structure_at(Spec, ours.value)
            mine = (spec.kind, spec.order, spec.scale_forward, spec.scale_inverse, struct.unpack('<I', struct.pack('<f', spec.factor))[0], spec.hint,
                    spec.work_bytes)
            same(INIT, 'ippsFFTInitAlloc_R_32f', words[:7], mine, f'order {order_}, flag {flag}')
            if order_ > 3:
                compare_tables(o, c, words, spec, order_, column_orders)
            if order_ > 11:
                long_transforms(o, c, r, theirs, words, ours, order_ - 1, column_orders)
            size = o.place(bytes(4))
            my_size = c_int()
            same(SIZE, 'ippsFFTGetBufSize_R_32f', (o.call(SIZE, theirs, size, pops=8), struct.unpack('<i', o.read(size, 4))[0]),
                 (size_of(ours, ctypes.byref(my_size)), my_size.value))
            before, my_before = dict(allocated), blocks.value
            for case in range(6 if order_ < 12 else 2):
                kind = KINDS[case % len(KINDS)] if order_ < 12 else 'sound'
                what = f'{n} numbers, {kind}, flag {flag}'
                data = floats(r, n + 2, kind)
                for address, transform, name in ((FORWARD_, forward, 'ippsFFTFwd_RToCCS_32f'), (INVERSE_, inverse, 'ippsFFTInv_CCSToR_32f')):
                    mark = o.next
                    source = o.place(data, 4 * (case % 4))
                    in_place = case % 2 == 0
                    dest = source if in_place else o.place(bytes(4 * n + 8), 4 * (case // 2 % 4))
                    own = case % 3 == 0
                    work = 0 if own else o.place(bytes(words[6]), case)
                    a = memory_of(data)
                    b = a if in_place else memory_of(bytes(4 * n + 8))
                    space = None if own else memory_of(bytes(max(words[6], 1)))
                    same(address, name, o.call(address, source, dest, theirs, work, pops=16), transform(a, b, ours, space), what)
                    length = 4 * n if address == INVERSE_ else 4 * n + 8
                    same_floats(address, name, o.read(dest, length), bytes(b)[:length], what)
                    o.next = mark
                    if allocated != before or blocks.value != my_before:
                        raise Different(f'{name} keeps memory')
            same(FREE_SPEC, 'ippsFFTFree_R_32f', o.call(FREE_SPEC, theirs, pops=4), free(ours))
            if allocated or blocks.value:
                raise Different('ippsFFTFree_R_32f leaves memory')
            same(0x3553e8, 'fft_delete_spec', c.variable('g_memory_spoiled', c_int).value, 0, 'blocks with something written right behind them')
            for address, name in ((0x3553e8, 'fft_delete_spec'), (0x3552d8, 'fft_make_complex_tables')):
                note(address, name)

    set_column_orders(o, c, COLUMN_ORDERS)

    # fft_make_complex_tables with no table of sines: it makes one of the transform's own order
    make = c.function('fft_make_complex_tables', c_int, c_void_p, c_int, c_void_p, c_int)
    for order_ in (4, 9, 10, 11, 13):
        o.forget()
        allocated.clear()
        theirs = o.place(bytes(76))
        spec = Spec()
        same(0x3552d8, 'fft_make_complex_tables', o.call(0x3552d8, theirs, order_, 0, 0), make(ctypes.byref(spec), order_, None, 0))
        words = struct.unpack(f'<{SPEC_WORDS}I', o.read(theirs, 76))
        same(0x3552d8, 'fft_make_complex_tables', words[6], spec.work_bytes)
        compare_tables(o, c, words, spec, order_ + 1, COLUMN_ORDERS, False)
    dot(o, c, r)


COLUMN_ORDERS = struct.unpack('<20i', image.rd(0x4652e8, 80))


def set_column_orders(o, c, values):
    data = struct.pack('<20i', *values)
    o.write(0x4652e8, data)
    c.variable('g_column_orders', c_ubyte * 80)[:] = data


def pass_bytes(order_):
    size, pass_ = 0, 4 + (order_ & 1)
    while pass_ <= order_:
        size += 24 * (1 << pass_ >> 2)
        pass_ += 2
    return size


def compare_tables(o, c, words, spec, order_, column_orders, with_real=True):
    """All tables of a description. order_: of the real numbers, so the complex transform has one less."""
    half = order_ - 1

    def table(address, name, theirs, ours, size, arrange, number=4):
        if bool(theirs) != bool(ours):
            raise Different(f'{name}: only one of the two has this table')
        if theirs:
            same_floats(address, name, o.read(theirs, size), arrange(c.bytes_at(ours, size, number)), f'order {order_}')
    plain = lambda x: x
    make_order = (0x35cec4, 'fft_make_order_table') if half <= 9 else (0x35cdc4, 'fft_make_swap_table')
    table(*make_order, words[7], spec.element_order, 4 * ((1 << half >> 2) + 1), plain, 0)
    levels, current = [], half
    while current >= 11 and column_orders[current - 11]:
        levels.append((current, column_orders[current - 11]))
        current -= column_orders[current - 11]
    halved = current if current >= 11 else 0
    table(0x35e1d4, 'fft_make_pass_factors', words[8], spec.pass_factors, pass_bytes(10 if halved else current), grouped_turns)
    joining = sum(8 * (1 << k >> 2) for k in range(11, halved + 1))
    table(0x35d034, 'fft_make_joining_factors', words[9], spec.joining_factors, joining, grouped)
    if with_real:
        table(0x35e764, 'fft_make_real_factors', words[11], spec.real_factors, 8 * (1 << order_ >> 2), grouped)
        table(0x35e994, 'fft_make_spectrum_factors', words[12], spec.spectrum_factors, 8 * (1 << order_ >> 2), grouped)
    for level in range(3):
        whole, columns_ = levels[level] if level < len(levels) else (0, 0)
        table(0x35d584, 'fft_make_matrix_factors', words[13 + level], spec.column_factors[level], pass_bytes(columns_), grouped_turns)
        table(0x35d584, 'fft_make_matrix_factors', words[16 + level], spec.matrix_factors[level], 8 << whole, grouped)
    if half >= 11:
        note(0x35da74, 'fft_make_long_tables')


def long_transforms(o, c, r, theirs, words, ours, half, column_orders):
    """The functions of a long transform, called directly on numbers in the order of the tables: fft_long on all 2^half complex numbers, fft_matrix
    level by level on the rows of the matrix before, and fft_halves on what no matrix is made of."""
    long_ = c.function('fft_long', None, c_void_p, c_void_p, c_int, c_void_p, c_int)
    matrix = c.function('fft_matrix', None, c_void_p, c_void_p, c_int, c_int, c_void_p, c_int)
    halves = c.function('fft_halves', None, c_void_p, c_void_p, c_int, c_void_p, c_int)
    spec = c.structure_at(Spec, ours.value)
    size = 8 << half
    data = floats(r, size // 4, 'sound')
    what = f'2^{half} numbers'
    mark = o.next
    buffer, space = o.place(bytes(words[6])), memory_of(bytes(words[6]))
    for direction, of_long, of_matrix, of_halves, by_halves in ((FORWARD, 0x35de04, 0x35db14, 0x35d264, 0x35d4e4),
                                                                (INVERSE, 0x35e164, 0x35de74, 0x35d3a4, 0x35d534)):
        vector, mine = o.place(data), memory_of(data)
        o.call(of_long, theirs, vector, half, buffer)
        long_(ours, mine, half, space, direction)
        same_floats(of_long, 'fft_long', o.read(vector, size), bytes(mine), what)
        level, order_ = 0, half
        while order_ >= 11 and column_orders[order_ - 11]:
            vector, mine = o.place(data[:8 << order_]), memory_of(data[:8 << order_])
            o.call(of_matrix, theirs, vector, order_, level, buffer)
            matrix(ours, mine, order_, level, space, direction)
            result = o.read(vector, 8 << order_)
            same_floats(of_matrix, 'fft_matrix', ungrouped(result) if level else result, bytes(mine), f'{what}, level {level}')
            order_ -= column_orders[order_ - 11]
            level += 1
        if order_ >= 11:
            for interleaved in (0, 1):
                vector, mine = o.place(data[:8 << order_]), memory_of(data[:8 << order_])
                o.call(of_halves, theirs, vector, 1 << order_, words[9], buffer, interleaved)
                halves(ours, mine, 1 << order_, spec.joining_factors, direction)
                result = o.read(vector, 8 << order_)
                same_floats(of_halves, 'fft_halves', result if interleaved else ungrouped(result), bytes(mine), what)
            vector = o.place(data[:8 << order_])
            o.call(by_halves, theirs, vector, 1 << order_, buffer)
            same_floats(by_halves, 'fft_halves', o.read(vector, 8 << order_), bytes(mine), what)
        o.next = mark + words[6] + 64


def without_memory(o, c):
    """Refuses the first allocation of a function, then the second and so on: a version that asks for it has to return the error for no memory, and to
    keep nothing. At the end also the work space of a transform."""
    allocated = with_allocation(o)
    blocks, refuse = c.variable('g_memory_blocks', c_int), c.variable('g_memory_refuse', c_int)
    blocks.value = refuse.value = 0        # an earlier group in the same process may have kept some
    init = c.function('ippsFFTInitAlloc_R_32f', c_int, c_void_p, c_int, c_int, c_int)
    free = c.function('ippsFFTFree_R_32f', c_int, c_void_p)
    delete = c.function('fft_delete_spec', None, c_void_p)
    transforms = {0x355708: 'ippsFFTFwd_RToCCS_32f', 0x3559f8: 'ippsFFTInv_CCSToR_32f'}
    signed, no_memory = ctypes.c_int, -9
    for order_, changed in ((2, {}), (5, {}), (11, {}), (12, {}), (15, {14: 3}), (15, {14: 4}), (16, {15: 4}), (17, {16: 3, 13: 5}), (30, None)):
        column_orders = list(COLUMN_ORDERS)
        for which, value in (changed or {}).items():
            column_orders[which - 11] = value
        set_column_orders(o, c, column_orders)
        result, ours = o.place(b'\x77' * 4), c_void_p(0x77777777)
        for refused in range(1, 2 if order_ == 30 else 40):        # 2^30 numbers are allowed, but have no room here
            what = f'order {order_}, allocation {refused} fails'
            allocated.clear()
            allocated['refuse'] = refused
            theirs = signed(o.call(0x3554b8, result, order_, 8, 0, pops=16)).value
            kept = dict(allocated)
            allocated.pop('refuse', None)
            refuse.value = refused
            mine = init(ctypes.byref(ours), order_, 8, 0)
            still, refuse.value = refuse.value, 0
            if {theirs, mine} - {0, no_memory} or refused == 1 and theirs == 0:
                raise Different(f'{what}: the results are {theirs} in the original and {mine} in C')
            # a success without the allocation that failed would mean that nobody looked at its result
            if theirs == 0 and 'refuse' not in kept or mine == 0 and still == 0:
                raise Different(f'{what}, and nobody notices')
            if theirs and (allocated or o.read(result, 4) != b'\x77' * 4) or mine and (blocks.value or ours.value != 0x77777777):
                raise Different(f'{what}: something is left')
            note(0x3554b8, 'ippsFFTInitAlloc_R_32f')
            their_spec = struct.unpack('<I', o.read(result, 4))[0]
            if not mine and not theirs:
                break
            if not theirs:
                o.call(0x355d38, their_spec, pops=4)
                o.write(result, b'\x77' * 4)
            if not mine:
                free(ours)
                ours.value = 0x77777777
        if order_ in (5, 12):
            data = bytes(range(256)) * ((4 << order_) // 256 + 1)
            for address, name in transforms.items():
                transform = c.function(name, c_int, c_void_p, c_void_p, c_void_p, c_void_p)
                source, dest, a, b = o.place(data), o.place(data), memory_of(data), memory_of(data)
                allocated['refuse'], refuse.value = 1, 1
                same(address, name, signed(o.call(address, source, dest, their_spec, 0, pops=16)).value, transform(a, b, ours, None), what)
                same(address, name, o.read(dest, len(data)), bytes(b), what)
        if changed is not None:
            free(ours)
    set_column_orders(o, c, COLUMN_ORDERS)
    o.call(0x3553e8, 0)
    delete(None)
    same(0x3553e8, 'fft_delete_spec', 0, blocks.value, 'nothing to release')


def dot(o, c, r):
    result = o.place(bytes(4))
    f = c.function('ippsDotProd_32f', c_int, c_void_p, c_void_p, c_int, c_void_p)
    a, b = o.place(floats(r, 40)), o.place(floats(r, 40))
    (keep_x, x), (keep_y, y), mine = memory_at(o.read(a, 160)), memory_at(o.read(b, 160)), c_float()
    for arguments in ((a, b, 40, result), (0, b, 40, result), (a, 0, 40, result), (a, b, 40, 0), (a, b, 0, result), (a, b, -3, result),
                      (a, b, 1, result)):
        ours = [x if arguments[0] else None, y if arguments[1] else None, arguments[2], ctypes.byref(mine) if arguments[3] else None]
        same(0x355db8, 'ippsDotProd_32f', ctypes.c_int(o.call(0x355db8, *arguments, pops=16)).value, f(*ours), str(arguments[2]))
        same_floats(0x355db8, 'ippsDotProd_32f', o.read(result, 4), bytes(mine), str(arguments[2]))


LIBRARY = 'xvoice'
GROUPS = [short_transforms, order, radix4, columns, multiply, recombine, tables, real, without_memory]
