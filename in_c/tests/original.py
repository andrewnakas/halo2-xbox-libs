"""The original functions, run in the Unicorn emulator. Their machine code is read in place from the executable (RETAIL_XBE), through
tools/image.py; nothing of it is written anywhere."""
import bisect
import ctypes
import functools
import mmap
import os
import platform
import struct
import subprocess
import sys

import unicorn
from unicorn import x86_const as x86

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'tools'))
import image  # noqa: E402  (tools/image.py)

IMAGE_FIRST, IMAGE_END = 0x10000, 0x590000
DATA, DATA_SIZE = 0x20000000, 0x6000000     # what a test puts in memory
STACK, STACK_SIZE = 0x30000000, 0x100000
RETURN = 0x3fff0000                         # where every function returns to
THREAD = 0x3ffe0000                         # what fs points to: the head of the list of exception frames

# The control word of the coprocessor in a program for this console: all exceptions masked, results rounded to 53 bits, as a double has.
CONTROL_WORD = 0x27f


def host_library(name):
    """Builds a C file of this folder for this computer, unless that is done, and returns the path of the library. Several processes may do it at the same
    time: each writes a file of its own and moves it to its place."""
    here = os.path.dirname(os.path.abspath(__file__))
    path, source = os.path.join(image.ROOT, 'build', 'in_c', name + '.so'), os.path.join(here, name + '.c')
    if not os.path.exists(path) or os.path.getmtime(path) < os.path.getmtime(source):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        own = f'{path}.{os.getpid()}'
        subprocess.run([os.environ.get('CLANG', 'clang'), '-O1', '-fPIC', '-shared', source, '-o', own], check=True)
        os.replace(own, path)
    return path


# In the environment: a file of IMAGE_END bytes in which all processes that run the original mark the addresses that they come to
REACH = 'NATIVE_REACH'


@functools.lru_cache
def library_functions():
    """The functions of all libraries by their addresses, from docs/RENAMES.tsv: address -> (name, library, file)."""
    found = {}
    for row in open(os.path.join(image.ROOT, 'docs', 'RENAMES.tsv'), encoding='utf-8').read().split('\n')[1:]:
        if row and int(row.split('\t')[0], 16) in image.ROWS:                 # the list also has tables
            address, name, file = row.split('\t')[:3]
            found[int(address, 16)] = name, *file.split('/', 1)
    return found


class Reach:
    """Marks each address to which a call or a jump leads in one emulator, in the file that REACH names (reach_hook.c). Without that it does nothing."""

    def __init__(self, uc):
        self.left_out = None
        if not os.environ.get(REACH):
            return
        with open(os.environ[REACH], 'r+b') as file:
            self.marks = mmap.mmap(file.fileno(), IMAGE_END)
        self.left_out = bytearray(IMAGE_END)
        self.library, emulator, handle = ctypes.CDLL(host_library('reach_hook')), unicorn.unicorn_py3.unicorn.uclib, ctypes.c_size_t()
        self.both = (ctypes.c_void_p * 2)(*(ctypes.addressof(ctypes.c_char.from_buffer(places)) for places in (self.marks, self.left_out)))
        status = emulator.uc_hook_add(uc._uch, ctypes.byref(handle), unicorn.UC_HOOK_BLOCK, self.library.mark_block, ctypes.byref(self.both),
                                      ctypes.c_uint64(min(library_functions())), ctypes.c_uint64(IMAGE_END - 1))
        if status:
            raise unicorn.UcError(status)

    def leave_out(self, address):
        """The test stands in for the function at this address, so the original's does not run."""
        if self.left_out and address < IMAGE_END:
            self.left_out[address] = 1


class Fault(Exception):
    """The original function did not come back as it should: it stopped, took another number of arguments off, or changed a register that it has to
    keep."""


class Instead:
    """What a function of Original.replace returns so that a function of the original goes on in its place. It takes its arguments off itself."""

    def __init__(self, address, *arguments):
        self.address, self.arguments = address, arguments


class Original:
    THREAD, HOOK_CODE, Fault = THREAD, unicorn.UC_HOOK_CODE, Fault
    names = {'eax': x86.UC_X86_REG_EAX}

    def __init__(self):
        self.uc = uc = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
        uc.mem_map(IMAGE_FIRST, IMAGE_END - IMAGE_FIRST)
        for name, address, size, _, _ in image.SECS:
            uc.mem_write(address, image.rd(address, size))
        uc.mem_map(DATA, DATA_SIZE)
        uc.mem_map(STACK, STACK_SIZE)
        uc.mem_map(RETURN, 0x1000)
        uc.mem_map(THREAD, 0x1000)
        self.set_segments()
        self.replaced = {}
        self.forget()
        self.reach = Reach(uc)

    def set_segments(self):
        """All segments begin at 0, but fs begins at THREAD, where the exception frames of a thread hang."""
        table = THREAD + 0x800

        def entry(base, access):
            return struct.pack('<Q', 0xffff | (base & 0xffffff) << 16 | access << 40 | 0xcf << 48 | (base >> 24) << 56)
        self.uc.mem_write(table, bytes(8) + entry(0, 0x9b) + entry(0, 0x93) + entry(THREAD, 0x93))
        self.uc.reg_write(x86.UC_X86_REG_GDTR, (0, table, 31, 0))
        for name, selector in (('CS', 8), ('SS', 16), ('DS', 16), ('ES', 16), ('FS', 24)):
            self.uc.reg_write(getattr(x86, 'UC_X86_REG_' + name), selector)
        self.uc.mem_write(THREAD, struct.pack('<I', 0xffffffff))

    def use_host_coprocessor(self, first, end):
        """Has the processor of this computer do the instructions between two addresses that Unicorn calculates with 53 bits only: f2xm1, fyl2x,
        fpatan, fprem, fsqrt, fsin and fcos (host_coprocessor.c). Returns False, and changes nothing, if this is no x86."""
        if platform.machine().lower() not in ('x86_64', 'amd64', 'i686'):
            return False
        run = ctypes.CDLL(host_library('host_coprocessor')).run_on_host
        run.restype, run.argtypes = ctypes.c_ushort, (ctypes.c_ubyte, ctypes.c_void_p, ctypes.c_ushort)
        takes_one_off = (0xf1, 0xf3)

        def physical(status, place):
            return getattr(x86, f'UC_X86_REG_FP{((status >> 11) + place) & 7}')

        def hook(uc, address, size, _):
            if size != 2:
                return
            code = uc.mem_read(address, 2)
            if code[0] != 0xd9 or code[1] not in (0xf0, 0xf1, 0xf3, 0xf8, 0xfa, 0xfe, 0xff):
                return
            status = uc.reg_read(x86.UC_X86_REG_FPSW)
            st = (ctypes.c_ubyte * 20)()
            for place in (0, 1):
                mantissa, high = uc.reg_read(physical(status, place))
                st[10 * place:10 * place + 10] = struct.pack('<QH', mantissa, high)
            after = run(code[1], st, uc.reg_read(x86.UC_X86_REG_FPCW))
            if code[1] in takes_one_off:
                tags = uc.reg_read(x86.UC_X86_REG_FPTAG) | 3 << 2 * (status >> 11 & 7)
                status = status & ~0x3800 | (status + 0x800) & 0x3800
                uc.reg_write(x86.UC_X86_REG_FPTAG, tags)
            uc.reg_write(physical(status, 0), struct.unpack('<QH', bytes(st[:10])))
            uc.reg_write(x86.UC_X86_REG_FPSW, status & ~0x4700 | after & 0x477f)
            uc.reg_write(x86.UC_X86_REG_EIP, address + 2)
        self.uc.hook_add(unicorn.UC_HOOK_CODE, hook, None, first, end)
        return True

    def watch(self, first, end):
        """Notes which functions of the original run between two addresses, from now on. Returns the set of their addresses, which grows."""
        starts = [v for v in image.ORDER if first <= v < end]
        seen = set()

        def hook(uc, address, size, _):
            at = bisect.bisect_right(starts, address) - 1
            if at >= 0 and address < starts[at] + image.ROWS[starts[at]]['n']:
                seen.add(starts[at])
        self.uc.hook_add(unicorn.UC_HOOK_CODE, hook, None, first, end)
        return seen

    def add_memory(self, address, size):
        """More memory, for a program beside the original."""
        self.uc.mem_map(address, size)

    def forget(self):
        """Frees all memory that place() has given out."""
        self.next = DATA

    def place(self, data, at=0, align=64):
        """Puts bytes into memory, `at` bytes after a multiple of `align`, and returns the address."""
        data = bytes(data)
        address = (self.next + align - 1) // align * align + at
        self.next = address + len(data)
        if self.next > DATA + DATA_SIZE:
            raise MemoryError('the memory for test data is too small')
        self.uc.mem_write(address, data)
        return address

    def read(self, address, size):
        return bytes(self.uc.mem_read(address, size))

    def write(self, address, data):
        self.uc.mem_write(address, bytes(data))

    def replace(self, address, function, pops=0):
        """Has a Python function answer for the one at `address`, which takes `pops` bytes of arguments off: it gets a reader of the arguments and
        returns eax; or an Instead, if a function of the original is to give the answer."""
        def hook(uc, at, size, _):
            esp = uc.reg_read(x86.UC_X86_REG_ESP)
            back = struct.unpack('<I', uc.mem_read(esp, 4))[0]
            result = function(lambda n: struct.unpack('<I', uc.mem_read(esp + 4 + 4 * n, 4))[0])
            if isinstance(result, Instead):            # its arguments lie where the last ones of the other lay, so it takes off as much
                esp += pops - 4 * len(result.arguments)
                uc.mem_write(esp, struct.pack(f'<{len(result.arguments) + 1}I', back, *result.arguments))
                uc.reg_write(x86.UC_X86_REG_ESP, esp)
                uc.reg_write(x86.UC_X86_REG_EIP, result.address)
                return
            uc.reg_write(x86.UC_X86_REG_EAX, (result or 0) & 0xffffffff)
            uc.reg_write(x86.UC_X86_REG_ESP, esp + 4 + pops)
            uc.reg_write(x86.UC_X86_REG_EIP, back)
        if address in self.replaced:
            self.uc.hook_del(self.replaced[address])
        self.replaced[address] = self.uc.hook_add(unicorn.UC_HOOK_CODE, hook, None, address, address)
        self.reach.leave_out(address)

    def call(self, address, *arguments, pops=0, registers=None, coprocessor=(), control=CONTROL_WORD, limit=0):
        """Calls a function. Arguments are 32-bit integers, or bytes that are put on the stack as they are. `pops`: the bytes of arguments
        that the function takes off itself. registers: values by name for functions that take them there. coprocessor: numbers (float, or
        10 bytes) for its stack, the last one on top. Returns eax. Without `registers` it also makes sure that ebx, esi, edi and ebp are
        kept; registers={} is for the few that do not keep them, because they give a result there or their only callers keep them."""
        uc = self.uc
        stack = b''.join(a if isinstance(a, bytes) else struct.pack('<I', a & 0xffffffff) for a in arguments)
        esp = STACK + STACK_SIZE - 0x10000 - len(stack) - 4
        uc.mem_write(esp, struct.pack('<I', RETURN) + stack)
        kept = {'EBX': 0x11111111, 'ESI': 0x22222222, 'EDI': 0x33333333, 'EBP': 0x44444444}
        first = dict(kept, EAX=0x55555555, ECX=0x66666666, EDX=0x77777777)
        first.update({name.upper(): value & 0xffffffff for name, value in (registers or {}).items()})
        for name, value in first.items():
            uc.reg_write(getattr(x86, 'UC_X86_REG_' + name), value)
        uc.reg_write(x86.UC_X86_REG_ESP, esp)
        uc.reg_write(x86.UC_X86_REG_EFLAGS, 0x202)
        uc.reg_write(x86.UC_X86_REG_FPCW, control)
        uc.reg_write(x86.UC_X86_REG_FPSW, 0)
        uc.reg_write(x86.UC_X86_REG_FPTAG, 0xffff)
        for value in coprocessor:
            self.push(value)
        try:
            uc.emu_start(address, RETURN, 0, limit)
        except unicorn.UcError as error:
            raise Fault(f'{address:06x}: {error} at {uc.reg_read(x86.UC_X86_REG_EIP):x}') from None
        if uc.reg_read(x86.UC_X86_REG_EIP) != RETURN:
            raise Fault(f'{address:06x} did not return, it is at {uc.reg_read(x86.UC_X86_REG_EIP):x}')
        if uc.reg_read(x86.UC_X86_REG_ESP) != esp + 4 + pops:
            raise Fault(f'{address:06x} took {uc.reg_read(x86.UC_X86_REG_ESP) - esp - 4} bytes of arguments off, not {pops}')
        if registers is None:
            for name, value in kept.items():
                if uc.reg_read(getattr(x86, 'UC_X86_REG_' + name)) != value:
                    raise Fault(f'{address:06x} changed {name}')
        return uc.reg_read(x86.UC_X86_REG_EAX)

    def push(self, value):
        """Puts a number on the coprocessor's stack, by running an fld on it."""
        load = STACK + 0x100
        code = b'\xdb\x2d' if isinstance(value, bytes) else b'\xdd\x05'
        data = value if isinstance(value, bytes) else struct.pack('<d', value)
        self.uc.mem_write(load, code + struct.pack('<I', load + 16) + b'\x90' * 10 + data)
        self.uc.emu_start(load, load + 6)

    def top(self, place=0):
        """The number at a place of the coprocessor's stack, as the 10 bytes it has there."""
        store = STACK + 0x200
        self.uc.mem_write(store, (b'\xd9' + bytes([0xc0 + place])) + b'\xdb\x3d' + struct.pack('<I', store + 16) + b'\x90' * 8 + bytes(10))
        self.uc.emu_start(store, store + 8)
        return self.read(store + 16, 10)

    def register(self, name):
        return self.uc.reg_read(getattr(x86, 'UC_X86_REG_' + name.upper()))


def double_of(ten):
    """A 10-byte number as the nearest double."""
    mantissa, high = struct.unpack('<QH', ten)
    sign, exponent = -1.0 if high & 0x8000 else 1.0, high & 0x7fff
    if exponent == 0x7fff:
        return sign * float('inf') if mantissa << 1 & 0xffffffffffffffff == 0 else float('nan')
    if mantissa == 0:
        return sign * 0.0
    from fractions import Fraction
    try:
        return sign * float(Fraction(mantissa) * Fraction(2) ** (exponent - 16383 - 63))
    except OverflowError:
        return sign * float('inf')
