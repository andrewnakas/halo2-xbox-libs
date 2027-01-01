"""What the tests of the libraries share that calculate with floating point numbers, besides beside.py: the original with a thread of its own,
a hook for selected instructions on x86, and judges, which say how far a result may be off."""
import collections
import ctypes
import functools
import math
import os
import platform
import struct
import subprocess

import capstone
import unicorn

from beside import AT, BEHIND_FS, HERE, IMPORTS, MEMORY_OF_THE_GAME, ROOT, VARIABLES, Cases, Emulator, first_difference, original

ROUNDS_TO_FLOATS = 0x7f                                       # the control word of a coprocessor that rounds to 24 bits


# ---- the original

# Instructions that the emulator does not calculate exactly enough: sines, arcs, powers, logarithms, remainders and roots.
COPROCESSOR = ('f2xm1', 'fyl2x', 'fpatan', 'fsin', 'fcos', 'fprem', 'fsqrt')


@functools.lru_cache
def instructions():
    """Where the libraries have the instructions that the tests answer themselves: those of the coprocessor, and `rdtsc`, which reads the time stamp counter.
    A dictionary: the name -> the addresses."""
    found = collections.defaultdict(list)
    reader = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for address in sorted(set(AT.values())):
        if address in original.image.ROWS:
            for i in reader.disasm(original.image.rd(address, original.image.ROWS[address]['n']), address):
                if i.mnemonic in (*COPROCESSOR, 'rdtsc'):
                    found[i.mnemonic].append(i.address)
    return found


class _Hook(ctypes.Structure):
    """s_emulator in coprocessor_hook.c."""
    _fields_ = [(name, ctypes.c_void_p) for name in ('read_register', 'write_register', 'read_memory')] + [
        (name, ctypes.c_int) for name in ('status', 'control', 'tags', 'first_place', 'instruction_pointer')]


def coprocessor_hook():
    """Builds coprocessor_hook.c, unless that is done, and returns the loaded library and the function address. Several processes may do it at
    the same time: each writes a file of its own and moves it to its place."""
    path, source = os.path.join(ROOT, 'build', 'native', 'coprocessor_hook.so'), os.path.join(HERE, 'coprocessor_hook.c')
    if not os.path.exists(path) or os.path.getmtime(path) < os.path.getmtime(source):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        own = f'{path}.{os.getpid()}'
        subprocess.run([os.environ.get('CLANG', 'clang'), '-O1', '-fPIC', '-shared', source, '-o', own], check=True)
        os.replace(own, path)
    library = ctypes.CDLL(path)
    return library, ctypes.cast(library.coprocessor_hook, ctypes.c_void_p)


class Calculator(Emulator):
    """The original for libraries that calculate. A thread has its data, where the C library notes errors."""

    def __init__(self):
        super().__init__()
        self.kept = []
        self.use_the_coprocessor([place for name in COPROCESSOR for place in instructions()[name]])
        # fs:[28] is the kernel's record of the thread: it has no variables of its own, so the C library takes the place that is there for this case
        thread, data = original.THREAD + 0x200, original.THREAD + 0x400
        self.write(original.THREAD + BEHIND_FS['g_running_thread'], struct.pack('<I', thread))
        self.write(VARIABLES['g_early_thread_data'], struct.pack('<I', data))
        self.write(data + 0x14, struct.pack('<I', 1))         # random_seed
        self.write(data + 0x54, struct.pack('<I', VARIABLES['g_exception_actions']))     # exception_actions
        self.variables = self.read(self.first_variable, len(self.variables))
        self.replace(AT['malloc'], lambda a: self.allocate(a(0)))
        self.replace(MEMORY_OF_THE_GAME['XMemAlloc'], lambda a: self.allocate(a(0), clear=a(1) >> 30 & 1), pops=8)
        self.replace(MEMORY_OF_THE_GAME['XMemFree'], lambda a: 0, pops=8)

    def use_the_coprocessor(self, places):
        """Has the coprocessor of this computer do the instructions at these addresses. On another processor than an x86 the emulator does them, and
        some results have other last bits."""
        if platform.machine().lower() not in ('x86_64', 'amd64', 'i686'):
            return
        emulator, number = unicorn.unicorn_py3.unicorn.uclib, unicorn.x86_const
        functions = (ctypes.cast(getattr(emulator, name), ctypes.c_void_p).value for name in ('uc_reg_read', 'uc_reg_write', 'uc_mem_read'))
        library, hook = coprocessor_hook()
        record = _Hook(*functions, number.UC_X86_REG_FPSW, number.UC_X86_REG_FPCW, number.UC_X86_REG_FPTAG, number.UC_X86_REG_FP0,
                       number.UC_X86_REG_EIP)
        self.kept.append((library, record))            # the emulator has their addresses as long as it is there
        for place in places:
            handle = ctypes.c_size_t()
            status = emulator.uc_hook_add(self.uc._uch, ctypes.byref(handle), unicorn.UC_HOOK_CODE, hook, ctypes.byref(record),
                                          ctypes.c_uint64(place), ctypes.c_uint64(place))
            if status:
                raise unicorn.UcError(status)

    def answer_import(self, name, function, pops):
        """Has a Python function answer the calls of a function of the kernel."""
        self.write(IMPORTS[name], struct.pack('<I', self.callback(function, pops)))


class Calculations(Cases):
    """The tests of a library that calculates."""

    def __init__(self, library, groups, judges=(), alone=False, emulator=Calculator):
        super().__init__(library, groups, judges, alone, emulator)

    def round_to_floats(self, pool, parts):
        """Compares the original with itself, the second time with a coprocessor that rounds to the 24 bits of a float instead of 53. Where that changes
        a result, a native library may differ, too. Yields for each group its name, how many pairs were compared, and what differs, in words."""
        self.emulator.prepare()
        waiting = {group: (self.ask_original(pool, group), self.ask_original(pool, group, control=ROUNDS_TO_FLOATS)) for group in parts}
        for group, both in waiting.items():
            usual, rounded = ([case.result() for case in cases] for cases in both)
            if len(usual) != len(rounded):
                yield group, 0, f'{len(usual)} cases at 53 bits, {len(rounded)} at 24 bits'
                continue
            found, answers, errors = [], [], []
            for one, other in zip(usual, rounded):
                if isinstance(one, str) or isinstance(other, str):
                    errors.append(one if isinstance(one, str) else other)
                    continue
                found.append(one)
                answers.append([value for _, value in other[2]])
            said = self.weigh('', found, answers)[1]
            if errors:
                said = f'{len(errors)} cases failed, first error: {errors[0]}\n{said}'
            yield group, len(found), said or 'equal'


# ---- judges: see Cases in beside.py

def cases_equal(share):
    """An encoder decides between two ways that are nearly equal; if a sum has another last bit it may take the other one, and all that follows is
    different. So the cases are short, and at least this share of them must be equal in every byte."""
    def judge(pairs):
        equal = sum(a == b for _, a, b in pairs)
        said = f'{equal} of {len(pairs)} cases equal'
        if equal < len(pairs):
            name, a, b = next(p for p in pairs if p[1] != p[2])
            said += f'; the first other one: {name}, {first_difference(a, b)}'
        return equal >= share * len(pairs), said
    return judge


def samples_near(steps, share):
    """Samples of 16 bits: at most this share of them may be off by more than so many steps."""
    def judge(pairs):
        count = far = most = 0
        for name, a, b in pairs:
            if len(a) != len(b):
                return False, f'{name}: {first_difference(a, b)}'
            n = len(a) // 2
            count += n
            if a != b:
                off = [abs(x - y) for x, y in zip(struct.unpack(f'<{n}h', a), struct.unpack(f'<{n}h', b))]
                far += sum(x > steps for x in off)
                most = max(most, *off)
        return far <= share * count, f'{far} of {count} samples off by more than {steps} of 65536 steps, the most by {most}'
    return judge


def floats_near(limit):
    """Allow this fraction of the largest absolute value in the original, looking up to 16 places to either side."""
    def judge(pairs):
        worst, where = 0.0, ''
        for name, a, b in pairs:
            if len(a) != len(b):
                return False, f'{name}: {first_difference(a, b)}'
            if a != b:
                n = len(a) // 4
                x, y = struct.unpack(f'<{n}f', a), struct.unpack(f'<{n}f', b)
                for i in range(n):
                    if x[i] != y[i] and not (x[i] != x[i] and y[i] != y[i]):
                        largest = max(abs(v) for v in x[max(0, i - 16):i + 17])
                        off = abs(x[i] - y[i]) / largest if largest else math.inf
                        if not off <= worst:
                            worst, where = off, f' ({name}, number {i}: {x[i]!r} and {y[i]!r})'
        return worst <= limit, f'off by {worst:.1g} of the largest number near it at most{where}'
    return judge


def words_near(limit):
    """Compare four-byte words as floats. Two NaNs or two zeros match. Allow this relative error only for two floats of usual size."""
    def judge(pairs):
        worst = 0.0
        for name, a, b in pairs:
            if len(a) != len(b):
                return False, f'{name}: {first_difference(a, b)}'
            for x, y in zip(struct.unpack(f'<{len(a) // 4}f', a), struct.unpack(f'<{len(b) // 4}f', b)):
                if x != y and not (x != x and y != y):
                    usual = 1e-20 < abs(x) < 1e20 and 1e-20 < abs(y) < 1e20
                    if not usual or abs(x - y) > limit * abs(x):
                        return False, f'{name}: {first_difference(a, b)}'
                    worst = max(worst, abs(x - y) / abs(x))
        return True, f'off by {worst:.1g} at most'
    return judge


def off_by_one(share):
    """Whole numbers that a function has rounded: at most this share of them may be one more or one less."""
    def judge(pairs):
        other = [(name, a, b) for name, a, b in pairs if a != b]
        far = [one for one in other if (one[1] - one[2]) & 0xffffffff not in (1, 0xffffffff)]
        said = f'{len(other)} of {len(pairs)} numbers are one more or less'
        if far:
            said = f'{far[0][0]}: {first_difference(*far[0][1:])}'
        return not far and len(other) <= share * len(pairs), said
    return judge


def doubles_near(limit, largest=float('inf')):
    """Doubles: they may be this many steps of their last place apart. Any two NaNs count as equal, 0 and -0 do not. Above `largest` a result may be
    infinite."""
    def judge(pairs):
        count = other = most = 0
        where = ''
        for name, a, b in pairs:
            if len(a) != len(b):
                return False, f'{name}: {first_difference(a, b)}'
            n = len(a) // 8
            count += n
            numbers = zip(struct.unpack(f'<{n}d', a), struct.unpack(f'<{n}d', b), struct.unpack(f'<{n}q', a), struct.unpack(f'<{n}q', b))
            for x, y, i, j in numbers:
                if i == j or x != x and y != y or abs(x) > largest and x == x and abs(y) == float('inf') and (x < 0) == (y < 0):
                    continue
                other += 1
                steps = abs(i - j) if (i < 0) == (j < 0) else 1 << 63
                if steps > most:
                    most, where = steps, f' ({name}: {x!r} and {y!r})'
        return most <= limit, f'{other} of {count} numbers differ, by {most} in the last place at most{where}'
    return judge
