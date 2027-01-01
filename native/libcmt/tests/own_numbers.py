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
        ('xyz', '%d', 0, 3, []),
        ('', '%d', -1, -1, []),  # getc decrements the remaining count even at EOF
    ]
    for text in ('0', '-.125', '+0012.50', '1.25E+2', '5e-1', '1.2345678901234567', '1e-35', '3.125e+25',
                 '16777216.75', '16777217.25'):
        for form, code in (('%f', 'f'), ('%lf', 'd')):
            cases.append((text + '!', form, 1, 1, [struct.pack('<' + code, float(text))]))
    # Above 2^24 and 2^53 adjacent values differ by two. _RoundMan takes the lower one at an exact tie.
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

    # Each exception flag of the x87, then all at once. _clearfp returns the flags in the order of float.h.
    flags = (0, 1, 2, 4, 8, 16, 32, 63)
    expected = (0, 16, 0x80000, 8, 4, 2, 1, 0x8001f)
    yield 'clear status', number(6) + block(b'') + block(struct.pack('<8I', *flags)), b''.join(number(n) + number(0) for n in expected)
