"""The C library: printing into memory, reading texts, whole numbers from texts, mathematics, strings, sorting, and the control word of the coprocessor.
Format strings and arguments are made up."""
import math
import struct

from unicorn import x86_const as x86

from beside import AT, block, cases, number, original
import libcmt_math                          # beside says where this one is
from compare_values import values_of
from calculating import Calculations, cases_equal, doubles_near

ERRNO = original.THREAD + 0x400 + 8                        # s_thread_data::error, see Calculator
# the functions that print, in the order of their numbers in native/libcmt/program.cpp: the name, and whether the characters are wide, the buffer has a limit,
# and the arguments are a list
PRINTERS = (('_snprintf', False, True, False), ('sprintf', False, False, False), ('_vsnprintf', False, True, True), ('vsprintf', False, False, True),
            ('_snwprintf', True, True, False), ('swprintf', True, False, False), ('_vsnwprintf', True, True, True))
PLACES, PLACE_SIZE = 4, 80
READ_FROM_MEMORY = 0x41                                    # the flags of a stream: _IOREAD | _IOSTRG


def prepare(o):
    o.call(AT['install_float_conversions'])
    for name in ('RtlInitializeCriticalSection', 'RtlEnterCriticalSection', 'RtlLeaveCriticalSection'):
        o.answer_import(name, lambda a: 0, pops=4)


def double(r):
    """A number of any kind, often one with few digits or one whose digits end in a 5."""
    kind = r.random()
    if kind < 0.2:
        return r.choice(libcmt_math.SPECIAL)
    if kind < 0.5:
        return r.choice((-1, 1)) * r.randrange(100000) / 10 ** r.randrange(6)
    if kind < 0.7:
        return (r.randrange(2000) + 0.5) / 2 ** r.randrange(12)
    if kind < 0.9:
        return r.choice((-1, 1)) * r.random() * 10 ** r.randrange(-12, 20)
    return struct.unpack('<d', r.randbytes(8))[0]


def whole(r, bits=32):
    """A whole number of so many bits, often a small one or one at the ends of the range."""
    value = r.choice((0, 1, -1, 7, 10, 255, -128, 1 << bits - 1, (1 << bits - 1) - 1, r.getrandbits(bits), r.getrandbits(r.randrange(1, bits + 1))))
    return value & (1 << bits) - 1


def conversion(r, is_wide):
    """A conversion for printf. Returns its text, the numbers for its stars, and its argument: a letter for the type, and bytes."""
    flags = ''.join(r.sample('-+ #0', r.choice((0, 0, 1, 1, 2, 3))))
    stars = []

    def given(most):
        value = r.randrange(most)
        if r.random() < 0.15:
            stars.append(r.choice((value, value, -value)))
            return '*'
        return str(value) if value or r.random() < 0.5 else ''
    width = given(30) if r.random() < 0.6 else ''
    if width.startswith('0'):
        width = ''
    precision = '.' + given(r.choice((3, 12, 25, 25, 400))) if r.random() < 0.6 else ''
    letter = r.choice('diuoxXdiuoxXcCsSsSeEfgGeEfgGpZ')
    size = r.choice(('', '', '', 'h', 'l', 'w'))
    if letter in 'diuoxX':
        size = r.choice(('', '', 'h', 'l', 'I64', 'I64', 'I32', 'I'))
        argument = ('l', struct.pack('<Q', whole(r, 64))) if size == 'I64' else ('i', struct.pack('<I', whole(r)))
    elif letter in 'eEfgG':
        size, argument = r.choice(('', '', 'l')), ('d', struct.pack('<d', double(r)))
    elif letter in 'cC':
        argument = 'i', struct.pack('<I', r.choice((r.randrange(1, 256), r.randrange(32, 127), r.randrange(0x10000))))
    elif letter == 'p':
        size, argument = '', ('i', struct.pack('<I', r.getrandbits(32)))
    else:
        text = ''.join(chr(r.choice((r.randrange(32, 127), r.randrange(32, 127), r.randrange(1, 256)))) for _ in range(r.randrange(20)))
        if letter == 'Z':
            size = r.choice(('', 'w'))
            argument = 'z', text.encode('utf-16-le' if size == 'w' else 'latin-1')
        else:
            # the plain letter means a text like the format, the capital one the other kind; a size decides itself
            as_format = letter == 's'
            wide_text = {'h': False, 'l': True, 'w': True}.get(size, is_wide == as_format)
            argument = ('0', b'') if r.random() < 0.05 else ('s', (text + '\0').encode('utf-16-le' if wide_text else 'latin-1'))
    return f'%{flags}{width}{precision}{size}{letter}', stars, argument


@cases(2625)
def printing(o, r, turn):
    """One conversion with a text around it, by one of the seven functions, into buffers that are sometimes too small."""
    prepare(o)
    kind = turn % len(PRINTERS)
    _, is_wide, has_limit, _ = PRINTERS[kind]
    text, stars, (letter, value) = conversion(r, is_wide)
    text = r.choice(('', 'a%%b ', '\u00a7')) + text + r.choice(('', '|%d', '%%%u.'))
    count = 1200 if not has_limit or r.random() < 0.8 else r.randrange(1, 30)
    return printed(o, kind, text, stars, letter, value, count)


def printed(o, kind, text, stars, letter, value, count):
    """The case of one conversion. kind: the number of the function; count: how many characters the buffer has room for."""
    function, is_wide, has_limit, takes_list = PRINTERS[kind]
    encoded = (text + '\0').encode('utf-16-le' if is_wide else 'latin-1')
    room = count * (2 if is_wide else 1) + 64
    buffer, place = o.place(b'\xcd' * room), o.place(encoded)
    argument = {'i': value, 'l': value, 'd': value, '0': bytes(4)}.get(letter)
    if argument is None:
        argument = number(o.place(value))
        if letter == 'z':
            argument = number(o.place(struct.pack('<HHI', len(value), len(value), struct.unpack('<I', argument)[0])))
    first = [buffer] + ([count] if has_limit else []) + [place]
    if takes_list:
        result = o.call(AT[function], *first, o.place(b''.join(map(number, stars)) + argument + number(77)))
    else:
        result = o.call(AT[function], *first, *stars, argument, 77)
    message = struct.pack('<4I2i', 0, kind, count, len(stars), *(stars + [0, 0])[:2]) + block(encoded) + number(ord(letter)) + block(value)
    return f'{function} {text!r} of {letter} {value!r}{f" with {stars}" if stars else ""}, room for {count}', message, [
        ('result', result), ('text', o.read(buffer, room))]


A_NUMBER = 'i', number(12345)
RARE_FORMS = [                                             # what printing does not hit upon, or hardly ever
    # more digits than the function has room for, and more than any number has
    ('%.700d', *A_NUMBER), ('%.600f', 'd', struct.pack('<d', 1.5)), ('%.600e', 'd', struct.pack('<d', -2.25)), ('%#.0f', 'd', struct.pack('<d', 3.0)),
    ('%#.0e', 'd', struct.pack('<d', 3.0)), ('%.20f', 'd', struct.pack('<d', 9.5e-12)), ('%.3g', 'd', struct.pack('<d', 9.9996e-5)),
    # infinite, or no number at all; and the smallest number that there is
    ('%f', 'd', bytes.fromhex('000000000000f07f')), ('%e', 'd', bytes.fromhex('010000000000f07f')), ('%g', 'd', bytes.fromhex('000000000000f8ff')),
    ('%.1f', 'd', bytes.fromhex('010000000000f8ff')), ('%5.2e', 'd', bytes.fromhex('0100000000000000')),
    # no text, and a letter that is no conversion
    ('%Z|', '0', b''), ('%wZ|', '0', b''), ('%y|%d', *A_NUMBER), ('%hc%lc', *A_NUMBER)]


@cases(len(PRINTERS) * len(RARE_FORMS))
def rare_printing(o, r, turn):
    """The same seven functions with what is rare: hundreds of digits, numbers that are infinite or none, no text."""
    prepare(o)
    form, letter, value = RARE_FORMS[turn // len(PRINTERS)]
    return printed(o, turn % len(PRINTERS), 'a' + form, [], letter, value, 1200)


def reading_item(r):
    """A conversion for scanf that stores its value, or not, and a text that may be meant for it."""
    letter = r.choice('ddiuxoefgfgscsn[[pS')
    width = r.choice(('', '', '', str(r.randrange(1, 9)), str(r.randrange(10, 20))))
    star = '*' if r.random() < 0.15 else ''
    size = ''
    if letter in 'diuxo':
        size = r.choice(('', '', 'h', 'l', 'I64'))
        value = whole(r, 64 if size == 'I64' else 32)
        text = r.choice((str(value), f'{value:x}', f'{value:o}', f'0x{value:X}', f'-{value & 0xfff}', f'+{value & 0xff}', '08', '0x', '-', 'q'))
    elif letter in 'efg':
        size = r.choice(('', 'l', 'l'))
        text = r.choice((repr(double(r)), f'{double(r):.3e}', '1e', '.5', '5.', '-.', '1e+400', '+12.25E-3', '1d5', '3.4028236e38', str(r.getrandbits(80))))
        if size == '':
            text = r.choice((text, str(r.uniform(-1000, 1000))))
        elif r.random() < 0.2:
            # 25 digits, one more than are used; the first 17 are exactly in the middle between two doubles
            return f'%{star}{size}{letter}', f'{2 ** 52 + r.randrange(2 ** 52)}.5000000{r.choice(("09", "04", "09", "54", "10"))}'
    elif letter in 'csS':
        size = r.choice(('', '', 'h', 'l'))
        text = ''.join(r.choice('abcXYZ019_\u00e4') for _ in range(r.randrange(1, 9)))
    elif letter == 'n':
        width, text = '', ''
    elif letter == 'p':
        text = f'{r.getrandbits(32):08X}'
    else:
        letter = r.choice(('[a-z]', '[^,]', '[0-9.]', '[]x]', '[^] ]', '[a-cx-z-]'))
        text = ''.join(r.choice('abcxyz019.-]') for _ in range(r.randrange(1, 9)))
    return f'%{star}{width}{size}{letter}', text[:24]


@cases(1500)
def reading(o, r, turn):
    """Formats with one to four conversions, on texts that fit more or less."""
    prepare(o)
    text = form = ''
    for _ in range(r.choice((1, 1, 2, 3, 4))):
        one, meant = reading_item(r)
        between = r.choice(('', ' ', ' ', ',', ' , ', ':'))
        form += one + between
        text += r.choice(('', '', ' ', '\t\n ')) + meant + (between if r.random() < 0.9 else r.choice((' ', ';', '')))
    return read(o, form, text[:38])


RARE_READS = [                                             # a format and its text: what reading does not hit upon, or hardly ever
    # sizes that hardly anybody gives
    ('%hd,%ld,%I64d', '70000,5,99999999999'), ('%I32d %Id', '77 78'), ('%hhd %Lf', '300 1.25'), ('%ws %hs', 'wide bytes'), ('%lc%hc', 'ab'),
    ('%l[a-z]%h[0-9]', 'abc123'),
    # letters between the conversions, which have to be in the text, too
    ('a%db', 'a5c'), ('a%db', 'x5b'), ('%d%%%d', '5%6'), ('%d%%%d', '5&6'),
    # a width that ends in the middle of a number, or a text that does
    ('%3f%5f', '1234.5678'), ('%2e|%f', '1e+5'), ('%4lf', '-1.2e5'), ('%6f', '1.5e+30'), ('%i', '0x'), ('%3x%2x', '0x1ff'), ('%2o%d', '789'),
    # nothing is stored, only a count, or nothing may be read; a list of letters with ], one that is the wrong way round, and a letter that is no conversion
    ('%*d%n%d', '12 34'), ('%0d%d', '5 6'), ('%[^]a]', 'bc]'), ('%[z-a]', 'maz'), ('%y', '5'),
    # no number, numbers that are too large or too small, and no text
    ('%d', '--5'), ('%e', '1e5000'), ('%e', '1e-5000'), ('%lf', '0.' + '0' * 20 + '1'), ('%d', '99999999999'), ('%x', '1234567890abcdef0'), ('%d', '')]


@cases(len(RARE_READS))
def rare_reading(o, r, turn):
    """fscanf with a format and a text of RARE_READS."""
    prepare(o)
    return read(o, *RARE_READS[turn])


def read(o, form, text):
    """The case of one text and its format."""
    data = text.encode('latin-1')
    places = o.place(b'\xcd' * PLACES * PLACE_SIZE)
    where = o.place(data + b'\0')
    stream = o.place(struct.pack('<IiIIiiiI', where, len(data), where, READ_FROM_MEMORY, 0, 0, 0, 0) + bytes(0x40))
    result = o.call(AT['fscanf'], stream, o.place(form.encode('latin-1') + b'\0'), *(places + i * PLACE_SIZE for i in range(PLACES)))
    return f'fscanf {form!r} on {text!r}', number(1) + block(data) + block(form.encode('latin-1') + b'\0'), [
        ('result', result), ('values', o.read(places, PLACES * PLACE_SIZE)), ('what is left', struct.unpack('<I', o.read(stream + 4, 4))[0])]


@cases(100)
def whole_numbers(o, r, turn):
    """atol and _atoi64."""
    value = whole(r, r.choice((16, 32, 64)))
    text = r.choice(('', ' ', '\t\r\n ')) + r.choice(('', '-', '+', '--')) + r.choice((str(value), str(value) + 'x9', '0' * 9 + str(value), 'x', '', '12 34'))
    data = text.encode() + b'\0'
    place = o.place(data)
    result = o.call(AT['atol'], place)
    low = o.call(AT['_atoi64'], place)
    return f'atol {text!r}', number(2) + block(data), [
        ('32 bits', result), ('64 bits', struct.pack('<II', low, o.uc.reg_read(x86.UC_X86_REG_EDX)))]


FUNCTIONS = ('sinh', 'cosh', 'tanh', 'exp', 'asin', 'acos', 'ceil', 'floor', 'fmod', 'pow')


@cases(120)
def mathematics(o, r, turn):
    """A function on 60 numbers, or pairs of numbers, and errno after each."""
    which = turn % len(FUNCTIONS)
    name, pairs = FUNCTIONS[which], []
    for i in range(60):
        x, y = libcmt_math.argument(r, 'crt_' + name), libcmt_math.argument(r, 'crt_' + name)
        if name in ('ceil', 'floor'):
            x = r.choice((x, r.uniform(-1e6, 1e6), r.randrange(-50, 50) + 0.5, float(r.getrandbits(60))))
        if name == 'pow' and i % 3 == 0:
            y = r.randrange(-40, 41) * r.choice((1.0, 1.0, 0.5))
        elif name == 'pow' and i % 3 == 1:
            x, y = abs(x), r.uniform(-300, 300)
        pairs.append((x, y))
    results, errors = [], []
    for x, y in pairs:
        o.write(ERRNO, bytes(4))
        o.call(AT[name], struct.pack('<dd', x, y)[:8 if which < 8 else 16])
        results.append(original.double_of(o.top()))
        errors.append(struct.unpack('<I', o.read(ERRNO, 4))[0])
    numbers = b''.join(struct.pack('<dd', *pair) for pair in pairs)
    return name, number(3) + number(which) + block(numbers), [
        ('numbers', struct.pack('<60d', *results)), ('errno', struct.pack('<60I', *errors))]


MASKS, USUAL_CONTROL = (1, 4, 8, 16, 32), 0x27f            # the bits of the control word that keep an error from being an exception: invalid, zero divide,
#                                                            overflow, underflow, inexact; and the word with which the console begins
# places in an _FPIEEE_RECORD: the two operands, the mark that says whether there is a second one, and the result
FIRST_OPERAND, SECOND_OPERAND, HAS_SECOND, RESULT = 0x10, 0x30, 0x40, 0x50


@cases(60)
def exceptions(o, r, turn):
    """The same functions in a program that wants an exception in place of a wrong result, for some kinds of errors. It gives each one another result. Only ceil
    and floor may raise one for a result that is merely inexact: the others are in assembly, and their C versions cannot know that, see math_exits.c. For the
    same reason what the coprocessor has noted (Status in the record) is not compared."""
    which = turn % len(FUNCTIONS)
    name, raised = FUNCTIONS[which], []
    first_control = control = USUAL_CONTROL & ~sum(r.sample(MASKS if name in ('ceil', 'floor') else MASKS[:-1], r.randrange(1, 4)))
    other = r.uniform(-9, 9)

    def raise_exception(a):
        """As in native/libcmt/program.cpp. The only argument of the exception is the address of the record."""
        record, = struct.unpack('<I', o.read(a(3), 4))
        numbers, cause, enabled = struct.unpack('<III', o.read(record, 12))
        has_second = o.read(record + HAS_SECOND, 1)[0] & 1
        values = [struct.unpack('<d', o.read(record + place, 8))[0] for place in (FIRST_OPERAND, SECOND_OPERAND, RESULT)]
        raised.append(struct.pack('<8I3d', a(0), a(1), a(2), numbers >> 5 & 0xfff, cause, enabled, has_second, 0, values[0], has_second and values[1],
                                  values[2] if values[2] == values[2] else math.nan))         # which NaN it is does not matter
        o.write(record + RESULT, struct.pack('<d', other))
    o.replace(AT['RaiseException'], raise_exception, pops=16)
    pairs = [(libcmt_math.argument(r, 'crt_' + name), libcmt_math.argument(r, 'crt_' + name)) for _ in range(30)]
    results, errors = [], []
    for x, y in pairs:
        o.write(ERRNO, bytes(4))
        o.call(AT[name], struct.pack('<dd', x, y)[:8 if which < 8 else 16], control=control)
        results.append(original.double_of(o.top()))
        errors.append(struct.unpack('<I', o.read(ERRNO, 4))[0])
        control = o.register('fpcw')
    message = [number(8), number(first_control), block(struct.pack('<d', other)), number(which), block(b''.join(struct.pack('<dd', *pair) for pair in pairs))]
    return name, b''.join(message), [
        ('results', struct.pack('<30d', *results)), ('errno', struct.pack('<30I', *errors)), ('raised', b''.join(raised)), ('control', control)]


# the string functions by their numbers in native/libcmt/program.cpp: the name, the size of a character, the arguments (a = the text, b = the other one,
# n = a number of characters, c = a character), and whether the result is a pointer into the text
STRINGS = (('strncmp', 1, 'abn', 0), ('strncpy', 1, 'abn', 1), ('strpbrk', 1, 'ab', 1), ('strrchr', 1, 'ac', 1), ('strspn', 1, 'ab', 0),
           ('_stricmp', 1, 'ab', 0),
           ('_strnicmp', 1, 'abn', 0), ('strstr', 1, 'ab', 1), ('tolower', 1, 'c', 0), ('toupper', 1, 'c', 0), ('wcscat', 2, 'ab', 1), ('wcschr', 2, 'ac', 1),
           ('wcscmp', 2, 'ab', 0), ('wcscpy', 2, 'ab', 1), ('_wcsicmp', 2, 'ab', 0), ('wcslen', 2, 'a', 0), ('wcsncat', 2, 'abn', 1), ('wcsncmp', 2, 'abn', 0),
           ('wcsncpy', 2, 'abn', 1), ('_wcsnicmp', 2, 'abn', 0), ('wcsstr', 2, 'ab', 1), ('towlower', 2, 'c', 0), ('iswspace', 2, 'c', 0),
           ('iswalnum', 2, 'c', 0))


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
    return f'{name} {text!r} {other!r} {count}', number(4) + number(which) + block(a) + block(b) + number(count), [
        ('result', result), ('text', o.read(places['a'], len(a)))]


@cases(50)
def products_divided(o, r, turn):
    """MulDiv: a product of two numbers, divided and rounded."""
    triples = [[whole(r) for _ in range(3)] for _ in range(40)]
    results = [o.call(AT['MulDiv'], *triple, pops=12) for triple in triples]
    return 'MulDiv', number(5) + block(b''.join(number(value) for triple in triples for value in triple)), [('results', b''.join(map(number, results)))]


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
    return f'{count} records of {width} bytes', number(6) + number(width) + block(records), [('records', o.read(place, len(records)) if records else b'')]


EXCEPTIONS = 0x3f                                          # all six, as the coprocessor has them in its control word and in its status word
# the bits of _control87, which are others, by their public names in float.h: exceptions that are not reported, rounding, precision, and how infinity counts
MCW_EM, MCW_RC, MCW_PC, MCW_IC = 0x8001f, 0x300, 0x30000, 0x40000


@cases(30)
def control_words(o, r, turn):
    """_control87 and _clearfp, which a game calls before and after its physics: how the coprocessor rounds, what it reports, and what it has noted."""
    changes, results = [], []
    for _ in range(20):
        # one of four ways to round, and a precision of 24, 53 or 64 bits; no exception may be reported, because that would stop the test
        word = r.randrange(4) << 10 | r.choice((0, 2, 3)) << 8 | EXCEPTIONS
        value = r.randrange(4) << 8 | r.randrange(3) << 16 | r.randrange(2) << 18 | MCW_EM                 # the same in the bits of _control87
        mask = r.choice((MCW_EM, MCW_EM | MCW_RC | MCW_PC | MCW_IC, MCW_RC, MCW_PC, 0, r.getrandbits(20)))
        changes += [word, value, mask]
        results += [o.call(AT['_control87'], value, mask, control=word), o.uc.reg_read(x86.UC_X86_REG_FPCW) & 0xffff]
    noted = [r.randrange(EXCEPTIONS + 1) for _ in range(10)]
    for status in noted:
        # fldenv, which gives the coprocessor this status word, and a jump to _clearfp, both as machine code. In front of the status word stands the usual
        # control word, and behind it the mark for registers that are all empty
        state = o.place(struct.pack('<7I', 0x37f, status, 0xffff, 0, 0, 0, 0))
        begin = o.place(b'\xd9\x25' + number(state) + b'\xb8' + number(AT['_clearfp']) + b'\xff\xe0')
        results += [o.call(begin), o.uc.reg_read(x86.UC_X86_REG_FPSW) & EXCEPTIONS]
    return f'{len(changes) // 3} control words', number(7) + block(b''.join(map(number, changes))) + block(b''.join(map(number, noted))), [
        ('result', value) for value in results]


TESTS = Calculations('libcmt', [printing, rare_printing, reading, rare_reading, whole_numbers, mathematics, exceptions, strings, products_divided, sorting,
                                control_words, values_of('libcmt')], {
    'numbers': doubles_near(1), 'results': doubles_near(1),
    # the mathematics needs numbers with more bits than a double has. This processor has none: its last places are wrong, and what is near the largest
    # double becomes infinite, with an error
    ('numbers', 'arm32-clang'): doubles_near(1000, 8.9e307), ('errno', 'arm32-clang'): cases_equal(0.7),
    # and with an exception for such an error the program has given another result
    ('results', 'arm32-clang'): cases_equal(0.4), ('raised', 'arm32-clang'): cases_equal(0.7), ('raised', 'arm64-clang'): cases_equal(0.9)})
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('scan_format.cpp', "width = width * 10 + (type - '0');", "width = width * 8 + (type - '0');",
     'a width with two digits is too small'),
    ('float_to_text.cpp', "\tif (count >= 0 && *digits >= '5')", "\tif (count >= 0 && *digits > '5')",
     'a number that ends in a 5 is not rounded up'),
    ('print_format.cpp', "\t\t\tcase '0': flags |= _format_zeros; break;", "\t\t\tcase '0': break;",
     'a number is filled up with spaces, not with zeros'),
    ('sort.cpp', 'middle = low + (size / 2) * width;', 'middle = low + (size / 3) * width;', 'another record divides a range'),
    ('sort.cpp', 'if (compare(p, largest) > 0)', 'if (compare(p, largest) >= 0)',
     'of records with equal numbers another one goes to the end'),
    ('wide_strings.cpp', '\t\tif (!*in_part)\n\t\t\treturn start;', '\t\tif (!*in_text)\n\t\t\treturn start;',
     'a word is only found at the end of a text'),
    ('print.cpp', 'const wchar_t *format, va_list arguments)\n{\n\treturn print_wide_into(buffer, count * sizeof(wchar_t), format, arguments);',
     'const wchar_t *format, va_list arguments)\n{\n\treturn print_wide_into(buffer, count, format, arguments);',
     'a text of wide characters from a list of arguments has only half of the room'),
    ('float_control.cpp', 'case _RC_UP: result |= k_x87_up; break;', 'case _RC_UP: result |= k_x87_down; break;',
     'the coprocessor rounds down where it was to round up'),
    ('math_errors.cpp', '\t\trecord->Cause.Overflow = 1;\n\t\tcode = STATUS_FLOAT_OVERFLOW;', '\t\trecord->Cause.Overflow = 1;\n\t\tcode = STATUS_FLOAT_UNDERFLOW;',
     'a program that wants an exception for a result that is too large gets that for one that is too small'),
    ('float_to_text.cpp', 'strcpy(out->digits, "1#IND");', 'strcpy(out->digits, "1#QNAN");', 'a number that is none is printed as another one of these'),
    ('scan_format.cpp', 'position--;\n\t\t\tput_back(skip_space(&position, stream), stream);', 'put_back(skip_space(&position, stream), stream);',
     'white space in a format counts as one character more'),
    ('libcmt/from_executable.cpp', 'g_format_table, 89,', 'g_format_table, 60,', 'the end of the table for printf is missing'),
    ('libcmt/from_executable.cpp', 'g_powers_of_ten, 87, 0x462a00', 'g_powers_of_ten, 87, 0x462a0c', 'each power of ten is the next one'),
    ('libcmt/from_executable.cpp', '"dt"', '"da"', 'the names of the mathematical functions are not read'),
    ('libcmt/variables.cpp', "c <= 'F' ? _UPPER | _HEX", "c <= 'G' ? _UPPER | _HEX", 'G counts as a digit with the base 16'),
]
