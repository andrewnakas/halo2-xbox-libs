"""Small cases for the numbered commands in native/libcmt/program.cpp. Expected bytes come from the inputs."""
import math
import struct

from beside import block, number


def printing():
    """Check the length, the terminator when it fits and the untouched end of the buffer."""
    for kind in range(7):
        wide = kind >= 4
        encoding = 'utf-16-le' if wide else 'ascii'
        forms = [
            # Alternate hex uses lowercase letters. A zero value has no prefix.
            ('%#x', 'i', number(0xabcdef), (), '0xabcdef'),
            ('%#.0x', 'i', number(0), (), ''),
            # Counted strings need no terminator. A wide count is in bytes.
            ('%Z', 'z', b'bytes', (), 'bytes'),
            ('%wZ', 'z', 'wide'.encode('utf-16-le'), (), 'wide'),
            ('%ws', 's', 'wide\0'.encode('utf-16-le'), (), 'wide'),
            # %g counts significant digits. Precision zero means one. Rounding can carry into a new decade.
            ('%.0g', 'd', struct.pack('<d', 8.75), (), '9'),
            ('%.3g', 'd', struct.pack('<d', 1.234375), (), '1.23'),
            ('%.1f', 'd', struct.pack('<d', 9.96875), (), '10.0'),
            # The fraction 2^-31 starts with 0.00000000046566.
            ('%.12f', 'd', struct.pack('<d', 1 + 2**-31), (), '1.000000000466'),
            ('%+06d', 'i', number(-17), (), '-00017'),
            ('%#08X', 'i', number(42), (), '0X00002A'),
            ('%#.4o', 'i', number(9), (), '0011'),
            ('%I64d', 'l', struct.pack('<q', 1 << 40), (), '1099511627776'),
            ('%*.*s', 's', 'hello\0'.encode(encoding), (-6, 3), 'hel   '),
            ('%hs', 's', b'byte\0', (), 'byte'),
            ('%.3f', 'd', struct.pack('<d', -0.0624), (), '-0.062'),
            ('%+.2E', 'd', struct.pack('<d', 125.0), (), '+1.25E+002'),
            ('%g', 'd', struct.pack('<d', 0.03125), (), '0.03125'),
        ]
        for form, letter, value, stars, text in forms:
            expected = '[' + text + ']%'
            size = len(expected)
            for room in ([size - 1, size, size + 1] if kind in (0, 2, 4, 6) else [size + 1]):
                message = struct.pack('<4I2i', 0, kind, room, len(stars), *(stars or (0, 0)))
                message += block(('[' + form + ']%%\0').encode(encoding)) + number(ord(letter)) + block(value)
                data = (expected + '\0')[:room].encode(encoding)
                yield f'printer {kind}, {form}, room {room}', message, number(size if room >= size else -1) + block(data + b'\xcd' * 64)


def scanning():
    """The delimiter stays in the stream. %n stores a count but adds nothing to the return value."""
    cases = [
        (' \t-13 0x2a!', '%d %i%n', 2, 1, [number(-13), number(42), number(10)]),
        ('077/ffff?', '%i/%hx', 2, 1, [number(63), b'\xff\xff']),
        ('-4294967297!', '%I64d', 1, 1, [struct.pack('<q', -4294967297)]),
        ('abcxyz:123.', '%3[a-c]%[^:]:%2d', 3, 2, [b'abc\0', b'xyz\0', number(12)]),
        ('ab cd!', '%*2c %2ls', 1, 1, ['cd\0'.encode('utf-16-le')]),
        # Width includes the exponent. %n counts the sign, decimal point and exponent as well as digits.
        ('12e34!', '%2f%n', 1, 4, [struct.pack('<f', 12), number(2)]),
        ('12e34!', '%4f%n', 1, 2, [struct.pack('<f', 12000), number(4)]),
        ('-.25e+2!', '%lf%n', 1, 1, [struct.pack('<d', -25), number(7)]),
        ('xyz', '%d', 0, 3, []),
        ('', '%d', -1, -1, []),  # getc decrements the remaining count even at EOF
    ]
    for text in ('0', '-.125', '+0012.50', '1.25E+2', '5e-1', '1.2345678901234567', '1e-35', '3.125e+25',
                 '16777216.75', '16777217.25'):
        for form, code in (('%f', 'f'), ('%lf', 'd')):
            cases.append((text + '!', form, 1, 1, [struct.pack('<' + code, float(text))]))
    # Just above 2^24 and 2^53 adjacent values differ by two. _RoundMan takes the lower one at an exact tie.
    for form, code, base in (('%f', 'f', 1 << 24), ('%lf', 'd', 1 << 53)):
        for lower in (base, base + 2):
            cases.append((f'{lower + 1}!', form, 1, 1, [struct.pack('<' + code, lower)]))
    for text, form, count, left, values in cases:
        message = number(1) + block(text.encode()) + block(form.encode() + b'\0')
        places = b''.join(value.ljust(80, b'\xcd') for value in values).ljust(320, b'\xcd')
        yield f'read {text!r} with {form}', message, number(count) + block(places) + number(left)


def strings():
    """Compare up to and past the first difference. Offsets into wide strings still count bytes."""
    for which, a, b, count, result in (
            (0, 'ab', 'ac', 1, 0), (0, 'ab', 'ac', 2, -1), (2, 'abc', 'cb', 0, 1), (3, 'abcba', '', 98, 3),
            (4, 'abc', 'ba', 0, 2), (5, 'aBc', 'AbC', 0, 0), (6, 'aBc', 'AbD', 3, -1), (7, 'abc', 'z', 0, -1),
            (11, 'abc', '', 99, 4), (12, 'ab', 'aa', 0, 1), (12, 'abc', 'abc', 0, 0), (14, 'aB', 'Ab', 0, 0),
            (15, 'abc', '', 0, 3), (17, 'abc', 'abd', 2, 0), (19, 'abc', 'ABd', 3, -1), (20, 'aabc', 'ab', 0, 2)):
        encoding = 'ascii' if which < 10 else 'utf-16-le'
        text = block((a + '\0').encode(encoding))
        message = number(4) + number(which) + text + block((b + '\0').encode(encoding)) + number(count)
        yield f'string function {which} on {a}, {b}', message, number(result) + text

    # A bounded copy pads short sources with zeros and leaves the next character alone.
    for which, encoding in ((1, 'ascii'), (18, 'utf-16-le')):
        for count, expected in ((0, 'abcd'), (1, 'Xbcd'), (3, 'X\0\0d')):
            message = number(4) + number(which) + block('abcd\0'.encode(encoding)) + block('X\0'.encode(encoding)) + number(count)
            yield f'copy {which}, {count}', message, number(0) + block((expected + '\0').encode(encoding))

    # strchr includes the terminator. strtok skips adjacent delimiters and replaces only those that end tokens.
    for which, count, pos, after in (
            (24, 0xfe, 1, b'a\xfe!\0'), (24, 0, 3, b'a\xfe!\0'), (24, 33, 2, b'a\xfe!\0'),
            (25, 0, 1, b',a\0,b\0'), (25, 1, 4, b',a\0,b\0'), (25, 2, -1, b',a\0,b\0')):
        text = b'a\xfe!\0' if which == 24 else b',a:,b\0'
        message = number(4) + number(which) + block(text) + block(b',:\0') + number(count)
        yield f'string function {which}, {count}', message, number(pos) + block(after)


def buffers():
    """fgets keeps the newline if it fits. Block I/O counts whole items, including on a failed refill."""
    for op, size, count, result, left, error, data in (
            (0, 1, -1, 0, 8, 0, b'12345678'), (0, 1, 1, 1, 8, 0, b'\x002345678'),
            (0, 1, 3, 1, 6, 0, b'ab\x0045678'), (0, 1, 4, 1, 5, 0, b'ab\n\x005678'),
            (1, 3, 2, 2, 2, 0, b'ab\ncde78'), (1, 4, 4, 2, 0, 1, b'ab\ncdefg'),
            (2, 0, 4, 0, 8, 0, b'ab\ncdefg'), (2, 3, 2, 2, 2, 0, b'123456fg')):
        message = number(9) + number(op) + number(size) + number(count)
        yield f'buffer {op}, {count} of {size}', message, number(result) + number(left) + number(error) + block(data)


def single(name, *args):
    """Command 8 takes integers, doubles and buffers tagged by type."""
    message = number(8) + block(name.encode() + b'\0')
    for arg in args:
        if isinstance(arg, bytes):
            message += number(ord('b')) + block(arg)
        elif isinstance(arg, float):
            message += number(ord('q')) + struct.pack('<d', arg)
        else:
            message += number(ord('i')) + number(arg)
    return message + number(0)


def arithmetic():
    """MulDiv rounds ties away from zero and rejects magnitudes above INT32_MAX."""
    for a, b, c, result in ((-3, 5, 2, -8), (3, -5, -2, 8), (7, 1, 3, 2), (1, 2, 0, -1),
                            (2147483647, 2, 2, 2147483647), (1 << 30, 2, 1, -1), (-(1 << 30), 2, 1, -1)):
        yield f'{a} * {b} / {c}', single('crt_MulDiv', a, b, c), number(result)

    # Halving carries the bottom bit of each 32-bit word into its neighbor.
    for bit in (32, 64, 95):
        data = (1 << bit).to_bytes(12, 'little')
        yield f'halve 2^{bit}', single('__shr_12', data), block((1 << (bit - 1)).to_bytes(12, 'little'))

    # Binary64 represents every integer through 2^53. Above that, adjacent values are even.
    for x, kind in ((-1.5, 0), (-3., 1), (0., 2), (2.**53 - 1, 1), (2.**53, 2)):
        yield f'parity {x}', single('_d_inttype', x), number(kind)

    # frexp splits the sign and fraction from the power of two, including for the smallest subnormal.
    for x, fraction, exponent in ((-6., -0.75, 3), (0.125, 0.5, -2), (2.**-1074, 0.5, -1073)):
        expected = block(struct.pack('<d', fraction)) + block(number(exponent))
        yield f'decompose {x}', single('_decomp', x, bytes(4)), expected
        if abs(x) >= 2.**-1022:
            yield f'restore {x}', single('_set_exp', fraction, exponent), block(struct.pack('<d', x))

    # IEEE 754 overflow rounds to infinity or the last finite value in the selected direction.
    last = float.fromhex('0x1.fffffffffffffp1023')
    for mode, positive, negative in ((0, math.inf, -math.inf), (0x400, last, -math.inf),
                                     (0x800, math.inf, -last), (0xc00, last, -last)):
        for sign, result in ((1., positive), (-1., negative)):
            message = single('_handle_exc', 1, struct.pack('<d', sign), mode | 0x27f)
            yield f'overflow {sign}, mode {mode}', message, number(1) + block(struct.pack('<d', result))

    # An x87 underflow trap scales by 2^1536. The low word here carries two units of 2^-1074.
    scaled = struct.pack('<d', (1 + 2.**-50) * 2.**513)
    yield 'masked underflow', single('_handle_exc', 2, scaled, 0x27f), number(1) + block(struct.pack('<Q', (1 << 51) + 2))


def mathematics():
    """Integers, exact binary fractions and the two directions of rounding."""
    for which, function, pairs in (
            (6, math.ceil, [(-3.75, 0), (2, 0), (2.25, 0)]),
            (7, math.floor, [(-3.75, 0), (2, 0), (2.25, 0)]),
            (8, math.fmod, [(7, 2), (-7, 2), (1, -3)]),
            (9, pow, [(-2, 3), (2, -3), (0.5, 0), (-3, 2)])):
        inputs = b''.join(struct.pack('<dd', x, y) for x, y in pairs)
        results = b''.join(struct.pack('<d', function(x) if which < 8 else function(x, y)) for x, y in pairs)
        yield function.__name__, number(3) + number(which) + block(inputs), block(results) + block(bytes(4 * len(pairs)))

    # Odd powers preserve the sign of zero. A NaN second operand propagates, and this runtime sets EDOM (33).
    for which, x, y, result, error in (
            (9, -0., 3., -0., 0), (9, -0., 2., 0., 0), (9, 0., -2., math.inf, 34),
            (9, 2., math.nan, math.nan, 33), (8, 3., math.nan, math.nan, 33)):
        inputs = number(3) + number(which) + block(struct.pack('<dd', x, y))
        yield f'math {which}, {x}, {y}', inputs, block(struct.pack('<d', result)) + block(number(error))

    # Unmask one exception. The handler sees both operands of a binary operation and can replace the result.
    for which, operation, control, cause, status, x, y, result, error in (
            (8, 22, 0x27e, 16, 0xc0000090, 7., 0., math.nan, 33),   # fmod by zero is invalid
            (9, 29, 0x27b, 8, 0xc000008e, 0., -2., math.inf, 34),   # negative power of zero
            (5, 13, 0x27e, 16, 0xc0000090, 2., 0., math.nan, 33)):  # acos outside [-1, 1]
        handler = struct.pack('<dII', -1.25, 0, 4)
        message = number(7) + number(control) + block(handler) + number(which) + block(struct.pack('<dd', x, y))
        record = struct.pack('<8I3d', status, 0, 1, operation, cause, cause, int(which >= 8), 0, x, y, result)
        expected = block(struct.pack('<d', -1.25)) + block(number(error)) + block(record) + number(control)
        yield f'exception in operation {operation}', message, expected

    # Each exception flag of the x87, then all at once. _clearfp returns the flags in the order of float.h.
    flags = (0, 1, 2, 4, 8, 16, 32, 63)
    expected = (0, 16, 0x80000, 8, 4, 2, 1, 0x8001f)
    yield 'clear status', number(6) + block(b'') + block(struct.pack('<8I', *flags)), b''.join(number(n) + number(0) for n in expected)
