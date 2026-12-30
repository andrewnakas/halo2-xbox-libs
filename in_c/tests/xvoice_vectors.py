"""The vector functions of the voice library: copies, the smallest and the largest element, searches, and sums of products."""
import ctypes
import itertools
import math
import struct
from ctypes import c_double, c_float, c_int, c_int16, c_int32, c_uint, c_void_p

from compare import KINDS, Different, cancelling, floats, generator, memory_at, memory_of, same, same_floats, unpack

LIBRARY = 'xvoice'
TABLES = {'g_column_orders': 80}
GUARD = b'\xee' * 32
COUNTS = list(range(0, 70)) + [127, 128, 129, 255, 1000, 5003]


def copies(o, c):
    r = generator('copies')
    copy = c.function('copy_bytes', None, c_void_p, c_void_p, c_int)
    clear = c.function('clear_bytes', c_void_p, c_void_p, c_int)
    fill = c.function('fill_elements', c_void_p, c_void_p, c_uint, c_void_p, c_int)
    for case, bytes_ in enumerate(COUNTS * 16):
        o.forget()
        source_at, dest_at = case % 16, case // 7 % 16
        data = r.randbytes(bytes_)
        for address in (0x35bb50, 0x35c540):
            dest = o.place(GUARD + bytes(bytes_) + GUARD, dest_at)
            returned = o.call(address, o.place(data, source_at), dest + 32, bytes_)
            ours = memory_of(GUARD + bytes(bytes_) + GUARD)
            copy(data, ctypes.addressof(ours) + 32, bytes_)
            same(address, 'copy_bytes', (returned, o.read(dest, bytes_ + 64)), (bytes_, bytes(ours)), f'{bytes_} bytes, {source_at} to {dest_at}')
        for address in (0x35bd62, 0x35c682):
            dest = o.place(GUARD + data + GUARD, dest_at)
            returned = o.call(address, dest + 32, bytes_)
            ours = memory_of(GUARD + data + GUARD)
            clear(ctypes.addressof(ours) + 32, bytes_)
            same(address, 'clear_bytes', (returned, o.read(dest, bytes_ + 64)), (dest + 32, bytes(ours)), f'{bytes_} bytes at {dest_at}')
    fills = {1: (0x35be95, 0x35c7b3), 2: (0x35bfd3, 0x35c8f1), 4: (0x35c140, 0x35ca60), 8: (0x35c290, 0x35cbc0), 16: (0x35c3a0, 0x35ccd0)}
    for size, pair in fills.items():
        for case, count in enumerate(COUNTS * 16):
            o.forget()
            value = r.randbytes(size)
            dest_at = case // 5 % 16
            before = r.randbytes(count * size)
            for address in pair:
                dest = o.place(GUARD + before + GUARD, dest_at)
                returned = o.call(address, value + bytes(-size % 4), dest + 32, count)
                ours = memory_of(GUARD + before + GUARD)
                fill(value, size, ctypes.addressof(ours) + 32, count)
                same(address, 'fill_elements', (returned, o.read(dest, count * size + 64)), (dest + 32, bytes(ours)),
                     f'{count} elements of {size} at {dest_at}')

        for count, address in itertools.product((-1, -3, -100), pair):
            dest = o.place(GUARD * 8)
            o.call(address, value + bytes(-size % 4), dest + 96, count)
            ours = memory_of(GUARD * 8)
            fill(value, size, ctypes.addressof(ours) + 96, count)
            same(address, 'fill_elements', o.read(dest, 256), bytes(ours), f'{count} elements')

    # copies of vectors
    copy_16sc = c.function('ippsCopy_16sc', c_int, c_void_p, c_void_p, c_int)
    for case, count in enumerate([-1, 0, 1, 2, 63, 2047, 2048, 4095, 4096, 5119, 5120, 5121, 6000, 9001]):
        for at in (0, 4, 8, 12):
            o.forget()
            data = r.randbytes(max(count, 0) * 4)
            source, dest = o.place(data, at), o.place(bytes(len(data) + 32), 4 * (case % 4))
            ours = memory_of(bytes(len(data) + 32))
            for arguments in ((1, 1), (0, 1), (1, 0)) if at == 0 else ((1, 1),):
                returned = o.call(0x352998, source * arguments[0], dest * arguments[1], count, pops=12)
                mine = copy_16sc(data if arguments[0] else None, ours if arguments[1] else None, count)
                same(0x352998, 'ippsCopy_16sc', (c_int(returned).value, o.read(dest, len(data) + 32)), (mine, bytes(ours)),
                     f'{count} elements at {at}')
    for bytes_ in (0, 5, 0x4fff, 0x5000, 0x5007, 0x6000, 0x7ff9, 0x9123):
        for source_at, dest_at in ((0, 0), (1, 0), (0, 3), (5, 6)):
            o.forget()
            data = r.randbytes(bytes_)
            dest = o.place(bytes(bytes_ + 32), dest_at)
            returned = o.call(0x352a38, o.place(data, source_at), dest, bytes_)
            ours = memory_of(bytes(bytes_ + 32))
            copy(data, ours, bytes_)
            same(0x352a38, 'copy_bytes', (returned, o.read(dest, bytes_ + 32)), (dest, bytes(ours)), f'{bytes_} bytes')


def doubles(r, n, kind):
    if kind == 'bits':
        return b''.join(struct.pack('<Q', r.getrandbits(64)) for _ in range(n))
    if kind == 'near':
        base = r.getrandbits(64) & ~0xf00000003
        return b''.join(struct.pack('<Q', base ^ r.choice((0, 1, 2, 3, 1 << 32, 1 << 33, 1 << 63))) for _ in range(n))
    if kind == 'edge':
        return struct.pack(f'<{n}d', *(r.choice((0.0, -0.0, math.inf, -math.inf, 5e-324, -5e-324, 1.0, -1.0, math.nan)) for _ in range(n)))
    return struct.pack(f'<{n}d', *(r.uniform(-1e3, 1e3) for _ in range(n)))


NOT_NUMBERS = (0x7fc00000, 0xffc00001, 0x7f800001, 0xffbfffff)        # NaNs: two quiet ones, two signaling ones


def hard_floats(r, n, kind):
    """n floats where it counts which are compared with each other. signs: zeros of both signs and little else; rare: one NaN or two among numbers;
    NaN: many of them."""
    if kind == 'signs':
        return struct.pack(f'<{n}f', *(r.choice((0.0, -0.0, 0.0, -0.0, r.choice((-1.0, 1.0, 0.0)))) for _ in range(n)))
    data = [struct.unpack('<I', struct.pack('<f', r.choice((0.0, -0.0, 1.0, -1.0, math.inf, -math.inf, r.uniform(-9, 9)))))[0] for _ in range(n)]
    for _ in range(r.randint(1, 2) if kind == 'rare' else n // 2):
        data[r.randrange(n)] = r.choice(NOT_NUMBERS)
    return struct.pack(f'<{n}I', *data)


def extremes(o, c):
    r = generator('extremes')
    of_float = c.function('vector_extreme_float', None, c_void_p, c_int, c_void_p, c_int)
    of_blocks = c.function('extreme_float_of_blocks', c_float, c_void_p, c_int, c_int)
    of_double = c.function('vector_extreme_double', None, c_void_p, c_int, c_void_p, c_int)
    of_short = c.function('vector_extreme_short', None, c_void_p, c_int, c_void_p, c_int)
    largest = c.function('ippsMax_32f', c_int, c_void_p, c_int, c_void_p)
    result, ours = o.place(bytes(8)), memory_of(bytes(8))
    after_result = o.next
    for case, count in enumerate([*list(range(0, 70)) * 20, *[1000, 4099] * 8]):
        o.next = after_result
        kind = ('sound', 'wide', 'infinite', 'signs', 'rare', 'NaN')[case % 6] if count else 'sound'
        n = max(count, 1)            # without elements they give the first one all the same
        if kind == 'infinite':
            data = struct.pack(f'<{n}f', *(r.choice((math.inf, -math.inf, 3.4028235e38, -3.4028235e38, 1e-45, -1.0)) for _ in range(n)))
        else:
            data = hard_floats(r, n, kind) if kind in ('signs', 'rare', 'NaN') else floats(r, n, kind)
        at = 4 * r.randrange(8)
        vector, (keep, mine) = o.place(data, at), memory_at(data, at)
        what = f'{count} floats at {at}, {kind}'
        for address, which in ((0x36bcb0, 0), (0x36c070, 1)):
            o.call(address, vector, count, result)
            of_float(mine, count, ours, which)
            same_floats(address, 'vector_extreme_float', o.read(result, 4), bytes(ours)[:4], what)
            if kind in ('sound', 'wide', 'infinite'):
                # An address that is no multiple of 4 has a way of its own, which gives the same number.
                o.call(address, o.place(data, at + 1 + case % 3), count, result)
                if unpack(o.read(result, 4)) != unpack(bytes(ours)[:4]):
                    raise Different(f'vector_extreme_float ({address:06x}) {what}: another number at an odd address')
        o.write(result, b'\xcc' * 4)
        ours[:4] = b'\xcc' * 4
        returned = c_int(o.call(0x366b4c, vector, count, result, pops=12)).value
        same(0x366b4c, 'ippsMax_32f', returned, largest(mine, count, ours))
        same_floats(0x366b4c, 'ippsMax_32f', o.read(result, 4), bytes(ours)[:4], what)
        if count and count % 8 == 0:
            for address, which in ((0x366d42, 0), (0x366da1, 1)):
                o.call(address, o.place(data), count)
                same_floats(address, 'extreme_float_of_blocks', bytes(c_float(top(o))), bytes(c_float(of_blocks(mine, count, which))), what)

    for case, count in enumerate(list(range(1, 70)) * 6 + [1000, 4099] * 4):
        o.next = after_result
        at = case // 5 % 16 if case % 4 == 0 else 4 * (case // 5 % 4)
        kind = ('bits', 'near', 'edge', 'plain')[case % 4]
        data = doubles(r, count, kind)
        vector = o.place(data, at)
        for address, which in ((0x36bda0, 0), (0x36c160, 1)):
            for n in (count, 0) if case < 8 else (count,):
                o.call(address, vector, n, result)
                of_double(data, n, ours, which)
                same(address, 'vector_extreme_double', o.read(result, 8), bytes(ours), f'{n} doubles at {at}, {kind}')

        limit = r.choice((3, 300, 32767))
        data = struct.pack(f'<{count}h', *(r.randint(-limit - 1, limit) for _ in range(count)))
        vector = o.place(data, 2 * (at // 2))
        for address, which in ((0x36bfa0, 0), (0x36c360, 1)):
            o.call(address, vector, count, result)
            of_short(data, count, ours, which)
            same(address, 'vector_extreme_short', o.read(result, 2), bytes(ours)[:2], f'{count} shorts at {at}')
        if count % 16 == 0:
            for address, which in ((0x366ba2, 0), (0x366c12, 1)):
                returned = o.call(address, vector, count)
                of_short(data, count, ours, which)
                same(address, 'vector_extreme_short', struct.pack('<I', returned), bytes(ours)[:2] * 2, f'{count} shorts at {at}')
    some = o.place(bytes(16))
    for arguments in ((0, 4, some), (some, 4, 0), (some, 0, some), (some, -7, some)):
        same(0x366b4c, 'ippsMax_32f', c_int(o.call(0x366b4c, *arguments, pops=12)).value,
             largest(*(ours if a == some else a or (None if i != 1 else 0) for i, a in enumerate(arguments))), str(arguments))


def top(o):
    from original import double_of
    return double_of(o.top())



def searches(o, c):
    r = generator('searches')
    of_float = c.function('find_extreme_float', c_float, c_void_p, c_int, c_void_p, c_int)
    of_double = c.function('find_extreme_double', c_double, c_void_p, c_int, c_void_p, c_int)
    in_blocks = c.function('find_largest_float', c_float, c_void_p, c_int, c_void_p)
    checked = c.function('ippsMinIndx_32f', c_int, c_void_p, c_int, c_void_p, c_void_p)
    mine = c_int()
    value = c_float()
    for case, count in enumerate([*list(range(1, 80)) * 5, *(33, 34) * 40, *[2047, 2048, 2049, 2060, 4096, 4099, 6200] * 3]):
        o.forget()
        kind = KINDS[case % len(KINDS)]
        data = hard_floats(r, count, 'rare') if kind == 'edge' else floats(r, count, kind)
        index, result, vector = o.place(bytes(4)), o.place(bytes(4)), o.place(data, 4 * (case // 5 % 4))
        what = f'{count} floats, {kind}'
        for address, which in ((0x366eb4, 0), (0x366efd, 1)):
            o.call(address, vector, count, index)
            my_value = of_float(data, count, ctypes.byref(mine), which)
            same_floats(address, 'find_extreme_float', bytes(c_float(top(o))), bytes(c_float(my_value)), what)
            same(address, 'find_extreme_float', o.read(index, 4), bytes(mine), what)
        wide = doubles(r, count, 'edge') if case % 2 else struct.pack(f'<{count}d', *(r.gauss(0, 1) for _ in range(count)))
        vector_64 = o.place(wide, 8 * (case % 2))
        for address, which in ((0x366f4d, 0), (0x366f9d, 1)):
            o.call(address, vector_64, count, index)
            theirs, ours = top(o), of_double(wide, count, ctypes.byref(mine), which)
            if not (math.isnan(theirs) and math.isnan(ours)):
                same(address, 'find_extreme_double', struct.pack('<d', theirs), struct.pack('<d', ours), what)
            same(address, 'find_extreme_double', o.read(index, 4), bytes(mine), what)

        # The search in blocks: the addresses count. Quiet NaNs only, since with a signaling one the original may search without end.
        if kind == 'edge':
            values = (3.4028235e38, -1.0, math.inf, -math.inf, -3.4028235e38, *(math.nan,) * r.randrange(2))
            data = struct.pack(f'<{count}f', *(r.choice(values) for _ in range(count)))
        elif kind == 'zeros':
            data = struct.pack(f'<{count}f', *(r.choice((0.0, -0.0, -1.0, -1.0)) for _ in range(count)))
        at = 4 * r.randrange(8)
        vector, (keep, my_vector) = o.place(data, at), memory_at(data, at)
        what = f'{count} floats at {at}, {kind}'
        for with_index in (1, 0):
            o.write(index, b'\xcc' * 4)
            mine.value = -0x33333334
            returned = c_int(o.call(0x356e24, vector, count, result, index * with_index, pops=16)).value
            ours = checked(my_vector, count, ctypes.byref(value), ctypes.byref(mine) if with_index else None)
            same(0x356e24, 'ippsMinIndx_32f', (returned, o.read(index, 4)), (ours, bytes(mine)), what)
            same_floats(0x356e24, 'ippsMinIndx_32f', o.read(result, 4), bytes(value), what)
        if count >= 34:
            o.call(0x356ec4, vector, count, index)
            my_value = bytes(c_float(in_blocks(my_vector, count, ctypes.byref(mine))))
            same(0x356ec4, 'find_largest_float', o.read(index, 4), bytes(mine), what)
            same_floats(0x356ec4, 'find_largest_float', bytes(c_float(top(o))), my_value, what)
    some = o.place(bytes(16))
    buffer = memory_of(bytes(16))
    for arguments in ((0, 4, some, some), (some, 4, 0, some), (some, 0, some, some), (some, -2, some, 0)):
        same(0x356e24, 'ippsMinIndx_32f', c_int(o.call(0x356e24, *arguments, pops=16)).value,
             checked(*(a if i == 1 else buffer if a else None for i, a in enumerate(arguments))), str(arguments))

    find_short = c.function('find_short', c_int, c_void_p, c_int16)
    find_dword = c.function('find_dword', c_int, c_void_p, c_int32)
    for case in range(300):
        o.forget()
        count = r.randint(1, 70)
        shorts = [r.randint(-9, 9) for _ in range(count)]
        longs = [r.choice((r.getrandbits(31), -1, 0, 0x10001, 0x10000)) for _ in range(count)]
        wanted = r.randrange(count)
        data = struct.pack(f'<{count}h', *shorts)
        same(0x366c83, 'find_short', o.call(0x366c83, o.place(data + bytes(32)), shorts[wanted]), find_short(data, shorts[wanted]))
        data = struct.pack(f'<{count}i', *longs)
        same(0x366e03, 'find_dword', o.call(0x366e03, o.place(data + bytes(32)), longs[wanted]), find_dword(data, longs[wanted]))


def sums_of_floats(o, c):
    """The vectors lie at the same places for both, since the order of the additions depends on that. `large`: products that are too large together, or
    not, by the order."""
    r = generator('sums')
    functions = ((0x365ee0, 'sum_products_float', 1, 1), (0x366020, 'sum_products_complex', 2, 2), (0x366120, 'sum_products_real_complex', 1, 2))
    for address, name, a_parts, b_parts in functions:
        f = c.function(name, None, c_void_p, c_void_p, c_int, c_void_p)
        for case, count in enumerate([*list(range(1, 70)) * 14, 1000, 1003]):
            o.forget()
            kind = ('sound', 'small', 'zeros', 'wide', 'large', 'cancelling' if a_parts == b_parts else 'edge')[case % 6]
            if kind == 'cancelling':
                a, b = cancelling(r, count * a_parts, a_parts)
            elif kind == 'large':
                a, b = (struct.pack(f'<{count * parts}f', *(r.choice((2.0 ** 63, -2.0 ** 63, 2.0 ** 35, -2.0 ** 35, 1.0)) for _ in range(count * parts)))
                        for parts in (a_parts, b_parts))
            else:
                a, b = floats(r, count * a_parts, kind), floats(r, count * b_parts, kind)
            at, b_at = 4 * (case % 4), 4 * r.randrange(4)
            result, ours = o.place(bytes(8)), memory_of(bytes(8))
            o.call(address, o.place(a, at), o.place(b, b_at), count, result)
            (keep_a, mine_a), (keep_b, mine_b) = memory_at(a, at), memory_at(b, b_at)
            f(mine_a, mine_b, count, ours)
            same_floats(address, name, o.read(result, 4 * b_parts), bytes(ours)[:4 * b_parts], f'{count} at {at} and {b_at}, {kind}')
        o.call(address, o.place(a), o.place(b), 0, result)
        f(memory_at(a)[1], b, 0, ours)
        same(address, name, o.read(result, 4 * b_parts), bytes(ours)[:4 * b_parts], 'nothing')


def shorts(r, count, kind):
    if kind == 'lowest':
        return [r.choice((-32768, -32768, 32767, 0)) for _ in range(count)]
    return [r.randint(-32768, 32767) if kind == 'wide' else r.randint(-200, 200) for _ in range(count)]


def sums_of_shorts(o, c):
    r = generator('sums of shorts')
    scaled = ((0x366230, 'sum_products_short_scaled', 1, 1), (0x366370, 'sum_products_complex_short_scaled', 2, 2),
              (0x366480, 'sum_products_real_complex_short_scaled', 1, 2))
    for address, name, a_parts, b_parts in scaled:
        f = c.function(name, None, c_void_p, c_void_p, c_int, c_void_p, c_int)
        size = 8 if b_parts == 2 else 4
        for case in range(900):
            o.forget()
            count, kind = r.randint(1, 45), ('wide', 'small', 'lowest')[case % 3]
            scale = r.choice((0, r.randint(1, 31), r.randint(1, 20), r.randint(-20, -1), r.randint(32, 40)))
            a, b = (struct.pack(f'<{count * parts}h', *shorts(r, count * parts, kind)) for parts in (a_parts, b_parts))
            result, ours = o.place(bytes(8)), memory_of(bytes(8))
            o.call(address, o.place(a, 2 * (case % 4)), o.place(b, 2 * (case // 4 % 4)), count, result, scale)
            f(a, b, count, ours, scale)
            same(address, name, o.read(result, size), bytes(ours)[:size], f'{count}, {kind}, scale {scale}')
        # two products at the ends of the range and two others: sums that overflow, or that do so when they are rounded; and no product at all
        for case in range(400):
            o.forget()
            scale, count = r.randint(-17, 34), 4 if case % 8 else 0
            a = struct.pack(f'<{4 * a_parts}h', *([-32768] * 2 * a_parts + shorts(r, 2 * a_parts, 'wide')))
            b = struct.pack(f'<{4 * b_parts}h', *([-32768] * b_parts + [32767] * b_parts + shorts(r, 2 * b_parts, 'wide')))
            result, ours = o.place(bytes(8)), memory_of(bytes(8))
            o.call(address, o.place(a), o.place(b), count, result, scale)
            f(a, b, count, ours, scale)
            same(address, name, o.read(result, size), bytes(ours)[:size], f'{count} near the ends, scale {scale}')

    # `lowest` has pairs of products that are too large together. Which elements are a pair depends on the address of the first vector.
    exact = ((0x366590, 'sum_products_short', 1, 1), (0x366680, 'sum_products_real_complex_short', 1, 2),
             (0x366780, 'sum_products_complex_short', 2, 2))
    for address, name, a_parts, b_parts in exact:
        f = c.function(name, None, c_void_p, c_void_p, c_int, c_void_p)
        for case in range(600):
            o.forget()
            count, kind, at = r.randint(0, 45), ('wide', 'small', 'lowest')[case % 3], 2 * (case % 4)
            if count == 0:
                at = 0            # elsewhere sum_products_short multiplies elements even then
            a, b = (struct.pack(f'<{count * parts}h', *shorts(r, count * parts, kind)) for parts in (a_parts, b_parts))
            result, ours = o.place(bytes(16)), memory_of(bytes(16))
            o.call(address, o.place(a, at), o.place(b, 2 * (case // 4 % 4)), count, result)
            keep, mine = memory_at(a, at)
            f(mine, b, count, ours)
            same(address, name, o.read(result, 8 * b_parts), bytes(ours)[:8 * b_parts], f'{count} at {at}, {kind}')


# Functions without a C version, and why.
WITHOUT = {0x35c4a0: 'only reads ahead into the cache', 0x35c4f0: 'only reads ahead into the cache'}
GROUPS = [copies, extremes, searches, sums_of_floats, sums_of_shorts]
