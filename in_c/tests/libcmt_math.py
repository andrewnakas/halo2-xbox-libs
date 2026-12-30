"""The mathematical functions of the C runtime."""
import ctypes
import itertools
import math
import struct
from ctypes import Structure, c_double, c_int, c_int64

from compare import Different, generator, note, parts, same, ulps
from original import double_of

LIBRARY = 'libcmt'
TABLES = {'g_skip_math_errors': 4}
MATH_ERROR = 0x3293f0        # _87except
REMARK = 'in the last place of a double'

# C function -> the entry of the original with the arguments on the stack, and the one with them in the coprocessor
FUNCTIONS = {
    'crt_sinh': (0x372d14, 0x372d2c), 'crt_cosh': (0x372d1e, 0x372d36), 'crt_tanh': (0x372d25, 0x372d3d), 'crt_exp': (0x372ff8, 0x372ffc),
    'crt_asin': (0x373028, 0x373014), 'crt_acos': (0x322bec, 0x322bd8), 'crt_fmod': (0x373b60, 0x373b6a), 'crt_pow': (0x372d44, 0x372d48)}
# The functions of the original that are a part of these. The test notes that each of them ran.
PARTS = {
    'crt_sinh': (0x3732d0, 0x373378, 0x3733bb, 0x37379a, 0x37374c, 0x37377b, 0x327f27, 0x327d64, 0x3735dd, 0x37340a, 0x37348f, 0x373610),
    'crt_cosh': (0x373365, 0x3733a9), 'crt_tanh': (0x37336a, 0x327e76), 'crt_exp': (0x37378d,),
    'crt_fmod': (0x373b74, 0x327dcb, 0x373447, 0x3733cc, 0x327ea1, 0x327ecb, 0x327f0a, 0x327e68),
    'crt_asin': (0x327fb0,), 'crt_pow': (0x372d63, 0x327f84, 0x327f30, 0x328059)}


class Report(Structure):
    _fields_ = [('count', c_int), ('operation', c_int), ('error', c_int), ('x', c_double), ('y', c_double), ('result', c_double)]


def bits(x):
    return struct.unpack('<Q', struct.pack('<d', x))[0]


def of_bits(n):
    return struct.unpack('<d', struct.pack('<Q', n))[0]


def signaling(sign=0):
    return of_bits(sign << 63 | 0x7ff0000000000123)


SPECIAL = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 2.0, -2.0, 3.0, -3.0, math.inf, -math.inf, math.nan, 5e-324, -5e-324, 1e-310, 2.2250738585072014e-308,
           1.7976931348623157e308, -1.7976931348623157e308, 709.782712893384, 710.5, -745.2, -708.5, 19.06154747, -19.1, 22000.0, -22713.0, 23000.0,
           math.nextafter(1.0, 0.0), math.nextafter(1.0, 2.0), 1e300, -1e300, 0.1, -0.1, 1e-20]


# The ends of the range, whole numbers and NaNs of both kinds: each function gets all of them, and one with two arguments each with each.
ENDS = [*(sign * x for x in (0.0, 0.5, 1.0, 2.0, 3.0, 5e-324, 2.2250738585072014e-308, 1.7976931348623157e308, 2.0 ** 52 + 1, math.inf)
          for sign in (1.0, -1.0)), of_bits(0x7ff8000000000000), of_bits(0xfff8000000000000), signaling(), signaling(1)]

# Powers whose result is the smallest or the largest normal number or lies near it, also after the exponent was moved for a report, and some far
# outside.
EXACT_POWERS = [(2.0, -1022.0), (-2.0, -1023.0), (2.0, -1074.0), (2.0, -1075.0), (2.0, 1023.0), (2.0, 1024.0), (-2.0, 1025.0), (2.0, -2558.0),
                (2.0, -2559.0), (0.5, 1022.0), (0.5, 2558.0), (1.7976931348623157e308, 1.0), (2.0, 2559.0), (2.0, 2560.0), (4.0, 0.5), (2.0, 40000.0),
                (2.0, -40000.0), (0.5, 32768.0)]


def argument(r, name):
    kind = r.random()
    if kind < 0.25:
        return r.choice(SPECIAL)
    if name in ('crt_asin', 'crt_acos'):
        return r.uniform(-1.05, 1.05) if kind < 0.8 else r.choice((-1, 1)) * (1 - 2.0 ** -r.randint(1, 53))
    if name == 'crt_fmod':
        return r.choice((-1, 1)) * math.ldexp(r.random() + 1, r.randint(-80, 80) if kind < 0.8 else r.randint(-1070, 1020))
    if kind < 0.6:
        return r.uniform(-30, 30)
    if kind < 0.8:
        return r.uniform(-760, 760)
    return r.choice((-1, 1)) * math.ldexp(r.random() + 1, r.randint(-60, 12))


def close(address, name, theirs, ours, what, limit=1):
    """Two doubles: any two NaNs are equal, 0 and -0 are not, and others may differ by `limit` in their last place."""
    if math.isnan(theirs) and math.isnan(ours):
        note(address, name)
        return
    distance = ulps(theirs, ours) if bits(theirs) != bits(ours) else 0
    if bits(theirs) != bits(ours) and (distance > limit or distance == 0):
        raise Different(f'{name} ({address:06x}) {what}: {theirs!r} in the original, {ours!r} in C')
    note(address, name, 1, distance, REMARK if distance else '')


def function(o, c, name):
    """One function by both entries: the result, and which error it reports. The arguments in the report are compared for the entry with arguments on
    the stack; the other one leaves them out (math_finite.asm)."""
    r = generator(name)
    exact = o.use_host_coprocessor(0x322b00, 0x373c00)
    seen = o.watch(0x322b00, 0x373c00)
    limit = 1 if exact else 2000
    report = c.variable('g_report', Report)
    reports = []

    def math_error(argument_):
        kind, _, x, y, result = struct.unpack('<iIddd', o.read(argument_(1), 32))
        reports.append((argument_(0), kind, x, y, result))
        return 0
    o.replace(MATH_ERROR, math_error)
    skip_flag = c.variable('g_skip_math_errors', c_int)
    on_stack, in_registers = FUNCTIONS[name]
    two = name in ('crt_fmod', 'crt_pow')
    f = c.function(name, c_double, *[c_double] * (1 + two))
    first = list(itertools.product(ENDS, repeat=1 + two)) + (EXACT_POWERS if name == 'crt_pow' else [])
    for case in range(-len(first), 3000 if two else 2500):
        x = argument(r, name) if case % 40 else signaling(case // 40 % 2)
        y = argument(r, name) if case % 37 else signaling()
        if name == 'crt_pow' and case % 3 == 0:
            y = float(r.randint(-40, 40)) * r.choice((1, 1, 0.5))
        elif name == 'crt_pow' and case % 3 == 1:
            x, y = abs(x), r.uniform(-300, 300)
        skip = case % 11 == 0
        skip_flag.value = skip
        o.write(0x480cd4, struct.pack('<i', skip))
        arguments = first[case] if case < 0 else (x, y) if two else (x,)
        what = f'{name}{arguments!r}'
        report.count = 0
        ours = f(*arguments)
        for entry in (on_stack, in_registers):
            address = 0x372ff8 if entry == 0x372ffc else entry      # exp has both entries in one function
            reports.clear()
            if entry == on_stack:
                o.call(entry, struct.pack(f'<{len(arguments)}d', *arguments))
            else:
                if any(math.isnan(a) for a in arguments):
                    continue            # loading a signaling NaN makes it a quiet one
                o.call(entry, coprocessor=arguments)
            theirs = double_of(o.top())
            close(address, name, theirs, ours, what, limit)
            same(address, name, len(reports), report.count, what + ': the number of reports')
            if reports:
                operation, kind, their_x, their_y, result = reports[-1]
                same(address, name, (operation, kind), (report.operation, report.error), what + ': the report')
                # Two steps for a power: the larger its exponent, the fewer digits are left for the rest, and in a report it can be above 1024.
                close(address, name, result, report.result, what + ': the result in the report', max(limit, 2) if name == 'crt_pow' else limit)
                if entry == on_stack:
                    same_numbers(address, name, (their_x, their_y) if two else (their_x,), (report.x, report.y) if two else (report.x,), what)
    skip_flag.value = 0
    o.write(0x480cd4, bytes(4))
    parts(seen, {name: PARTS.get(name, ())})


def same_numbers(address, name, theirs, ours, what):
    if any(bits(a) != bits(b) and not (math.isnan(a) and math.isnan(b)) for a, b in zip(theirs, ours)):
        raise Different(f'{name} ({address:06x}) {what}: the report has {theirs} in the original, {ours} in C')


FRAME = 0x30080000           # the ebp of a dispatcher
OUTCOME = FRAME - 0x90       # where the code for a class of arguments notes an error
NEGATIVE = 4                 # the sign of an argument, in cl and ch
CONTROL_64_BITS = 0x133f


def fragments(o, c):
    """The code for log, log10 and a pow by way of the dispatcher, which the program does not reach; and the two that ask whether a number is a
    whole one, odd or even."""
    r = generator('fragments')
    limit = 1 if o.use_host_coprocessor(0x322b00, 0x373c00) else 2000
    report = c.variable('g_report', Report)
    error = c_int()

    def run(address, *numbers):
        """Calls the code for a class of arguments: the result, and the error that it notes."""
        o.write(OUTCOME, bytes(1))
        signs = [NEGATIVE if math.copysign(1.0, x) < 0 else 0 for x in numbers]
        o.call(address, registers={'ebp': FRAME, 'ecx': signs[-1] | signs[0] << 8, 'edx': 0}, coprocessor=numbers, control=CONTROL_64_BITS)
        return double_of(o.top()), o.read(OUTCOME, 1)[0]
    log, log10 = (c.function(n, c_double, c_double, ctypes.POINTER(c_int)) for n in ('math_log', 'math_log10'))
    pow_ = c.function('crt_pow', c_double, c_double, c_double)
    kind_of = c.function('integer_kind_of', c_int, c_double)

    for case in range(3000):
        x = r.choice((-1, 1, 1, 1)) * math.ldexp(1 + r.random(), r.choice((r.randint(-3, 3), r.randint(-1022, 1023))))
        # inside of log_of_infinity: the entry for log10 and the one for log
        for address, inside, name, f in ((0x3736c6, 0x3736c6, 'math_log', log), (0x3736f0, 0x3736f9, 'math_log', log),
                                         (0x3736f0, 0x3736f5, 'math_log10', log10)):
            theirs, noted = run(inside, x)
            close(address, name, theirs, f(x, ctypes.byref(error)), repr(x), limit)
            same(address, name, noted, error.value, f'{x!r}: the error')
    for x, address in ((math.inf, 0x3736f0), (-math.inf, 0x3736f0), (0.0, 0x3736e0), (-0.0, 0x3736e0)):
        theirs, noted = run(address, x)
        close(address, 'math_log', theirs, log(x, ctypes.byref(error)), repr(x))
        same(address, 'math_log', noted, error.value, f'{x!r}: the error')

    for case in range(4000):
        x, y = r.uniform(-9, 9), float(r.randint(-60, 60)) * r.choice((1, 1, 1, 0.5)) or 1.0
        theirs, noted = run(0x37364c, x, y)
        report.count = report.error = 0
        ours = pow_(x, y)
        if abs(ours) > 2.3e-308 or math.isnan(ours):
            close(0x37364c, 'crt_pow', theirs, ours, f'{x!r}, {y!r}', limit)
            same(0x37364c, 'crt_pow', noted == 1, report.error == 1, f'{x!r}, {y!r}: a domain error')
        x = r.choice((x, 1.0, -1.0, 0.0, math.inf, -math.inf))
        y = r.choice((math.inf, -math.inf)) if math.isfinite(x) else r.choice((y, 0.0, math.inf, -math.inf))
        theirs, noted = run(0x373811, x, y)
        report.error = 0
        close(0x373811, 'crt_pow', theirs, pow_(x, y), f'{x!r}, {y!r}')
        same(0x373811, 'crt_pow', noted, report.error, f'{x!r}, {y!r}: the error')
        y = -abs(r.choice((r.uniform(0.1, 9), float(r.randint(1, 9)))))
        theirs, noted = run(0x3736b4, 0.0, y)
        close(0x3736b4, 'crt_pow', theirs, pow_(0.0, y), f'0, {y!r}')
        same(0x3736b4, 'crt_pow', noted, report.error, f'0, {y!r}: the error')

        x = r.choice((float(r.randint(-9, 9)), r.uniform(-9, 9), r.randint(-9, 9) + 0.5, float(r.getrandbits(62)), 2.0 ** 52 + 1, 2.0 ** 53 + 2))
        o.call(0x3737dd, coprocessor=(x,))
        same(0x3737dd, 'integer_kind_of', o.register('eax'), kind_of(x), repr(x))
        o.call(0x372f31, coprocessor=(x,), registers={})
        same(0x372f31, 'integer_kind_of', o.register('ecx') & 0xff, kind_of(x), repr(x))


def whole_numbers(o, c):
    """The conversion to a whole number, for numbers of 80 bits: first the last ones below 2^62, 2^63 and 2^64 and these themselves, then others."""
    r = generator('ftol2')
    f = c.function('ftol2_of', c_int64, ctypes.c_uint64, ctypes.c_uint)
    ends = [struct.pack('<QH', mantissa, 16383 + exponent | sign << 15) for exponent in (61, 62, 63) for sign in (0, 1)
            for mantissa in ((1 << 64) - 1, (1 << 64) - 2, (1 << 64) - 3, 1 << 63, (1 << 63) + 1)]
    for case in range(-len(ends), 20000):
        exponent = 16383 + r.choice((r.randint(-5, 66), r.randint(60, 64), r.randint(-3, 3)))
        mantissa = 1 << 63 | r.choice((r.getrandbits(63), r.getrandbits(63) & -1 << r.randint(0, 63), 0, (1 << 63) - 1))
        value = struct.pack('<QH', mantissa, exponent | r.getrandbits(1) << 15)
        if case < 0:
            value = ends[case]
        elif case % 50 == 0:
            value = r.choice((bytes(10), bytes(9) + b'\x80', bytes(7) + b'\x80\xff\x7f', bytes(7) + b'\x80\xff\xff', bytes(7) + b'\xc0\xff\x7f'))
        o.call(0x322b0c, coprocessor=(value,))
        theirs = struct.unpack('<q', struct.pack('<II', o.register('eax'), o.register('edx')))[0]
        same(0x322b0c, 'crt_ftol2', theirs, f(*struct.unpack('<QH', value)), value[::-1].hex())


# Functions without a C version, and why.
NOTES = 'leaves a result on the stack of the coprocessor and notes a domain error, in C math_domain_error'
WITHOUT = {0x327e57: NOTES, 0x327e61: NOTES, 0x327e6f: 'the result 1, in crt_cosh, crt_exp and crt_tanh',
           0x327f99: 'sets the control word of the coprocessor', 0x327fc9: 'loads an argument, in C a parameter',
           0x32800c: 'tests an argument, in C isnan and isinf', 0x328022: 'restores the control word of the coprocessor',
           0x32802f: 'restores the control word of the coprocessor'}


def group_of(name):
    def group(o, c):
        function(o, c, name)
    group.__name__ = name
    return group


globals().update({name: group_of(name) for name in FUNCTIONS})        # a group for each, so that they can run side by side
GROUPS = [*(globals()[name] for name in FUNCTIONS), fragments, whole_numbers]
