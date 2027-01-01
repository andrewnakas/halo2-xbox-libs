"""The native library, as a program that the test talks to (native/system/console), and what both sides have in common: the original in the emulator is in
emulated_side.py and has the same methods.

A side runs one thread of the console at a time, up to the next event: a function that the test has called comes back, or the library asks for a function
of the kernel. Who answers, and which thread goes on then, is the matter of runs.py. Registers of a chip are read and written in between, without an
event."""
import functools
import os
import re
import select
import struct
import subprocess
import tempfile

import layouts
from console_memory import CALLBACKS, KERNEL, PHYSICAL, PROCESSOR, Memory, Sameness
from whole_addresses import LONGER, WholeAddresses

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

# messages, e_message in native/system/console/console.h
CALL, ANSWER, COPY, WATCH, DONE, ASK, READ, WRITE, LOOK, DATA = range(10)
MESSAGE, LONG_MESSAGE = struct.Struct('<II14I64s'), struct.Struct('<II14Q64s')      # with 32 and with 64 bits
TIME_LIMIT = 100                                       # seconds to wait for the next part of a reply


def tables_of_methods():
    """The tables of virtual functions of the original by the name of their class, from the lines with @symbol."""
    found = {}
    for folder in ('include', *(os.path.join('src', library) for library in os.listdir(os.path.join(ROOT, 'src')))):
        for name in os.listdir(os.path.join(ROOT, folder)):
            if name.endswith(('.h', '.cpp')):
                with open(os.path.join(ROOT, folder, name), encoding='utf-8') as f:
                    found.update((name, int(address, 16)) for name, address in re.findall(r'@symbol \?\?_7(\w+)@@6B@ 0x([0-9a-f]+)', f.read()))
    return found


def map_of(program, kernel, more=()):
    """What nm says of a program: its variables that the original has, too, as {name: (address, size)}; for each of its functions the address that stands for
    it on both sides; and the names of the variables that it only uses, because the game or another library has them. kernel: the names of the functions of
    the kernel, in the order of their slots starting at KERNEL. more: (name, address) of variables that config/globals.csv does not have."""
    return read_map(program, kernel, tuple(more), os.path.getmtime(program))


@functools.lru_cache
def symbols_of(program, made):
    """What nm says of a program: (address, size, kind, name) of each function and variable. made: when the program was made, so that nothing old is taken for
    one that was made anew."""
    lines = subprocess.run(['nm', '-S', '-C', program], capture_output=True, text=True, check=True).stdout.split('\n')
    found = [re.match(r'([0-9a-f]+) (?:([0-9a-f]+) )?(\w) (.*)', line) for line in lines]
    return [(int(one[1], 16), int(one[2] or '0', 16), one[3], re.sub(r'\(.*\)::|\(.*', '', one[4])) for one in found if one]


def has_long_addresses(program):
    """Whether a program has addresses of 64 bits: see first_address."""
    return first_address(program) is not None


def first_address(program):
    """Where a program with 64 bits begins for nm: one for Linux at 0, one for Windows at an address in its head. None for a program with 32 bits. The first bytes
    say which it is; that of Windows has its head where the number at 3c says."""
    with open(program, 'rb') as f:
        start = f.read(0x1000)
    if start[:2] != b'MZ':
        return 0 if start[:5] == b'\x7fELF\2' else None
    head = struct.unpack_from('<I', start, 0x3c)[0]
    return struct.unpack_from('<Q', start, head + 0x30)[0] if start[head:head + 6] == b'PE\0\0\x64\x86' else None


def map_of_whole(program, reference, kernel, more=()):
    """The same for a program with 64 bits, whose variables lie where the linker has put them: name for the linker -> (address in the original, size there,
    address in this program); address of a function on both sides -> its address here, and its name; the pages with these variables; and where g_callbacks of
    memory.cpp lies. reference: a program for Linux with 32 bits."""
    from beside import AT
    first = first_address(program)
    here = {name: (address - first, size, kind) for address, size, kind, name in symbols_of(program, os.path.getmtime(program))}
    types, kinds, _ = layouts.read(program + '.layouts')
    linked_as = {address: name for address, _, kind, name in symbols_of(reference, os.path.getmtime(reference)) if kind not in 'tTwW'}
    variables = {linked_as[address]: (address, size, here[linked_as[address]][0]) for address, size in map_of(reference, kernel, more)[0].values()
                 if linked_as[address] in here}
    functions = {there: (address, name) for name, (address, _, kind) in here.items() if kind in 'tTwW' for there in [AT.get(name)] if there}
    tables = tables_of_methods()
    for name, (address, _, _) in here.items():
        if name.startswith('vtable for ') and name[11:] in tables:
            functions[tables[name[11:]]] = address + 16, name            # as in read_map, but the two in front are longer
    variables['g_kernel_data'] = *PROCESSOR, here['g_kernel_data'][0]      # of the kernel, see kernel.cpp
    places = [(at, max(here[name][1], types[kinds[name]][2] if name in kinds else size)) for name, (_, size, at) in variables.items()]
    # g_message of main.cpp is no variable of the library, but could lie in a page with one. Its page is always among these: so a run fails if the program stores
    # a message before the pages have come back
    return variables, functions, pages_of([*places, here['g_message'][:2]]), here['g_callbacks'][0]


@functools.lru_cache
def read_map(program, kernel, more, made):
    """The same as map_of. made: see symbols_of."""
    from beside import AT, VARIABLES              # native/tests/beside.py: the functions and variables of the original by name
    known, tables, variables, functions, foreign = {**VARIABLES, **dict(more)}, tables_of_methods(), {}, {}, []
    names = {address: name for name, address in more}
    after = dict(zip(sorted(known.values()), sorted(known.values())[1:]))
    for address, size, kind, name in symbols_of(program, made):
        if kind in 'tTwW':
            there = AT.get(name) or (KERNEL + 16 * kernel.index(name) if name in kernel else None)
            if there:
                functions[address] = there
        elif name.startswith('vtable for ') and name[11:] in tables:
            functions[address + 8] = tables[name[11:]]                   # in front of the first method stand two other dwords
        elif known.get(name := names.get(address, name)) == address:
            if kind == 'A':                            # nobody says how long it is: at most up to the next one
                size = min(after.get(address, address + 4) - address, 0x4000)
                foreign.append(name)
            variables[name] = address, size
    return variables, functions, foreign


def initial_bytes(address, size):
    """What a variable of the original holds before the program starts."""
    from beside import original
    return original.image.rd(address, size).ljust(size, b'\0')


def pages_of(variables):
    """The pages in which these variables lie, given and returned as (address, size). Pages without a gap between them are one piece."""
    pages = sorted({page for address, size in variables for page in range(address >> 12, (address + max(size, 1) - 1 >> 12) + 1)})
    pieces = []
    for page in pages:
        if pieces and sum(pieces[-1]) == page << 12:
            pieces[-1] = pieces[-1][0], pieces[-1][1] + 0x1000
        else:
            pieces.append((page << 12, 0x1000))
    return pieces


class Side:
    """What both have in common."""
    is_whole = False                                   # it is a program with addresses of 64 bits

    def callback(self, number):
        """The address of a function of the game."""
        return CALLBACKS + 16 * number

    def text(self, address):
        """The bytes up to the next 0."""
        found = b''
        while b'\0' not in found:
            found += self.read(address + len(found), min(64, self.memory.room_from(address + len(found))))
        return found[:found.index(b'\0')]

    def wide_text(self, address):
        found = b''
        while found[-2:] != b'\0\0' or len(found) % 2:
            found += self.read(address + len(found), 2)
        return found[:-2].decode('utf-16-le')


class NativeSide(Side):
    """command: the program of a build, and in front of it what runs it. reference: a program for Linux, which says where the variables are: one for Windows
    does not know how long each is. hardware: the chips, see Hardware in runs.py. kernel, more: as for map_of. records_for: see Console there.

    With 64 bits the program knows other addresses than the test, and `memory` turns one kind into the other: see whole_addresses.py. This class has only
    those of the test, but for the values in a message."""

    # Tests without the game leave external variables empty and keep shared memory with their other scratch files.
    sample_folder = None

    def __init__(self, command, reference, hardware, kernel, more=(), records_for=None):
        self.hardware = hardware
        self.variables, _, foreign = map_of(reference, kernel, more)
        self.is_whole = has_long_addresses(command[-1])
        self.message = LONG_MESSAGE if self.is_whole else MESSAGE
        if self.is_whole:
            variables, self.functions, pages, callbacks = map_of_whole(command[-1], reference, kernel, more)
        else:
            self.functions, pages = {}, pages_of(self.variables.values())
        self.sameness = Sameness({} if self.is_whole else map_of(command[-1], kernel, more)[1])
        self.called, self.asked = {}, {}               # thread -> the functions of the library that it runs, and those of the kernel that it waits for
        kinds = [('variables', pages), ('records', [LONGER] if self.is_whole else []), ('memory', hardware.memory_at), ('registers', hardware.registers_at),
                 ('mirror', [(address, PHYSICAL[1]) for address in hardware.mirrors_at])]
        more = [f'{kind}:{address:x}-{address + size:x}' for kind, places in kinds for address, size in places]      # see map_memory in console.h
        with tempfile.NamedTemporaryFile(dir=self.sample_folder or ('/dev/shm' if os.path.isdir('/dev/shm') else None)) as shared:         # prefer shared memory when no sample folder is set
            if self.is_whole:
                self.memory = WholeAddresses(command[-1], variables, {there: at for there, (at, _) in self.functions.items()}, pages, hardware,
                                             shared.fileno(), records_for)
            else:
                self.memory = Memory([*pages, *hardware.memory_at], shared.fileno(), hardware.mirrors_at)
            path = 'Z:' * ('wine' in command) + shared.name                    # on that drive Wine has the files of Linux
            self.process = subprocess.Popen([*command, path, *more], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)
            # The answer to this comes when the program has opened the file, whose name may go then, and has put its variables into it
            self.thread = 0
            self.send(COPY, 0, 0, 0)
            start = self.message.unpack(self.take(self.message.size))[4]
        if self.is_whole:
            self.send(COPY, 0, start + callbacks, 8 * 64)
            self.take(self.message.size)
            self.memory.begin(start, struct.unpack('<64Q', self.take(8 * 64)))
        if not self.sample_folder:
            for name in foreign:                       # they begin with what they have in the original
                self.memory.write(self.variables[name][0], initial_bytes(*self.variables[name]))

    def send(self, kind, thread, *values, name=''):
        """Sends a message, see console.h. The thread is the running one from then on."""
        self.thread = thread
        most = 0xffffffffffffffff if self.is_whole else 0xffffffff
        self.process.stdin.write(self.message.pack(kind, thread, *(value & most for value in values), *[0] * (14 - len(values)), name.encode()))

    def take(self, size):
        """The next bytes that the program sends."""
        data = b''
        while len(data) < size:
            if not select.select([self.process.stdout], [], [], TIME_LIMIT)[0]:
                self.process.kill()
                raise RuntimeError(f'the program calculates for {TIME_LIMIT} seconds')
            part = self.process.stdout.read(size - len(data))
            if not part:
                said = self.process.stderr.read().decode(errors='replace').strip()
                raise RuntimeError(f'the program has ended with {self.process.wait()}: {said or "no message"}')
            data += part
        return data

    def begin(self, thread, target, arguments):
        """Has a thread call a function, given by its name or by an address that the library has told. If it waits for an answer, it still does so afterward."""
        name = target if isinstance(target, str) else self.functions.get(target, (0, ''))[1]
        self.called.setdefault(thread, []).append(name)
        values = self.memory.arguments(name, arguments)
        if isinstance(target, str):
            self.send(CALL, thread, *values, name=target)
        else:
            self.send(CALL, thread, *values, *[0] * (13 - len(values)), self.memory.address(target))

    def answer(self, thread, value):
        """Gives a thread the answer to what it has asked last, and lets it go on."""
        self.send(ANSWER, thread, self.memory.answer(thread, self.asked[thread].pop(), value or 0))

    def event(self):
        """Runs up to the next event. Returns ('done', thread, result) or ('ask', thread, name, arguments); how many arguments count only the kernel knows."""
        while True:
            kind, thread, *values, name = self.message.unpack(self.take(self.message.size))
            if kind == READ:
                self.send(ANSWER, thread, self.hardware.read(values[0], values[1]))
            elif kind == WRITE:
                self.hardware.write(values[0], values[1], values[2])
                self.send(ANSWER, thread, 0)
            elif kind == LOOK:
                self.hardware.looked_at(self.memory.number(values[0]))
                self.send(ANSWER, thread, 0)
            elif kind == DONE:
                return 'done', thread, self.memory.result(self.called[thread].pop(), values[0])
            else:
                name = name.rstrip(b'\0').decode()
                self.asked.setdefault(thread, []).append(name)
                return 'ask', thread, name, self.memory.told(thread, name, values)

    def read(self, address, size):
        """Reads memory, also the constants of the program."""
        if self.memory.has(address, size):
            return self.memory.read(address, size)
        self.send(COPY, self.thread, self.memory.address(address), size)
        self.take(self.message.size)
        return self.take(size)

    def watch(self, address, size, on):
        """Tells the chips of each look at a piece of memory from now on, or no longer."""
        self.send(WATCH, self.thread, self.memory.address(address), size, on)
        self.take(self.message.size)

    def close(self):
        self.process.stdin.close()
        self.process.stdout.close()
        self.process.wait()
        self.process.stderr.close()
