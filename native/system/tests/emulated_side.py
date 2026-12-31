"""The original library in the emulator Unicorn, with the same methods as NativeSide. Its machine code is read in place from the executable (RETAIL_XBE),
through tools/image.py; nothing of it is written anywhere.

Where the library calls a function that the test answers for, the emulator finds the instruction hlt and stops. So there is one for each function of the
kernel, for each of the game, for each function of another library that is not to run here, and one to which a function that the test has called returns.

A chip can interrupt the processor while the library reads or writes one of its registers. An emulator cannot run something else in the middle of an
instruction and then be stopped in the usual way. So a second one, which has the same memory, runs what is called then."""
import ctypes
import mmap
import struct

import capstone
import unicorn
from unicorn import x86_const as x86

import beside                                      # native/tests/beside.py
from beside import IMPORTS, original
from console_memory import CALLBACKS, KERNEL, PROCESSOR, STACK_SIZE, STACKS, STORAGE, Memory, Sameness
from native_side import Side
from system_kernel import DATA

HALT = b'\xf4'                                         # the instruction hlt
RETURN = 0x3fff0000                                     # where every function returns to that the test has called
PAGES = 0x3fff0000, 0x4000                              # with RETURN and the functions of the kernel
SEGMENTS = PROCESSOR[0] + 0x800                         # the table of the segments
IMAGE = original.IMAGE_FIRST + 0x1000, original.IMAGE_END - original.IMAGE_FIRST - 0x1000      # behind its header, which is made up
ROOM = 0x400                                            # bytes that are left free below the code that was interrupted
LONGEST = 0x1000                                        # bytes of a function in which an instruction is looked for
FULL = ('eax', 'ebx', 'ecx', 'edx', 'esi', 'edi', 'ebp')
REGISTERS = {name: getattr(x86, 'UC_X86_REG_' + name.upper()) for name in (*FULL, 'al', 'dx')}
ESP, EIP, EAX, ECX = x86.UC_X86_REG_ESP, x86.UC_X86_REG_EIP, x86.UC_X86_REG_EAX, x86.UC_X86_REG_ECX


class EmulatedSide(Side):
    """hardware: as for NativeSide. kernel: the names of its functions. console: a Console, see runs.py, which says how each function gets its arguments, which
    functions and which instructions the test carries out, and what runs first. variables: as map_of has them for a native program; only these are
    compared."""

    def __init__(self, hardware, kernel, console, variables):
        self.hardware, self.convention, self.variables = hardware, console, variables
        self.sameness = Sameness({})
        self.memory = Memory([IMAGE, PAGES, (CALLBACKS, 0x1000), *hardware.memory_at], mirrors=hardware.mirrors_at)
        self.further = []                              # more memory, such as that of a program beside the original: (address, its bytes)
        self.asked = {CALLBACKS + 16 * number: ('callback', number) for number in range(64)}      # address where the emulator stops -> what is asked for
        self.instructions = {}                         # address of one that the test carries out -> its length, registers with its arguments, for its result
        self.watched = {}                              # address of memory of which the chips are told -> its size
        self.hooks = {}                                # (emulator, such an address) -> what it needs to stop that
        self.reaches = []                              # for each emulator what marks where it has been, see Reach in original.py
        self.trouble = None                            # what went wrong while the emulator had called a chip
        self.thread = 0
        self.contexts = {}                             # thread -> its registers while another one runs
        self.calls = {}                                # thread -> for each call that has not come back: the registers before, and esp after it
        self.pending = {}                              # thread -> for each question that waits for its answer: how many bytes it takes off
        self.frames = {}                               # thread -> its list of exception frames, which fs:[0] has for the one that runs
        self.load_program()
        self.emulators = [self.new_emulator()]         # the usual one, and that for what a chip calls
        self.uc = self.emulators[0]                    # the one that runs
        self.connect_kernel(kernel)
        self.replace_code(console.others, console.instructions)
        for address in console.first:
            self.run_at_start(address)

    def load_program(self):
        """Puts the program into memory, and what stands at the addresses where the emulator has to stop. All segments begin at 0, but fs begins at
        PROCESSOR."""
        for name, address, size, _, _ in original.image.SECS:
            self.memory.write(address, original.image.rd(address, size))
        for start, size in (PAGES, (CALLBACKS, 0x1000)):
            self.memory.write(start, HALT * size)

        def entry(base, access):
            return struct.pack('<Q', 0xffff | (base & 0xffffff) << 16 | access << 40 | 0xcf << 48 | (base >> 24) << 56)
        self.memory.write(SEGMENTS, bytes(8) + entry(0, 0x9b) + entry(0, 0x93) + entry(PROCESSOR[0], 0x93))
        self.memory.write32(PROCESSOR[0], 0xffffffff)  # the list of exception frames is empty

    def new_emulator(self):
        """Makes an emulator. It works on the bytes of `memory` themselves; reading or writing a register of a chip calls `hardware`."""
        uc = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
        places = [(start, end - start, self.memory.bytes, start + shift) for start, end, shift in self.memory.regions]
        for start, size, data, at in [*places, *((start, len(data), data, 0) for start, data in self.further)]:
            uc.mem_map_ptr(start, size, unicorn.UC_PROT_ALL, ctypes.addressof(ctypes.c_char.from_buffer(data, at)))
        for start, size in self.hardware.registers_at:
            uc.mmio_map(start, size, lambda uc, at, size, start: self.call_chip(self.hardware.read, start + at, size), start,
                        lambda uc, at, size, value, start: self.call_chip(self.hardware.write, start + at, size, value), start)
        uc.reg_write(x86.UC_X86_REG_GDTR, (0, SEGMENTS, 31, 0))
        for name, selector in (('CS', 8), ('SS', 16), ('DS', 16), ('ES', 16), ('FS', 24)):
            uc.reg_write(getattr(x86, 'UC_X86_REG_' + name), selector)
        for address, size in self.watched.items():
            self.watch_in(uc, address, size)
        self.reaches.append(original.Reach(uc))
        for address in self.asked:
            self.reaches[-1].leave_out(address)
        return uc

    def add_memory(self, address, size):
        """More memory, for a program beside the original."""
        self.further.append((address, mmap.mmap(-1, size)))
        for uc in self.emulators:
            uc.mem_map_ptr(address, size, unicorn.UC_PROT_ALL, ctypes.addressof(ctypes.c_char.from_buffer(self.further[-1][1])))

    def call_chip(self, function, *arguments):
        """Calls a function of the chips from within the emulator. What the chips call then runs in the other one, below the same stack. The emulator would
        only say that it was stopped if something went wrong: so that is kept."""
        outer = self.uc
        if len(self.emulators) == 1:
            self.emulators.append(self.new_emulator())
        self.uc = self.emulators[1]
        self.uc.reg_write(ESP, outer.reg_read(ESP))
        try:
            return function(*arguments) or 0
        except Exception as error:
            self.trouble = self.trouble or error
            outer.emu_stop()
            return 0
        finally:
            self.uc = outer

    def connect_kernel(self, kernel):
        """Writes the addresses of the kernel's functions and variables into the program's table of them."""
        for number, name in enumerate(kernel):
            self.asked[KERNEL + 16 * number] = name, None
            if name in IMPORTS:
                self.memory.write32(IMPORTS[name], KERNEL + 16 * number)
        for name, address in DATA.items():
            if name in IMPORTS:
                self.memory.write32(IMPORTS[name], address)

    def replace_code(self, others, instructions):
        """Has the emulator stop where a function or an instruction stands that the test carries out."""
        for name, address in others.items():
            self.asked[address] = name, None
            self.memory.write(address, HALT)
            self.reaches[0].leave_out(address)
        for function, words, name, places, results in instructions:
            address, length = self.find_instructions(function, words.split())
            self.asked[address] = name, None
            self.instructions[address] = length, places, results
            self.uc.mem_write(address, HALT)

    def find_instructions(self, function, words):
        """Where the first row of instructions with these names stands in a function, and how many bytes it takes."""
        row = []
        for i in capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32).disasm(self.read(function, LONGEST), function):
            row = [*row, i][-len(words):]
            if [one.mnemonic for one in row] == words:
                return row[0].address, sum(one.size for one in row)
        raise ValueError(f'{function:06x} has no {" ".join(words)}')

    def run_at_start(self, address):
        """Runs a function that comes before all others."""
        self.begin(0, address, ())
        while (event := self.event())[0] != 'done':
            if event[2] != 'atexit':                   # what is to be done at the end of the program: here nobody does it
                raise original.Fault(f'{address:06x} asks for {event[2]}')
            self.answer(0, 0)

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
        for register in FULL:
            uc.reg_write(REGISTERS[register], 0x55555555)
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
        return address or beside.AT[target], places, 0 if target in self.convention.leaves_arguments else 4 * places.count('stack')

    def answer(self, thread, value):
        """The same."""
        self.change_thread(thread)
        uc, taken = self.uc, self.pending[thread].pop()
        esp, value = uc.reg_read(ESP), value or 0
        if isinstance(taken, tuple):                   # an instruction: it goes on behind it
            behind, results = taken
            for i, register in enumerate(results):
                uc.reg_write(REGISTERS[register], value >> 32 * i & 0xffffffff)
            uc.reg_write(EIP, behind)
            return
        uc.reg_write(EAX, value & 0xffffffff)
        uc.reg_write(EIP, self.memory.read32(esp))
        uc.reg_write(ESP, esp + 4 + taken)

    def event(self):
        """The same. The emulator runs until it finds a HALT, and where that stands says what has happened."""
        uc, thread = self.uc, self.thread
        try:
            uc.emu_start(uc.reg_read(EIP), 0xffffffff)
        except unicorn.UcError as error:
            raise original.Fault(f'{error} at {uc.reg_read(EIP):x}, in {self.calls[thread][-1][2]:06x}') from None
        if self.trouble:
            raise self.trouble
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
        if at in self.instructions:
            length, places, results = self.instructions[at]
            self.pending.setdefault(thread, []).append((at + length, results))
            return 'ask', thread, name, [uc.reg_read(REGISTERS[place]) for place in places]
        count, registers, caller_takes_off = self.convention.of_kernel(name)
        if number is not None:                         # a function of the game: its number comes first. front: the arguments that are not on the stack
            count = self.convention.callbacks[number]
            front = [uc.reg_read(ECX)] if number in self.convention.methods else []
        else:
            front = [uc.reg_read(REGISTERS[register]) for register in registers[:count]]
        count -= len(front)
        values = [*([] if number is None else [number]), *front, *self.memory.words(esp + 4, count)]
        self.pending.setdefault(thread, []).append(0 if caller_takes_off else 4 * count)
        return 'ask', thread, name, values

    def read(self, address, size):
        """Reads memory, also that which is not shared."""
        place = self.memory.place(address, size)
        return self.memory.bytes[place:place + size] if place is not None else bytes(self.uc.mem_read(address, size))

    def watch(self, address, size, on):
        """The same as in NativeSide."""
        if on:
            self.watched[address] = size
            for uc in self.emulators:
                self.watch_in(uc, address, size)
        else:
            del self.watched[address]
            for uc in self.emulators:
                uc.hook_del(self.hooks.pop((uc, address)))

    def watch_in(self, uc, address, size):
        """Does so in one of the emulators."""
        self.hooks[uc, address] = uc.hook_add(unicorn.UC_HOOK_MEM_READ, lambda *_: self.call_chip(self.hardware.looked_at, address) and None, None, address,
                                              address + size - 1)

    def close(self):
        pass
