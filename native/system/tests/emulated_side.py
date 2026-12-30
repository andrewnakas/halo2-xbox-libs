"""The original library in the emulator Unicorn, with the same methods as NativeSide. Its machine code is read in place from the executable (RETAIL_XBE),
through tools/image.py; nothing of it is written anywhere.

Where the library calls a function that the test answers for, the emulator finds the instruction hlt and stops. So there is one for each function of the
kernel, for each of the game, for each function of another library that is not to run here, and one to which a function that the test has called returns."""
import ctypes
import struct

import unicorn
from unicorn import x86_const as x86

import beside                                      # native/tests/beside.py
from beside import original
from console_memory import CALLBACKS, KERNEL, PROCESSOR, STACK_SIZE, STACKS, STORAGE, Memory, Sameness
from native_side import Side
from system_kernel import DATA

HALT = b'\xf4'                                         # the instruction hlt
RETURN = 0x3fff0000                                     # where every function returns to that the test has called
PAGES = 0x3fff0000, 0x4000                              # with RETURN and the functions of the kernel
SEGMENTS = PROCESSOR[0] + 0x800                         # the table of the segments
IMAGE = original.IMAGE_FIRST + 0x1000, original.IMAGE_END - original.IMAGE_FIRST - 0x1000      # behind its header, which is made up
ROOM = 0x400                                            # bytes that are left free below the code that was interrupted
# the functions of the kernel: where the address of each stands
TABLE = {name.lstrip('@').split('@')[0]: place for place, name in original.image.IMPORTS.items()}
REGISTERS = {name: getattr(x86, 'UC_X86_REG_' + name.upper()) for name in ('eax', 'ebx', 'ecx', 'edx', 'esi', 'edi', 'ebp')}
ESP, EIP, EAX, ECX, EDX = x86.UC_X86_REG_ESP, x86.UC_X86_REG_EIP, x86.UC_X86_REG_EAX, x86.UC_X86_REG_ECX, x86.UC_X86_REG_EDX


class EmulatedSide(Side):
    """kernel: the names of its functions. convention: gives for the name of such a function how it gets its arguments, (how many, whether the first two
    come in ecx and edx, whether the caller takes them off). others: addresses of functions of the executable that the test answers for, by the names that
    convention knows. variables: as map_of has them for a native program; only these are compared. first: functions that run once before all others, such as
    constructors of variables. instructions: those that the test carries out, as (address of the function, the instruction, a name that convention knows,
    the registers with its arguments)."""

    def __init__(self, kernel, convention, others=None, variables=None, first=(), instructions=()):
        self.convention, self.variables = convention, variables or {}
        self.sameness = Sameness({})
        self.memory = Memory([IMAGE])
        self.uc = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
        self.asked = {CALLBACKS + 16 * number: ('callback', number) for number in range(64)}      # address where the emulator stops -> what is asked for
        self.lengths = {}                              # address of an instruction that the test carries out -> its length, and its registers
        self.thread = 0
        self.contexts = {}                             # thread -> its registers while another one runs
        self.calls = {}                                # thread -> for each call that has not come back: the registers before, and esp after it
        self.pending = {}                              # thread -> for each question that waits for its answer: how many bytes it takes off
        self.frames = {}                               # thread -> its list of exception frames, which fs:[0] has for the one that runs
        self.load_program()
        self.connect_kernel(kernel)
        self.replace_code(others or {}, instructions)
        self.set_segments()
        for address in first:
            self.run_at_start(address)

    def load_program(self):
        """Gives the emulator its memory with the program in it. It works on the bytes of `memory` itself."""
        for start, end, shift in self.memory.regions:
            self.uc.mem_map_ptr(start, end - start, unicorn.UC_PROT_ALL, ctypes.addressof(ctypes.c_char.from_buffer(self.memory.bytes, start + shift)))
        for name, address, size, _, _ in original.image.SECS:
            self.memory.write(address, original.image.rd(address, size))
        for start, size in (PAGES, (CALLBACKS, 0x1000)):
            self.uc.mem_map(start, size)
            self.uc.mem_write(start, HALT * size)

    def connect_kernel(self, kernel):
        """Writes the addresses of the kernel's functions and variables into the program's table of them."""
        for number, name in enumerate(kernel):
            self.asked[KERNEL + 16 * number] = name, None
            if name in TABLE:
                self.memory.write32(TABLE[name], KERNEL + 16 * number)
        for name, address in DATA.items():
            if name in TABLE:
                self.memory.write32(TABLE[name], address)

    def replace_code(self, others, instructions):
        """Has the emulator stop where a function or an instruction stands that the test carries out."""
        for name, address in others.items():
            self.asked[address] = name, None
            self.memory.write(address, HALT)
        for function, code, name, places in instructions:
            address = function + self.memory.read(function, original.image.ROWS[function]['n']).index(code)
            self.asked[address] = name, None
            self.lengths[address] = len(code), places
            self.memory.write(address, HALT)

    def run_at_start(self, address):
        """Runs a function that comes before all others."""
        self.begin(0, address, ())
        while (event := self.event())[0] != 'done':
            if event[2] != 'atexit':                   # what is to be done at the end of the program: here nobody does it
                raise original.Fault(f'{address:06x} asks for {event[2]}')
            self.answer(0, 0)

    def set_segments(self):
        """All segments begin at 0, but fs begins at PROCESSOR."""
        def entry(base, access):
            return struct.pack('<Q', 0xffff | (base & 0xffffff) << 16 | access << 40 | 0xcf << 48 | (base >> 24) << 56)
        self.memory.write(SEGMENTS, bytes(8) + entry(0, 0x9b) + entry(0, 0x93) + entry(PROCESSOR[0], 0x93))
        self.uc.reg_write(x86.UC_X86_REG_GDTR, (0, SEGMENTS, 31, 0))
        for name, selector in (('CS', 8), ('SS', 16), ('DS', 16), ('ES', 16), ('FS', 24)):
            self.uc.reg_write(getattr(x86, 'UC_X86_REG_' + name), selector)
        self.memory.write32(PROCESSOR[0], 0xffffffff)

    # ---- threads

    def change_thread(self, thread):
        """Goes on with another thread: exchanges the registers, and what fs:[0] has."""
        if thread == self.thread:
            return
        self.contexts[self.thread] = self.uc.context_save()
        self.frames[self.thread] = self.memory.read32(PROCESSOR[0])
        self.thread = thread
        if thread in self.contexts:
            self.uc.context_restore(self.contexts.pop(thread))
        self.memory.write32(PROCESSOR[0], self.frames.get(thread, 0xffffffff))

    def begin(self, thread, target, arguments):
        """The same as in NativeSide."""
        self.change_thread(thread)
        uc = self.uc
        calls = self.calls.setdefault(thread, [])
        address, places, pops = self.target(target, len(arguments))
        top = uc.reg_read(ESP) - ROOM if calls else STACKS[0] + (thread + 1) * STACK_SIZE - STORAGE
        stack = [value for value, place in zip(arguments, places) if place == 'stack']
        esp = (top & ~15) - 4 * len(stack) - 4
        calls.append((uc.context_save(), esp + 4 + pops, address))
        self.memory.write(esp, struct.pack(f'<{len(stack) + 1}I', RETURN, *(value & 0xffffffff for value in stack)))
        for register in REGISTERS.values():
            uc.reg_write(register, 0x55555555)
        for value, place in zip(arguments, places):
            if place not in ('stack', '-'):
                uc.reg_write(REGISTERS[place], value & 0xffffffff)
        uc.reg_write(ESP, esp)
        uc.reg_write(EIP, address)
        uc.reg_write(x86.UC_X86_REG_FPCW, original.CONTROL_WORD)

    def target(self, target, count):
        """The address of a function, where it wants each argument, and how many bytes it takes off the stack."""
        if not isinstance(target, str):
            return target, ['stack'] * count, 4 * count
        address, places = self.convention.of_library(target, count)
        return address or beside.AT[target], places, 4 * places.count('stack')

    def answer(self, thread, value):
        """The same."""
        self.change_thread(thread)
        uc, taken = self.uc, self.pending[thread].pop()
        esp = uc.reg_read(ESP)
        uc.reg_write(EAX, (value or 0) & 0xffffffff)
        if isinstance(taken, tuple):                   # an instruction: it goes on behind it
            uc.reg_write(EDX, 0)
            uc.reg_write(EIP, taken[0])
            return
        uc.reg_write(EIP, self.memory.read32(esp))
        uc.reg_write(ESP, esp + 4 + taken)

    def event(self):
        """The same. The emulator runs until it finds a HALT, and where that stands says what has happened."""
        uc, thread = self.uc, self.thread
        try:
            uc.emu_start(uc.reg_read(EIP), 0xffffffff)
        except unicorn.UcError as error:
            raise original.Fault(f'{error} at {uc.reg_read(EIP):x}, in {self.calls[thread][-1][2]:06x}') from None
        at, esp = uc.reg_read(EIP) - 1, uc.reg_read(ESP)
        if at == RETURN:
            before, end, address = self.calls[thread].pop()
            if esp != end:
                raise original.Fault(f'{address:06x} took {esp - end:+} bytes more off the stack than it should')
            result = uc.reg_read(EAX)
            uc.context_restore(before)
            return 'done', thread, result
        if at not in self.asked:
            raise original.Fault(f'stopped at {at:x}')
        name, number = self.asked[at]
        if at in self.lengths:
            length, places = self.lengths[at]
            self.pending.setdefault(thread, []).append((at + length,))
            return 'ask', thread, name, [uc.reg_read(REGISTERS[place]) for place in places]
        count, in_registers, caller_takes_off = self.convention.of_kernel(name)
        if number is not None:                         # a function of the game: its number comes first
            count = self.convention.callbacks[number]
            this = [uc.reg_read(ECX)] if number in self.convention.methods else []
            count -= len(this)
            values = [number, *this, *self.memory.words(esp + 4, count)]
        elif in_registers:
            values = [uc.reg_read(register) for register in (ECX, EDX)[:count]]
        else:
            values = self.memory.words(esp + 4, count)
        self.pending.setdefault(thread, []).append(0 if in_registers or caller_takes_off else 4 * count)
        return 'ask', thread, name, values

    def read(self, address, size):
        """Reads memory, also that which is not shared."""
        place = self.memory.place(address, size)
        return self.memory.bytes[place:place + size] if place is not None else bytes(self.uc.mem_read(address, size))

    def callback(self, number):
        """The address of a function of the game."""
        return CALLBACKS + 16 * number

    def close(self):
        pass
