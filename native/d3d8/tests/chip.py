"""The made-up graphics chip of native/d3d8/chip for the tests: the C code is built for this computer and loaded, and what it tells goes into the list of a run.
Both sides of a comparison use it, each with a chip of its own."""
import ctypes
import functools
import os

import build
from system_kernel import Trouble

FOLDER = os.path.join(build.HERE, 'd3d8', 'chip')
REGISTER, COMMAND, VALUE, JUMP, RETRACE = range(5)      # e_gpu_news
NO_COMMAND = 0xa0030003                                 # the head of a command has none of these bits
TELL = ctypes.CFUNCTYPE(None, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32)
INTERRUPT = ctypes.CFUNCTYPE(None)


@functools.lru_cache
def chip_library():
    """Builds the chip, unless that is done, and loads it."""
    path, source = os.path.join(build.OUT, 'graphics_chip.so'), os.path.join(FOLDER, 'graphics_chip.c')
    if not build.is_newer(path, [source, os.path.join(FOLDER, 'graphics_chip.h')]):
        os.makedirs(build.OUT, exist_ok=True)
        build.make([build.compiler_name('clang'), '-O2', '-std=gnu99', '-fPIC', '-shared', source, '-o', path], path, 'the graphics chip')
    library = ctypes.CDLL(path)
    library.gpu_read.restype = library.gpu_kind_of.restype = ctypes.c_uint32
    return library


class State(ctypes.Structure):
    """The beginning of an s_gpu; the rest is the chip's own."""
    _fields_ = [('memory', ctypes.c_void_p), ('instance', ctypes.c_void_p), ('tell', TELL), ('interrupt', INTERRUPT), ('wait', INTERRUPT),
                ('pace', ctypes.c_uint32), ('reports_errors', ctypes.c_uint32), ('retraces', ctypes.c_uint32), ('flips', ctypes.c_uint32),
                ('time', ctypes.c_uint64), ('trouble', ctypes.c_char_p)]


def parts_of(word):
    """What the head of a command says: how many values follow, whether all go to one method, the subchannel, the method."""
    if word & NO_COMMAND:
        raise Trouble(f'{word:08x} in the push buffer is no command')
    return word >> 18 & 0x7ff, bool(word >> 30 & 1), word >> 13 & 7, word & 0x1ffc


def commands_between(memory, start, end, buffer, with_errors=False):
    """What stands in the push buffer from one physical address to another, along its jumps: gives (subchannel, method, repeated, values). buffer: all
    addresses of the push buffer. A jump out of it leads to recorded commands, and there this ends: they may still be changed before the chip comes.
    with_errors: a dword that is no command is given as (the dword, None, False, [])."""
    count = 0
    while start != end:
        word = memory.read32(0x80000000 | start)
        if word & 3 == 1:
            start = word - 1
            if start not in buffer:
                return
        elif word & NO_COMMAND and with_errors:
            yield word, None, False, []
            start += 4
        else:
            left, repeated, subchannel, method = parts_of(word)
            yield subchannel, method, repeated, [memory.read32(0x80000000 | start + 4 + 4 * i) for i in range(left)]
            start += 4 + 4 * left
        count += 1
        if count > 1_000_000:
            raise Trouble('the library writes in circles')


class Chip:
    """memory: of the console, with its `bytes`. physical, instance: where the memory of the console and that of the chip lie in these. tell: gets each entry
    of the list. interrupt: is called when the chip interrupts the processor. pace, errors: `pace` and `reports_errors` of graphics_chip.h; None = no
    limit."""

    def __init__(self, memory, physical, instance, tell, interrupt, pace=None, errors=False):
        self.library, self.told, self.values, self.raised = chip_library(), tell, None, None
        self.room = ctypes.create_string_buffer(self.library.gpu_size())
        self.state = State.from_buffer(self.room)
        start = ctypes.addressof(ctypes.c_char.from_buffer(memory.bytes))
        self.state.memory, self.state.instance, self.state.pace = start + physical, start + instance, pace or 0
        self.state.reports_errors = errors
        self.state.tell, self.state.interrupt = TELL(self.take), INTERRUPT(self.guarded(interrupt))
        self.library.gpu_start(self.room)

    def guarded(self, function):
        """C cannot pass on an exception: it is kept, and raised when the chip comes back."""
        def call():
            try:
                function()
            except Exception as error:
                self.raised = self.raised or error
        return call

    def take(self, news, a, b, c):
        if news == VALUE:
            self.values.append(a)
        elif news == COMMAND:
            self.values = []
            self.told(('command', a, b, bool(c & 1), self.values))
        else:
            self.told({REGISTER: ('register', a, b, c), JUMP: ('jump', a), RETRACE: ('retrace',)}[news])

    def __getattr__(self, name):
        """retraces, flips and time are those of the chip; pass_time, finish, retrace, go_on, raise_ and kind_of are its functions."""
        if name in ('retraces', 'flips', 'time'):
            return getattr(self.state, name)
        function = getattr(self.library, 'gpu_' + name.rstrip('_'))

        def call(*arguments):
            result = function(self.room, *(ctypes.c_uint32(argument) for argument in arguments))
            if self.raised:
                raise self.raised
            if self.state.trouble:
                raise Trouble(self.state.trouble.decode())
            return result
        setattr(self, name, call)
        return call
