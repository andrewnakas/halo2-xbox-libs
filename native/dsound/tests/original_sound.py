"""The original sound library in the emulator Unicorn. program.cpp and tune.cpp only know the public functions of the library, so here they are built
around the original, with the same kernel (native/console); see native/tests/around_the_original.py. The made-up sound chip is even
the same machine code on both sides: it runs outside of the emulator, which hands it each access to its registers and shares its memory."""
import ctypes
import functools
import os
import re
import struct
import subprocess

import capstone
import unicorn

import build
from around_the_original import PLACE, AroundTheOriginal, addresses, build_console, original
from beside import CALLBACKS, VARIABLES
from calculating import Calculator

PAGE = 0x1000
SHARED, MESSAGE, MESSAGE_SIZE = 0x50000000, 0x60000000, 0x2000000        # the chip's record, and what a program reads and writes
CHIP_FUNCTIONS = CALLBACKS + 0x800                # addresses for the functions of the chip, 16 bytes each
WINDOW, CODEC = 0xfe800000, 0xfec00000            # where the console shows the registers: APU_BASE, k_codec_base
WINDOW_SIZE = 0x80000                             # k_chip_window_size in chip.h
PROCESSOR_MEMORIES = ((0x30000, 0xf000), (0x50000, 0xf000))       # in the window: memories of the signal processors, which are no registers
CHIP = ('chip.c', 'mixer.c')                      # of native/dsound/console
CALLED = {'chip_go_to': 2, 'chip_interrupts': 0, 'chip_reset': 0, 'chip_sum': 2}     # by the kernel and the programs: with so many arguments


@functools.lru_cache
def chip_library():
    """Builds the chip and the mixer for this computer. Returns the path."""
    folder = os.path.join(build.OUT, 'original-dsound')
    command = [build.compiler_name('clang'), '-O2', '-std=gnu99', '-fPIC', '-w', '-I', os.path.join(build.HERE, 'dsound', 'include')]
    objects = [build.compile_one(path, command, folder) for path in build.console_of('dsound', system=None) if os.path.basename(path) in CHIP]
    path = os.path.join(folder, 'chip.so')
    if not build.is_newer(path, objects):
        build.make([build.compiler_name('clang'), '-shared', *objects, '-lm', '-o', path], path, 'the chip')
    return path


@functools.lru_cache
def program_around_the_original(name):
    """Builds program.cpp ('dsound') or tune.cpp ('tune') with its console. Returns what build_console() gives."""
    known = {**addresses('dsound'), 'g_output_interrupt': VARIABLES['g_output_interrupt'], 'g_chip': SHARED,
             **{function: CHIP_FUNCTIONS + 16 * i for i, function in enumerate(CALLED)}}
    around = [path for path in build.console_of('dsound', system=None) if os.path.basename(path) not in CHIP]
    return build_console('dsound', known, build.programs_of('dsound')[name] + around, name)


class WithSoundChip:
    """What an emulator needs for the original sound library (it also has the methods of in_c/tests/original.py). begin_sound() prepares the library,
    connect_sound_chip() puts a chip under it, and wait_for_chip() lets that go on in the loops that wait for it."""
    own_variables = 0x385740, 0x3873a0            # variables of the library that lie among its code: the first, and the end
    start_up = 0x37daca, 0x37dad5, 0x3808a8, 0x3808b3           # run before the program: they set four references, see s_debug_setup in dsound_lib.h
    waiting = 'c_hardware_buffer::set_position', 'c_hardware_buffer::play_from', 'c_effects::start_image', 'c_effects::commit'       # have empty loops

    def begin_sound(self):
        """Lets the original write its variables, and runs what comes before the program."""
        first, end = self.own_variables
        self.uc.mem_protect(first // PAGE * PAGE, (end - first // PAGE * PAGE + PAGE - 1) // PAGE * PAGE, unicorn.UC_PROT_ALL)
        for function in self.start_up:
            self.call(function)

    def connect_sound_chip(self, library, address, memory_size):
        """Shares the record of the chip, s_chip, with the emulator, where it lies at `address`, and hands the chip what the original writes into its
        registers. library: has the chip; memory_size: of the memory with which the record begins."""
        self.chip = chip = ctypes.CDLL(library)
        place = ctypes.addressof(ctypes.c_uint8.in_dll(chip, 'g_chip'))
        said = subprocess.run(['nm', '-S', chip._name], capture_output=True, text=True, check=True).stdout
        size = int(re.search(r'^\w+ (\w+) B g_chip$', said, re.M)[1], 16)
        self.uc.mem_map_ptr(address, (size + PAGE - 1) // PAGE * PAGE, unicorn.UC_PROT_ALL, ctypes.c_void_p(place))
        for i, (name, count) in enumerate(CALLED.items()):
            function = getattr(chip, name)
            function.restype = ctypes.c_uint32
            self.replace(CHIP_FUNCTIONS + 16 * i, lambda a, function=function, count=count: function(*(ctypes.c_uint32(a(n)) for n in range(count))))
        read, write = chip.chip_read, chip.chip_write
        read.restype = ctypes.c_uint32

        def connect(first, last):
            self.uc.mmio_map(first, last - first, lambda uc, at, size, _: read(ctypes.c_uint32(first + at), size), None,
                             lambda uc, at, size, value, _: write(ctypes.c_uint32(first + at), ctypes.c_uint32(value & 0xffffffff), size), None)
        at = WINDOW
        for offset, size in PROCESSOR_MEMORIES:
            connect(at, WINDOW + offset)
            self.uc.mem_map_ptr(WINDOW + offset, size, unicorn.UC_PROT_ALL, ctypes.c_void_p(place + memory_size + offset))       # s_chip::window
            at = WINDOW + offset + size
        connect(at, WINDOW + WINDOW_SIZE)
        connect(CODEC, CODEC + PAGE)

    def wait_for_chip(self):
        """In the copies of the sources each empty loop calls chip_wait in every round (native/build.py). The original has such loops, too: here the chip
        goes on when one begins its second round."""
        reader = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        running = []                              # the loop that the original is in

        def begin(uc, address, *_):
            if running == [address]:
                self.chip.chip_wait()
            running[:] = [address]

        def end(*_):
            running.clear()
        for name in self.waiting:
            start = addresses('dsound')[name]
            code = list(reader.disasm(original.image.rd(start, original.image.ROWS[start]['n']), start))
            for i, jump in enumerate(code[:-1]):
                back = [c.address for c in code[max(0, i - 3):i]]
                if jump.mnemonic in ('je', 'jne') and jump.op_str.startswith('0x') and int(jump.op_str, 16) in back:
                    head = int(jump.op_str, 16)
                    self.uc.hook_add(unicorn.UC_HOOK_CODE, begin, None, head, head)
                    self.uc.hook_add(unicorn.UC_HOOK_CODE, end, None, code[i + 1].address, code[i + 1].address)


class OriginalSound(WithSoundChip, AroundTheOriginal, Calculator):
    """answer() runs a program on a message."""
    stands_for = 'xapilib', 'bink'

    @staticmethod
    def prepare():
        """Builds what all emulators need, before they start side by side."""
        chip_library()
        for name in ('dsound', 'tune'):
            program_around_the_original(name)

    def __init__(self):
        super().__init__()
        self.begin_sound()
        first, end = self.own_variables
        self.among_the_code = self.read(first, end - first)
        self.uc.mem_map(MESSAGE, MESSAGE_SIZE)
        self.console = b''                        # the program and its console as they are before the first call
        header = open(os.path.join(build.HERE, 'dsound', 'include', 'chip.h'), encoding='utf-8').read()
        self.connect_sound_chip(chip_library(), SHARED, int(re.search(r'#define k_chip_memory_size\s+(\w+)', header)[1], 0))
        self.wait_for_chip()

    def forget(self):
        super().forget()
        if getattr(self, 'console', b''):
            self.write(self.own_variables[0], self.among_the_code)
            self.write(PLACE, self.console)

    def answer(self, message, program='dsound'):
        """Runs a program on a message and returns what it writes. An emulator has room for one program: the first that is asked for."""
        if not self.console:
            self.load_console(program_around_the_original(program), addresses('dsound'))
            self.console = self.read(PLACE, self.console_size)
        room = MESSAGE + (len(message) + 15) // 16 * 16
        self.write(MESSAGE, message)
        for name, value in (('g_message', MESSAGE), ('g_message_end', MESSAGE + len(message)), ('g_answer', room)):
            self.write(self.by_name[name], struct.pack('<I', value))
        self.call(self.by_name['main'])
        return self.read(room, struct.unpack('<I', self.read(self.by_name['g_answer'], 4))[0] - room)
