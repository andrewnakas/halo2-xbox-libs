"""The C versions: builds the files of a library with clang as a shared library in build/in_c, and calls them through ctypes."""
import ctypes
import glob
import os
import re
import subprocess

import original
import other_processor

HERE = os.path.dirname(os.path.abspath(__file__))
IN_C = os.path.dirname(HERE)
ROOT = os.path.dirname(IN_C)
WARNINGS = ['-std=c99', '-Wall', '-Wextra', '-Wpedantic', '-Werror', '-Wconversion', '-Wno-sign-conversion', '-Wno-float-conversion']
# Nothing may change a rounding: no joined multiplication and addition, no reordering.
FLAGS = ['-O2', '-ffp-contract=off', '-fno-fast-math']
FLAGS_OF = {'xvoice': ['-Dmalloc=counted_malloc', '-Dfree=counted_free']}        # tests/xvoice_support.c


def addresses():
    """The global variables of the original by name (config/globals.csv)."""
    out = {}
    for line in open(os.path.join(ROOT, 'config', 'globals.csv'), encoding='utf-8').read().splitlines()[1:]:
        address, name = line.split(',')[:2]
        out[name] = int(address, 16)
    return out


def path_of(library):
    return os.path.join(ROOT, 'build', 'in_c', library + '.so')


def flags_of(library):
    return [*FLAGS, *FLAGS_OF.get(library, []), *os.environ.get('IN_C_FLAGS', '').split()]


def build(library, tables=None):
    """Compiles all C files of a library to one shared library. tables: name -> size in bytes of the tables that the sources only declare; they
    get room here, and when the library is loaded their values from the executable, if config/globals.csv has their address. IN_C_FLAGS: more
    options for clang."""
    path = path_of(library)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    room = path[:-3] + '_tables.c'
    with open(room, 'w') as f:
        for table, size in (tables or {}).items():
            f.write(f'__attribute__((aligned(64))) unsigned char {table}[{size}];\n')
    sources = sorted(glob.glob(os.path.join(IN_C, library, '*.c')))
    support = glob.glob(os.path.join(HERE, library + '_support.c'))      # what the sources call and leave to the port
    clang = os.environ.get('CLANG', 'clang')
    subprocess.run([clang, *WARNINGS, '-fsyntax-only', *sources], check=True)
    subprocess.run([clang, '-std=c99', '-w', *flags_of(library), '-fPIC', '-shared', '-fvisibility=default', *sources, *support, room, '-lm', '-o',
                    path], check=True)


class Ported:
    """The C versions of a library. processor: a name of other_processor.py, if each call shall be made there, too."""

    def __init__(self, library, tables=None, processor=None):
        self.library = ctypes.CDLL(path_of(library))
        self.other = other_processor.Program(library, tables, processor) if processor else None
        at = addresses()
        for table, size in (tables or {}).items():
            values = self.variable(table, ctypes.c_ubyte * size)
            if table in at:
                values[:] = original.image.rd(at[table], size)

    def function(self, name, result, *arguments):
        """A C function with its types. Structures are passed as ctypes classes."""
        f = getattr(self.library, name)
        f.restype, f.argtypes = result, arguments
        return self.other.paired(name, f, result, arguments) if self.other else f

    def variable(self, name, kind):
        """A global variable, to read and to write."""
        value = kind.in_dll(self.library, name)
        if self.other:
            self.other.variables[name][:2] = kind, ctypes.addressof(value)
        return value

    def bytes_at(self, address, size, number=0):
        """What stands in memory that a C version has allocated. number: the size of the floating point numbers in it, or 0."""
        data = ctypes.string_at(address, size)
        if self.other:
            self.other.compare_bytes(address, data, number)
        return data

    def structure_at(self, kind, address):
        """A structure that a C version has allocated."""
        if self.other:
            self.other.compare_structure(kind, address)
        return kind.from_address(address)

    def close(self):
        if self.other:
            self.other.close()


def functions_of(library):
    """What the comments of the C files say: address -> file, from every address in them, which is a number like 0x3f50e0 with six digits. If several
    files have one, the first of them counts."""
    out = {}
    for path in sorted(glob.glob(os.path.join(IN_C, library, '*.c'))):
        for comment in re.findall(r'//.*', open(path, encoding='utf-8').read()):
            for address in re.findall(r'0x([0-9a-f]{6})\b', comment):
                out.setdefault(int(address, 16), f'{library}/{os.path.basename(path)}')
    return out
