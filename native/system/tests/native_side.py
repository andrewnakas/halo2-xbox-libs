"""The native library, as a program that the test talks to (native/system/console), and what both sides have in common: the original in the emulator is in
emulated_side.py and has the same methods.

A side runs one thread of the console at a time, up to the next event: a function that the test has called comes back, or the library asks for a function
of the kernel. Who answers, and which thread goes on then, is the matter of runs.py."""
import functools
import os
import re
import select
import struct
import subprocess
import tempfile

from console_memory import CALLBACKS, KERNEL, PHYSICAL, Memory, Sameness

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

# messages, e_message in native/system/console/console.h
CALL, ANSWER, COPY, WATCH, DONE, ASK, READ, WRITE, LOOK, DATA = range(10)
MESSAGE = struct.Struct('<II14I64s')
TIME_LIMIT = 100                                       # seconds that a program may take from one message to the next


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
    the kernel, in the order of KERNEL. more: (name, address) of variables that config/globals.csv does not have."""
    return read_map(program, kernel, tuple(more), os.path.getmtime(program))


@functools.lru_cache
def read_map(program, kernel, more, made):
    """The same. made: when the program was made, so that nothing old is taken for one that was made anew."""
    from beside import AT, VARIABLES              # native/tests/beside.py: the functions and variables of the original by name
    known, tables, variables, functions, foreign = {**VARIABLES, **dict(more)}, tables_of_methods(), {}, {}, []
    names = {address: name for name, address in more}
    after = dict(zip(sorted(known.values()), sorted(known.values())[1:]))
    for line in subprocess.run(['nm', '-S', '-C', program], capture_output=True, text=True, check=True).stdout.split('\n'):
        found = re.match(r'([0-9a-f]+) (?:([0-9a-f]+) )?(\w) (.*)', line)
        if not found:
            continue
        address, size, kind, name = int(found[1], 16), int(found[2] or '0', 16), found[3], re.sub(r'\(.*\)::|\(.*', '', found[4])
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
    """The pages in which variables lie, as (address, size) of pieces without a gap."""
    pages = sorted({page for address, size in variables.values() for page in range(address >> 12, (address + max(size, 1) - 1 >> 12) + 1)})
    pieces = []
    for page in pages:
        if pieces and sum(pieces[-1]) == page << 12:
            pieces[-1] = pieces[-1][0], pieces[-1][1] + 0x1000
        else:
            pieces.append((page << 12, 0x1000))
    return pieces


class Side:
    """What both have in common."""

    def callback(self, number):
        """The address of a function of the game."""
        return CALLBACKS + 16 * number

    def text(self, address):
        """The bytes up to the next 0."""
        found = b''
        while b'\0' not in found:
            found += self.read(address + len(found), min(64, 0x1000 - (address + len(found)) % 0x1000))
        return found[:found.index(b'\0')]

class NativeSide(Side):
    """program: of a build. hardware: the chips, see Hardware in runs.py. kernel: the names of its functions. values_of_the_game: the variables that the
    program only uses, because the game has them, begin with what they hold in the executable. Without this they begin empty, so that a run which needs
    such a value differs from the original."""

    def __init__(self, program, hardware, kernel, values_of_the_game):
        self.hardware = hardware
        self.variables, functions, foreign = map_of(program, kernel)
        self.sameness = Sameness(functions)
        pages = [*pages_of(self.variables), *hardware.memory_at]
        handle, path = tempfile.mkstemp(dir='/dev/shm' if os.path.isdir('/dev/shm') else None)      # memory, not a disk
        os.unlink(path)
        self.memory = Memory(pages, handle, hardware.mirrors_at)
        kinds = ('memory', pages), ('mirror', [(address, PHYSICAL[1]) for address in hardware.mirrors_at]), ('registers', hardware.registers_at)
        more = [f'{kind}:{address:x}-{address + size:x}' for kind, places in kinds for address, size in places]      # see map_memory in console.h
        self.process = subprocess.Popen([program, str(handle), *more], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0,
                                        pass_fds=(handle,))
        os.close(handle)
        self.thread = 0
        self.send(COPY, 0, 0, 0)                       # the answer comes when the program has put its variables into the memory
        self.take(MESSAGE.size)
        for name in foreign if values_of_the_game else ():
            self.memory.write(self.variables[name][0], initial_bytes(*self.variables[name]))

    def send(self, kind, thread, *values, name=''):
        """Sends a message, see console.h. The thread is the running one from then on."""
        self.thread = thread
        self.process.stdin.write(MESSAGE.pack(kind, thread, *(value & 0xffffffff for value in values), *[0] * (14 - len(values)), name.encode()))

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
        if isinstance(target, str):
            self.send(CALL, thread, *arguments, name=target)
        else:
            self.send(CALL, thread, *arguments, *[0] * (13 - len(arguments)), target)

    def answer(self, thread, value):
        """Gives a thread the answer to what it has asked last, and lets it go on."""
        self.send(ANSWER, thread, value or 0)

    def event(self):
        """Runs up to the next event. Returns ('done', thread, result) or ('ask', thread, name, arguments); how many arguments count only the kernel knows."""
        while True:
            kind, thread, *values, name = MESSAGE.unpack(self.take(MESSAGE.size))
            if kind == READ:
                self.send(ANSWER, thread, self.hardware.read(values[0], values[1]))
            elif kind == WRITE:
                self.hardware.write(values[0], values[1], values[2])
                self.send(ANSWER, thread, 0)
            elif kind == LOOK:
                self.hardware.looked_at(values[0])
                self.send(ANSWER, thread, 0)
            elif kind == DONE:
                return 'done', thread, values[0]
            else:
                return 'ask', thread, name.rstrip(b'\0').decode(), values

    def read(self, address, size):
        """Reads memory, also the constants of the program."""
        place = self.memory.place(address, size)
        if place is not None:
            return self.memory.bytes[place:place + size]
        self.send(COPY, self.thread, address, size)
        self.take(MESSAGE.size)
        return self.take(size)

    def watch(self, address, size, on):
        """Tells the chips of each look at a piece of memory from now on, or no longer."""
        self.send(WATCH, self.thread, address, size, on)

    def close(self):
        self.process.stdin.close()
        self.process.stdout.close()
        self.process.wait()
        self.process.stderr.close()
