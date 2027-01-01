"""What all tests share: made-up inputs, memory for the C versions, the comparison of results, and the list of what was found."""
import ctypes
import math
import random
import struct
import weakref


class Different(Exception):
    pass


BUFFERS = weakref.WeakValueDictionary()      # address -> the memory that memory_of() has made there, as long as a test holds it


def memory_of(data):
    """Memory for a C version, with these bytes in it."""
    memory = (ctypes.c_ubyte * len(data)).from_buffer_copy(data)
    BUFFERS[ctypes.addressof(memory)] = memory
    return memory


def memory_at(data, at=0):
    """The same, `at` bytes behind a multiple of 64, as Original.place() has it: for functions whose result depends on the address. Returns the memory
    and the address of the bytes in it."""
    memory = memory_of(bytes(len(data) + 64 + at))
    start = -ctypes.addressof(memory) % 64 + at
    ctypes.memmove(ctypes.addressof(memory) + start, bytes(data), len(data))
    return memory, ctypes.addressof(memory) + start


FOUND = {}      # address -> [name, number of comparisons, largest difference, its unit or a remark]


def note(address, name, count=1, difference=0.0, unit=''):
    """Records a comparison of the original at `address` that went well. unit: of the difference; without one a remark on what counts as
    equal."""
    entry = FOUND.setdefault(address, [name, 0, 0.0, ''])
    entry[1] += count
    if difference > entry[2]:
        entry[2] = difference
    entry[3] = unit or entry[3]


PART = 'compared as a part of it'


def parts(seen, wanted):
    """Records functions of the original that have no comparison of their own because they are a part of another one: `wanted` has them by the C
    function that does their work. Each of them must have run."""
    for name, addresses in wanted.items():
        for address in addresses:
            if address not in seen:
                raise Different(f'{address:06x} should be a part of {name}, but it did not run')
            FOUND.setdefault(address, [name, 0, 0.0, PART])


def same(address, name, original, ported, what=''):
    """Compare by Python equality. For byte strings show bytes around the first difference."""
    if original != ported:
        a, b = original, ported
        if isinstance(a, (bytes, bytearray)):
            k = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
            a, b = f'{bytes(a[k & ~3:(k & ~3) + 16]).hex(" ", 4)} at byte {k & ~3} of {len(a)}', bytes(b[k & ~3:(k & ~3) + 16]).hex(' ', 4)
        raise Different(f'{name} ({address:06x}) {what}: the original gives {a}, the C version {b}')
    note(address, name)


def same_floats(address, name, original, ported, what=''):
    """As `same`, but any two values that are not a number count as equal: which of its operands an instruction passes on is no part of C."""
    if original != ported:
        n = len(original) // 4
        for i, (a, b) in enumerate(zip(struct.unpack(f'<{n}I', original), struct.unpack(f'<{n}I', ported))):
            if a != b and not (a & 0x7fffffff > 0x7f800000 and b & 0x7fffffff > 0x7f800000):
                fa, fb = struct.unpack('<2f', struct.pack('<2I', a, b))
                raise Different(f'{name} ({address:06x}) {what}: number {i} is {fa!r} ({a:08x}) in the original, {fb!r} ({b:08x}) in C')
    note(address, name)


def near(address, name, original, ported, scale, limit, what='', unit='of the largest number'):
    """The two lists of numbers may differ by `limit` times `scale`."""
    worst = 0.0
    for i, (a, b) in enumerate(zip(original, ported)):
        if a == b or (math.isnan(a) and math.isnan(b)):
            continue
        d = abs(a - b) / scale if scale else math.inf
        if not d <= limit:
            raise Different(f'{name} ({address:06x}) {what}: number {i} is {a!r} in the original, {b!r} in C')
        worst = max(worst, d)
    note(address, name, 1, worst, unit if worst else '')


def ulps(a, b):
    """How many steps from one double to the next lead from a to b."""
    def place(x):
        i = struct.unpack('<q', struct.pack('<d', x))[0]
        return i if i >= 0 else -(i & 0x7fffffffffffffff)
    return abs(place(a) - place(b))


SPECIAL = [0.0, -0.0, 1.0, -1.0, 1.1754944e-38, -1.1754944e-38, 1e-45, -1e-45, 3.4028235e38, -3.4028235e38, math.inf, -math.inf, math.nan]


def floats(r, n, kind='sound'):
    """n floats as bytes. sound: floats in the signed 16-bit range; wide: of either sign, from 2^-60 up to 2^61; small: from -1 to 1; zeros: only 0, -0, 1 and -1;
    edge: many of the smallest and largest numbers, infinities and NaN."""
    if kind == 'sound':
        values = [r.uniform(-32768.0, 32767.0) for _ in range(n)]
    elif kind == 'wide':
        values = [r.choice((-1, 1)) * math.ldexp(1 + r.random(), r.randint(-60, 60)) for _ in range(n)]
    elif kind == 'small':
        values = [r.uniform(-1.0, 1.0) for _ in range(n)]
    elif kind == 'zeros':
        values = [r.choice((0.0, -0.0, 1.0, -1.0)) for _ in range(n)]
    else:
        values = [r.choice(SPECIAL) if r.random() < 0.3 else r.uniform(-100.0, 100.0) for _ in range(n)]
    return struct.pack(f'<{n}f', *values)


def cancelling(r, n, stride=1):
    """Two vectors of n floats from -1 to 1 but for up to two pairs of places, `stride` or a multiple of it apart, whose products are 2^70 and -2^70: what
    is added to one of them before the other one comes is lost, so the order of the additions shows in the sum."""
    a, b = ([r.uniform(-1.0, 1.0) for _ in range(n)] for _ in range(2))
    places = list(range(r.randrange(stride), n, stride))
    r.shuffle(places)
    for k, place in enumerate(places[:4 if len(places) >= 4 else len(places) // 2 * 2]):
        a[place], b[place] = 2.0 ** 35, 2.0 ** 35 * (-1) ** k
    return struct.pack(f'<{n}f', *a), struct.pack(f'<{n}f', *b)


KINDS = ('sound', 'wide', 'small', 'zeros', 'edge')


def unpack(data):
    return struct.unpack(f'<{len(data) // 4}f', data)


def generator(name):
    """Made-up numbers, the same ones in every run."""
    return random.Random(name)
