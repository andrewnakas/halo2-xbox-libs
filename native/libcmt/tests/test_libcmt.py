"""The C library without its tables: strings, sorting, and products that are divided. The texts and numbers are made up."""
import struct

from beside import AT, Cases, block, cases, number


def whole(r, bits=32):
    """A whole number of so many bits, often a small one or one at the ends of the range."""
    value = r.choice((0, 1, -1, 7, 10, 255, -128, 1 << bits - 1, (1 << bits - 1) - 1, r.getrandbits(bits), r.getrandbits(r.randrange(1, bits + 1))))
    return value & (1 << bits) - 1


# the string functions by their numbers in native/libcmt/program.cpp: the name, the size of a character, the arguments (a = the text, b = the other one,
# n = a number of characters, c = a character), and whether the result is a pointer into the text
STRINGS = (('strncmp', 1, 'abn', 0), ('strncpy', 1, 'abn', 1), ('strpbrk', 1, 'ab', 1), ('strrchr', 1, 'ac', 1), ('strspn', 1, 'ab', 0),
           ('_stricmp', 1, 'ab', 0),
           ('_strnicmp', 1, 'abn', 0), ('strstr', 1, 'ab', 1), ('wcscat', 2, 'ab', 1), ('wcschr', 2, 'ac', 1),
           ('wcscmp', 2, 'ab', 0), ('wcscpy', 2, 'ab', 1), ('_wcsicmp', 2, 'ab', 0), ('wcslen', 2, 'a', 0), ('wcsncat', 2, 'abn', 1), ('wcsncmp', 2, 'abn', 0),
           ('wcsncpy', 2, 'abn', 1), ('_wcsnicmp', 2, 'abn', 0), ('wcsstr', 2, 'ab', 1), ('towlower', 2, 'c', 0))


@cases(1200)
def strings(o, r, turn):
    """A string function on two texts with few different letters, of which the second is often a part of the first."""
    which = turn % len(STRINGS)
    name, size, kinds, is_pointer = STRINGS[which]
    letters = 'aAbBzZ [\\1_\xc4\xe4\xff' + ('\u0416\u0436\u3000' if size == 2 else '')
    text = ''.join(r.choice(letters) for _ in range(r.randrange(20)))
    start = r.randrange(len(text) + 1)
    other = r.choice((''.join(r.choice(letters) for _ in range(r.randrange(6))), text[start:start + r.randrange(5)], text,
                      ''.join(letter.swapcase() if letter < '\x80' else letter for letter in text)))
    count = ord(r.choice(letters + '\0\t\n')) if 'c' in kinds else r.randrange(26)
    a, b = ((t + '\0').encode('latin-1' if size == 1 else 'utf-16-le') for t in (text, other))
    a = a.ljust(60 * size, b'\xcd')
    places = {'a': o.place(a), 'b': o.place(b), 'n': count, 'c': count}
    result = o.call(AT[name], *(places[kind] for kind in kinds))
    if is_pointer:
        result = (result - places['a'] if result else -1) & 0xffffffff
    return f'{name} {text!r} {other!r} {count}', number(0) + number(which) + block(a) + block(b) + number(count), [
        ('result', result), ('text', o.read(places['a'], len(a)))]


@cases(50)
def products_divided(o, r, turn):
    """MulDiv: a product of two numbers, divided and rounded."""
    triples = [[whole(r) for _ in range(3)] for _ in range(40)]
    results = [o.call(AT['MulDiv'], *triple, pops=12) for triple in triples]
    return 'MulDiv', number(1) + block(b''.join(number(value) for triple in triples for value in triple)), [('results', b''.join(map(number, results)))]


@cases(60)
def sorting(o, r, turn):
    """qsort: records with equal numbers show in which order it compares and exchanges."""
    width, count = r.choice((4, 8, 12, 17)), r.choice((0, 1, 2, 7, 8, 9, 40, 300))
    records = b''.join(number(r.randrange(r.choice((3, 1000)))) + r.randbytes(width - 4) for _ in range(count))

    def compare(a):
        x, y = (struct.unpack('<i', o.read(a(i), 4))[0] for i in range(2))
        return (x > y) - (x < y) & 0xffffffff
    place = o.place(records or b'\0')
    o.call(AT['qsort'], place, count, width, o.callback(compare, 0))
    return f'{count} records of {width} bytes', number(2) + number(width) + block(records), [('records', o.read(place, len(records)) if records else b'')]


TESTS = Cases('libcmt', [strings, products_divided, sorting])
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('sort.cpp', 'if (compare(p, largest) > 0)', 'if (compare(p, largest) >= 0)', 'of records with equal numbers another one goes to the end'),
    ('sort.cpp', 'middle = low + (size / 2) * width;', 'middle = low + (size / 3) * width;', 'another record divides a range'),
    ('wide_strings.cpp', '\t\tif (!*in_part)\n\t\t\treturn start;', '\t\tif (!*in_text)\n\t\t\treturn start;', 'a word is only found at the end of a text'),
]
