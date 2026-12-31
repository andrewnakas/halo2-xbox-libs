"""The made-up title with the code of the original in place of the libraries, in the emulator Unicorn. The title and its console are built a second time, so
that they and the original can call each other (native/tests/around_the_original.py). The network and the online library are treated as in
native/xnet/tests/original_console.py, the sound library as in native/dsound/tests/original_sound.py, and the graphics library as in
native/d3d8/tests/graphics_console.py.

Both chips are the same machine code on both sides: they run outside of the emulator, which hands them each access to their registers and shares the memory
of the console with them. When a chip interrupts, or waits, the emulator runs the function of our console for that in the middle of whatever the original is
doing."""
import ctypes
import functools
import os
import shutil
import struct
import tempfile

import unicorn
from unicorn import x86_const as x86

import build
import original_console
from around_the_original import addresses, build_console, original
from beside import AT, CALLBACKS
from chip import INTERRUPT, TELL, State
from game_side import IN_REGISTERS, KNOWN, copy_sources
from original_sound import WithSoundChip

CHIPS = ('dsound/console/chip.c', 'dsound/console/mixer.c', 'd3d8/chip/graphics_chip.c', 'title/console/graphics_log.c')       # outside of the emulator
# what the console asks of them: name -> how many arguments. The first one of a gpu_ function is the chip, which is ours here
CALLED = {'chip_go_to': 1, 'chip_interrupts': 0, 'chip_reset': 0,
          'gpu_start': 1, 'gpu_read': 3, 'gpu_write': 4, 'gpu_pass_time': 1, 'gpu_retrace': 1, 'gpu_go_on': 2, 'gpu_interrupts': 1,
          'graphics_log_take': 2, 'graphics_log_tell': 4, 'map_registers': 2, 'watch_memory': 3}
STUBS = CALLBACKS + 0x800                                       # addresses for these functions, 16 bytes each
MEMORY, MEMORY_AGAIN, INSTANCE = 0x80000000, 0xf0000000, 0xfd700000          # as native/title/console/devices.h has them
MEMORY_SIZE, INSTANCE_SIZE = 0x4000000, 0x100000
REGISTERS, REGISTERS_SIZE, QUEUE_REGISTERS, QUEUE_REGISTERS_SIZE = 0xfd000000, 0x700000, 0xfd800000, 0x10000
PAGE = 4096
CLOCK = AT['s_miniport::read_processor_clock']                    # one instruction of the processor, in place of which our console is called
FREE_BELOW = 0x1000                                             # bytes that are left free below the stack of the code that was interrupted


@functools.lru_cache
def chips_library():
    """Builds the chips for this computer. Returns the path."""
    folder = os.path.join(build.OUT, 'original-title')
    includes = [word for part in ('dsound/include', 'dsound/console', 'd3d8/chip', 'title/console') for word in ('-I', os.path.join(build.HERE, part))]
    layout = [option for option in build.LIBRARIES['title'].layout if not option.startswith('-Dk_chip_has_a_place')]      # connect_sound_chip gives it one
    command = [build.compiler_name('clang'), '-O2', '-std=gnu99', '-fPIC', '-w', *layout, *includes]
    objects = [build.compile_one(os.path.join(build.HERE, path), command, folder) for path in CHIPS]
    path = os.path.join(folder, 'chips.so')
    if not build.is_newer(path, objects):
        build.make([build.compiler_name('clang'), '-shared', *objects, '-lm', '-o', path], path, 'the chips')
    return path


def console_around_the_original(library):
    """Builds the title and its console for an OriginalConsole. Returns what build_console() gives."""
    chips_library()
    folder = os.path.join(build.OUT, 'original-title')
    outside = [os.path.join(build.HERE, path) for path in CHIPS]
    known = {**addresses('xnet'), **KNOWN, 'g_chip': MEMORY, **{name: STUBS + 16 * i for i, name in enumerate(CALLED)}}
    return build_console(library, known, [path for path in build.console_of(library, system=None) if path not in outside] + copy_sources(folder), places=IN_REGISTERS)


class OriginalConsole(WithSoundChip, original_console.OriginalConsole):
    """It has the methods of a NativeConsole. built: from console_around_the_original()."""

    def __init__(self, built):
        super().__init__(built)
        self.trouble = None
        self.begin_sound()
        with tempfile.TemporaryDirectory() as folder:           # a copy, because two consoles would share the variables of one library
            self.connect_sound_chip(shutil.copy(chips_library(), folder), MEMORY, MEMORY_SIZE)
        self.wait_for_chip()
        self.connect_graphics_chip()
        self.connect_functions()

    # ---- the graphics chip

    def connect_graphics_chip(self):
        """Puts the chip under the original: the memory of the console a second time, the instance memory, the registers. And what else the graphics library
        does with the processor itself: ports, its clock, the debugger."""
        uc, chips = self.uc, self.chip
        memory = ctypes.addressof(ctypes.c_uint8.in_dll(chips, 'g_chip'))
        self.instance = ctypes.create_string_buffer(INSTANCE_SIZE + 0x1000)
        instance = ctypes.addressof(self.instance) + 0xfff & ~0xfff
        uc.mem_map_ptr(MEMORY_AGAIN, MEMORY_SIZE, unicorn.UC_PROT_ALL, ctypes.c_void_p(memory))
        uc.mem_map_ptr(INSTANCE, INSTANCE_SIZE, unicorn.UC_PROT_ALL, ctypes.c_void_p(instance))
        self.room = ctypes.create_string_buffer(chips.gpu_size())
        self.gpu = State.from_buffer(self.room)
        self.gpu.memory, self.gpu.instance = memory, instance
        self.gpu.tell = TELL(ctypes.cast(chips.graphics_log_tell, ctypes.c_void_p).value)
        self.callbacks = [INTERRUPT(lambda name=name: self.in_between(name)) for name in ('run_interrupts', 'graphics_wait_for_display')]
        self.gpu.interrupt, self.gpu.wait = self.callbacks
        for start, size in (REGISTERS, REGISTERS_SIZE), (QUEUE_REGISTERS, QUEUE_REGISTERS_SIZE):
            uc.mmio_map(start, size, lambda uc, at, size, first: self.in_between('register_read', first + at, size), start,
                        lambda uc, at, size, value, first: self.in_between('register_written', first + at, size, value), start)
        second_half = lambda: self.gpu.retraces & 1             # noqa: E731
        uc.hook_add(unicorn.UC_HOOK_INSN, lambda *_: second_half() << 5, None, 1, 0, x86.UC_X86_INS_IN)
        uc.hook_add(unicorn.UC_HOOK_INSN, lambda *_: None, None, 1, 0, x86.UC_X86_INS_OUT)
        uc.hook_add(unicorn.UC_HOOK_INTR, lambda *_: None)
        self.write(CLOCK, b'\xe9' + struct.pack('<i', self.by_name['read_processor_clock'] - CLOCK - 5))
        self.reach.leave_out(CLOCK)

    def in_between(self, name, *arguments):
        """Runs a function of our console while the original is in the middle of something: below its stack, and with all registers put back."""
        uc = self.uc
        if self.trouble or self.gpu.trouble:                    # nothing goes on anymore
            uc.emu_stop()
            return 0
        before, esp = uc.context_save(), (uc.reg_read(x86.UC_X86_REG_ESP) - FREE_BELOW & ~15) - 4 * len(arguments) - 4
        uc.mem_write(esp, struct.pack(f'<{len(arguments) + 1}I', original.RETURN, *(value & 0xffffffff for value in arguments)))
        uc.reg_write(x86.UC_X86_REG_ESP, esp)
        uc.reg_write(x86.UC_X86_REG_FPCW, original.CONTROL_WORD)
        try:
            uc.emu_start(self.by_name[name], original.RETURN)
        except Exception as error:                              # C, from which this was called, cannot pass it on
            self.trouble = f'{name}: {error} at {uc.reg_read(x86.UC_X86_REG_EIP):x}'
            uc.emu_stop()
        result = uc.reg_read(x86.UC_X86_REG_EAX)
        uc.context_restore(before)
        return result

    # ---- the functions that are outside

    def connect_functions(self):
        chips = self.chip

        def outside(name, count):
            function = getattr(chips, name)
            function.restype = ctypes.c_uint32

            def answer(argument):
                given = [ctypes.c_uint32(argument(i)) for i in range(count)]
                return function(*([self.room, *given[1:]] if name.startswith('gpu_') else given))
            return answer

        def take_log(argument):
            data = ctypes.create_string_buffer(argument(1))
            size = chips.graphics_log_take(data, ctypes.c_uint32(len(data)))
            self.write(argument(0), data.raw[:size])
            return size

        own = {'graphics_log_take': take_log,
               'watch_memory': lambda argument: self.watch(argument(0), argument(1), argument(2) & 0xff), 'map_registers': lambda argument: 1}
        for i, (name, count) in enumerate(CALLED.items()):
            self.replace(STUBS + 16 * i, own.get(name) or outside(name, count))

    def watch(self, address, size, on):
        """Tells our console of each look at this piece of the memory. Its page becomes one of registers, because in the middle of a look at ordinary memory
        the emulator must not run anything else."""
        page = address // PAGE * PAGE
        place = ctypes.addressof(ctypes.c_uint8.in_dll(self.chip, 'g_chip')) + page - MEMORY

        def read(uc, at, length, _):
            if 0 <= page + at - address < size:
                self.in_between('memory_looked_at', address)
            return int.from_bytes(ctypes.string_at(place + at, length), 'little')

        def write(uc, at, length, value, _):
            ctypes.memmove(place + at, value.to_bytes(8, 'little', signed=value < 0), length)
        self.uc.mem_unmap(page, PAGE)
        if on:
            self.uc.mmio_map(page, PAGE, read, None, write, None)
        else:
            self.uc.mem_map_ptr(page, PAGE, unicorn.UC_PROT_ALL, ctypes.c_void_p(place))

    def order(self, name, *arguments):
        try:
            return super().order(name, *arguments)
        finally:
            if self.trouble or self.gpu.trouble:
                raise RuntimeError(self.trouble or self.gpu.trouble.decode()) from None
