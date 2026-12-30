"""Tests of a library that only computes: the original in an emulator and the native program get the same made-up input, and what comes out of both is
compared.

A test has groups of cases. A group is a function that makes one of its cases; the head `@cases(24)` says how many there are:

    @cases(24)
    def packing(o, r, turn): ... return name, message, answer

It gets an Emulator whose memory is free, random numbers that belong to this case, and the number of the case. So the cases do not depend on each
other, and run side by side. `message` is what the program reads (message.h). `answer` is what the original has done, as a list of (what it is, value):
a whole number, or bytes. The program has to write the same values in the same order.

At the end of a test stands TESTS = Cases(name of the library, its groups), which native/run_tests.py runs, and FAULTS for its --faults."""
import collections
import importlib
import os
import random
import re
import struct
import subprocess
import sys
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'in_c', 'tests'))
import original  # noqa: E402  (in_c/tests/original.py)
import ported  # noqa: E402  (in_c/tests/ported.py)
import unicorn  # noqa: E402

CALLBACKS = original.RETURN + 0x100         # addresses of functions that only the test has; each takes 16 bytes
TIME_LIMIT = 100                            # seconds for a run of a native program


def addresses(first='', only=''):
    """The functions of the original by name, from docs/words. first: the library that counts where two have a function with one name; only: the one library
    whose functions are wanted. Methods stand there without their class."""
    found, folder = {}, os.path.join(ROOT, 'docs', 'words')
    for file in sorted(os.listdir(folder), key=lambda name: (name != first + '.txt', name)):
        if file.startswith(only) and file.endswith('.txt') and file != 'public_names.txt':
            for address, name in re.findall(r'^([0-9a-f]{6}) (\S+) \|', open(os.path.join(folder, file), encoding='utf-8').read(), re.M):
                found.setdefault(name, int(address, 16))
    return found


AT = addresses()
VARIABLES = ported.addresses()               # global variables by name, from config/globals.csv
# the functions and variables of the kernel by name: where the executable has the address of each
IMPORTS = {name.lstrip('@').split('@')[0]: place for place, name in original.image.IMPORTS.items()}
# what the libraries read by themselves in the record of the processor, to which fs points: its distance from the beginning
BEHIND_FS = {'g_interrupt_level': 0x24, 'g_running_thread': 0x28, 'g_in_deferred_call': 0x58}
MEMORY_OF_THE_GAME = {'XMemAlloc': 0x12280, 'XMemFree': 0x122c0}      # functions of the game from which the libraries take their memory


# ---- what a test is made of

def cases(count):
    def mark(group):
        group.count = count
        return group
    return mark


def number(value):
    return struct.pack('<I', value & 0xffffffff)


def block(data):
    return number(len(data)) + bytes(data)


class Emulator(original.Original):
    """The original, whose functions for memory are answered here: fresh memory is full of the byte cd, or of 0 where the function promises that. Each
    case finds the variables as they are when the game starts, and each group of cases gets an emulator of its own."""
    variables = b''                               # what is in the sections with the variables, from the address `first_variable` on

    def __init__(self):
        super().__init__()
        self.replace(AT['calloc'], lambda a: self.allocate(a(0) * a(1), clear=True))
        self.replace(AT['free'], lambda a: 0)
        sections = {name: (address, address + size) for name, address, size, _, _ in original.image.SECS}
        self.first_variable = sections['.data'][0]
        self.variables = self.read(self.first_variable, sections['BINKDATA'][1] - self.first_variable)
        # nothing may change the code and the constants, which come before the variables
        self.uc.mem_protect(original.IMAGE_FIRST, self.first_variable // 0x1000 * 0x1000 - original.IMAGE_FIRST, unicorn.UC_PROT_READ | unicorn.UC_PROT_EXEC)

    def forget(self):
        """Frees all memory and the addresses of callback(), and puts the variables back."""
        super().forget()
        self.callbacks = 0
        if self.variables:
            self.write(self.first_variable, self.variables)

    def allocate(self, size, clear=False):
        """Gives out memory. Nothing is ever taken back before forget()."""
        return self.place((b'\0' if clear else b'\xcd') * size, align=16) if size else self.place(b'\0', align=16)

    def callback(self, function, pops):
        """Has a Python function answer calls of the original. Returns the address to give it, see Original.replace."""
        address = CALLBACKS + 16 * self.callbacks
        self.callbacks += 1
        self.replace(address, function, pops)
        return address


# ---- the comparison

EMULATORS = {}


def original_case(library, group, turn):
    """What the original does in one case, in one of several processes that run at the same time. A process keeps its emulator for the cases of a group."""
    tests = importlib.import_module('test_' + library).TESTS
    if (library, group) not in EMULATORS:
        EMULATORS.clear()
        EMULATORS[library, group] = Emulator()
    emulator = EMULATORS[library, group]
    try:
        emulator.forget()
        return tests.groups[group](emulator, random.Random(f'native {group} {turn}'), turn)
    except Exception:
        return traceback.format_exc()


def answers(command, messages, forms):
    """Runs a program, given as a command, on all messages and takes its answers apart. forms: for each message the list of (what, value) of the original,
    which says what comes: a number or a block. A program that stops too early gives only the answers up to there."""
    try:
        done = subprocess.run(command, input=b''.join(messages), capture_output=True, timeout=TIME_LIMIT)
    except subprocess.TimeoutExpired:
        return [], f'it was not done after {TIME_LIMIT} seconds'
    found, data, at = [], done.stdout, 0
    for form in forms:
        values = []
        for what, value in form:
            if at + 4 > len(data):
                said = done.stderr.decode(errors='replace').strip().splitlines()
                return found, f'it ended with {done.returncode} in case {len(found)}: {" / ".join(said[:12]) or "no message"}'
            size = struct.unpack_from('<I', data, at)[0]
            at += 4
            if isinstance(value, int):
                values.append(size)
            else:
                values.append(data[at:at + size])
                at += size
        found.append(values)
    if at != len(data):
        return found, f'it wrote {len(data) - at} bytes more than the original has given'
    return found, ''


def first_difference(theirs, ours):
    """Where two results differ, in words."""
    if isinstance(theirs, int):
        return f'the original gives {theirs:#x}, the native library {ours:#x}'
    if len(theirs) != len(ours):
        return f'the original gives {len(theirs)} bytes, the native library {len(ours)}'
    at = next(i for i in range(len(theirs)) if theirs[i] != ours[i])
    count = sum(a != b for a, b in zip(theirs, ours))
    return (f'{count} of {len(theirs)} bytes differ, the first is byte {at}: {theirs[at:at + 8].hex(" ")} in the original, '
            f'{ours[at:at + 8].hex(" ")} in the native library')


def compared(found, program, runner):
    """Runs a program on all cases of a group. Returns whether its results are those of the original, and what is to say about them."""
    ours, stopped = answers([*runner, program], [message for _, message, _ in found], [answer for _, _, answer in found])
    pairs, said = collections.defaultdict(list), [stopped] if stopped else []
    for (case, _, theirs), values in zip(found, ours):
        for (what, value), mine in zip(theirs, values):
            pairs[what].append((case, value, mine))
    for what, of_all in pairs.items():
        other = [p for p in of_all if p[1] != p[2]]
        if other:
            said.append(f'{what}: {len(other)} of {len(of_all)} cases differ, the first is {other[0][0]}: {first_difference(*other[0][1:])}')
    return not said, '; '.join(said)


class Cases:
    """The tests of one library."""
    unit = 'cases'

    def __init__(self, library, groups):
        self.library, self.groups = library, {g.__name__: g for g in groups}
        self.parts = list(self.groups)
        self.originals = {}                       # group -> its cases, once they have run

    def run(self, pool, parts, programs, has_original=True):
        """Runs these groups. programs: the name of a build -> (its program, the command in front of it or an empty list). Yields for each group its
        name, how many cases it has, and a dictionary: the name of a build -> (whether all is equal, what is to say)."""
        waiting = {group: [pool.submit(original_case, self.library, group, turn) for turn in range(self.groups[group].count)]
                   for group in parts if group not in self.originals}
        later = {}
        for group in parts:
            if group in waiting:
                found = [case.result() for case in waiting[group]]
                broken = next((case for case in found if isinstance(case, str)), None)
                if broken:
                    later[group] = {'original': (False, broken)}
                    continue
                self.originals[group] = found
            later[group] = {name: pool.submit(compared, self.originals[group], *program) for name, program in programs.items()}
        for group, results in later.items():
            yield group, self.groups[group].count, {name: r if isinstance(r, tuple) else r.result() for name, r in results.items()}
