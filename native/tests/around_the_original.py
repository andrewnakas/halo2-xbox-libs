"""Puts the made-up console of a library around the original. The console and its programs are built a second time, with the calling conventions of the old
compiler, so that they can call the original and be called by it. The result is a file of Windows that is only loaded into the memory of the emulator:
build_console() makes it, and AroundTheOriginal loads it into an emulator."""
import concurrent.futures
import functools
import os
import re
import struct
import subprocess

import beside
import build
from beside import BEHIND_FS, MEMORY_OF_THE_GAME, original, ported

PLACE = 0x10000000                              # where that console lies in memory, far behind the original
OPTIONS = ['--target=i686-pc-windows-msvc', '-fms-extensions', '-std=c++14', '-fno-rtti', '-fno-threadsafe-statics', '-O2', '-fno-builtin',
           '-fno-strict-aliasing', '-w', '-nostdlibinc', '-Xclang', '-fno-wchar', '-isystem', os.path.join(build.ROOT, 'docs', 'second_compiler'),
           '-I', os.path.join(build.ROOT, 'include'), '-I', os.path.join(build.HERE, 'tests'),
           '-include', os.path.join(build.HERE, 'console', 'for_the_original.h')]


@functools.lru_cache
def addresses(first):
    """What beside.addresses() has, and besides methods with their class, from docs/RENAMES.tsv, and variables, from config/globals.csv."""
    found = {}
    for row in open(os.path.join(build.ROOT, 'docs', 'RENAMES.tsv'), encoding='utf-8').read().split('\n')[1:]:
        if '::' in row:
            address, name = row.split('\t')[:2]
            found.setdefault(name, int(address, 16))
    for name, address in beside.addresses(first).items():
        found.setdefault(name, address)
        found.setdefault('_' + name, address)                 # the compiler calls _alldiv by the name __alldiv
    for name, address in ported.addresses().items():
        found.setdefault(name, address)
    return found


def bare_name(symbol):
    """The name of a function in the source, from the one that the old compiler makes of it: _recv@16, @KfLowerIrql@4, ?run@s_driver@@UAEXPAX@Z."""
    if symbol.startswith('?'):
        return symbol[1:].split('@')[0]
    return re.sub(r'@\d+$', '', symbol[1:])


def find_name(symbol, known):
    """The name under which `known` has this function or variable of the original, or None. Two libraries can have methods with one name, in different
    classes."""
    method = re.match(r'\?(\w+)@(\w+)@@', symbol)
    return next((name for name in ([f'{method[2]}::{method[1]}'] if method else []) + [bare_name(symbol)] if name in known), None)


def is_newer(path, parts):
    """Whether a file is there and none of those that it is made of is newer."""
    return os.path.exists(path) and all(os.path.getmtime(part) <= os.path.getmtime(path) for part in parts)


def link(folder, name, objects, known):
    """Links objects for Windows into a program for the emulator, which lies at the address PLACE. What they ask for and do not have is the original's: known
    has its address by its name. Returns the path of the program and the addresses of the names that the objects define."""
    asked, defined = set(), set()
    for line in subprocess.run(['nm', *objects], capture_output=True, text=True, check=True).stdout.split('\n'):
        words = line.split()
        if len(words) == 2 and words[0] == 'U':
            asked.add(words[1])
        elif len(words) == 3:
            defined.add(words[2])
    names = {symbol: find_name(symbol, known) for symbol in sorted(asked - defined)}
    if None in names.values():
        raise RuntimeError(f'{name} asks for what the original does not have: ' + ', '.join(symbol for symbol, found in names.items() if not found))
    # an object that says where the functions of the original are
    lines = ['.text', '.globl _nothing', '_nothing:', 'ret']
    for symbol, found in names.items():
        lines += [f'.globl "{symbol}"', f'"{symbol}" = {known[found]:#x}']
    source, addresses_there = os.path.join(folder, f'{name}.places.s'), os.path.join(folder, f'{name}.places.o')
    build.write_if_new(source, '\n'.join(lines) + '\n')
    if not is_newer(addresses_there, [source]):
        build.make([build.compiler_name('clang'), '--target=i686-pc-windows-msvc', '-c', source, '-o', addresses_there], addresses_there,
                   'the addresses in the original')
    program, listing = os.path.join(folder, f'{name}.exe'), os.path.join(folder, f'{name}.map')
    if not is_newer(program, [*objects, addresses_there, __file__]):
        build.make(['lld-link', '/nodefaultlib', '/entry:nothing', '/subsystem:native', '/fixed', f'/base:{PLACE:#x}', '/safeseh:no', '/opt:noref',
                    '/opt:noicf', f'/map:{listing}', f'/out:{program}', *objects, addresses_there], program, f'{name} does not link around the original')
    where = {}
    for symbol, address in re.findall(r'^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]+)', open(listing).read(), re.M):
        if symbol in defined:
            where[symbol] = int(address, 16)
    return program, where


def compile_for_the_original(library, paths, folder):
    """Compiles files with the calling conventions of the old compiler. Returns the objects."""
    headers = [*build.consoles(library), *(os.path.join(own, 'include') for own in build.folders(library))]
    command = [build.compiler_name('clang'), *OPTIONS, *(word for folder in headers for word in ('-I', folder))]
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as pool:
        return list(pool.map(lambda path: build.compile_one(path, command, folder), paths))


def build_console(library, known, paths):
    """Builds a console. known: where the functions of the original are, by name, and whatever else lies outside of the console; paths: its files. Returns
    the path of the program and the addresses of the names in it."""
    folder = os.path.join(build.OUT, f'original-{library}')
    known = {**MEMORY_OF_THE_GAME, **known, **{variable: original.THREAD + place for variable, place in BEHIND_FS.items()}}
    return link(folder, 'console', compile_for_the_original(library, paths, folder), known)


def load(emulator, program):
    """Puts the sections of a program into the memory of an emulator. Returns how much memory it takes. The numbers are places in the heads of a program for
    Windows, a public format (PE)."""
    data = open(program, 'rb').read()
    head = struct.unpack_from('<I', data, 0x3c)[0]
    count, = struct.unpack_from('<H', data, head + 6)
    optional, = struct.unpack_from('<H', data, head + 20)
    size = struct.unpack_from('<I', data, head + 24 + 56)[0] + 0xfff & ~0xfff
    emulator.add_memory(PLACE, size)
    for i in range(count):
        _, address, stored, start = struct.unpack_from('<IIII', data, head + 24 + optional + 40 * i + 8)
        emulator.uc.mem_write(PLACE + address, data[start:start + stored])
    return size


class AroundTheOriginal:
    """For a class of emulators that is made from in_c/tests/original.py: load_console() puts the program of build_console into its memory. Two things
    are changed there: the table of the kernel's functions leads to those of our kernel, and a function of another library for which our console has one
    of its own begins with a jump to that."""
    stands_for = ()                             # these other libraries, by the names of their files in docs/words

    def load_console(self, built, known):
        """built: the program and its addresses; known: as for build_console()."""
        program, self.where = built
        self.by_name = {}
        for symbol, address in self.where.items():
            self.by_name.setdefault(bare_name(symbol), address)
        self.console_size = load(self, program)
        self.connect_kernel()
        self.replace_functions(known)

    def connect_kernel(self):
        """Fills the table of the kernel's functions and variables. What our kernel does not have leads to an address where nothing is."""
        self.lacking = {}
        for number, (name, place) in enumerate(beside.IMPORTS.items()):
            address = self.by_name.get(name) or next((a for n, a in self.by_name.items() if re.fullmatch(name + '_[0-9a-f]{6}', n)), None)
            if address is None:
                address = 0x7f000000 + 16 * number
                self.lacking[address] = name
            self.write(place, struct.pack('<I', address))

    def replace_functions(self, known):
        """Lets each function of the libraries in `stands_for`, or of the game, that our console has, too, begin with a jump to that one."""
        known = {**MEMORY_OF_THE_GAME, **known}
        theirs = set(MEMORY_OF_THE_GAME.values()) | {int(address, 16) for library in self.stands_for for address in re.findall(
            r'^([0-9a-f]{6}) ', open(os.path.join(build.ROOT, 'docs', 'words', library + '.txt'), encoding='utf-8').read(), re.M)}
        for symbol, address in self.where.items():
            place = known.get(find_name(symbol, known))
            if place in theirs and address >= PLACE:
                self.write(place, b'\xe9' + struct.pack('<i', address - place - 5))
