"""The console for the runs of the voice engine: made-up headsets, codecs and a sound library, and a title that is told what the engine has for it."""
import struct

from beside import AT, MEMORY_OF_THE_GAME
from console_memory import STACK_SIZE, STACKS
from headsets import FIRST_OF_HALF, METHODS, Headsets
from made_up_codecs import Codecs
from runs import Console, Hardware
from sound_library import FIRST_METHOD, STREAM_METHODS, SoundLibrary
from system_kernel import SystemKernel

TITLE_METHODS = ('packet_ready', 'device_changed', 'unknown_08', 'microphone_data', 'mail_recorded', 'mail_stopped')
FIRST_OF_TITLE = 20                                    # number of the first of them, as a function of the game
FREQUENCY = 733333333                                  # of the processor's counter


class VoiceKernel(Headsets, SoundLibrary, Codecs, SystemKernel):
    """The kernel with headsets, a sound library, codecs, and what else the engine calls."""
    also = (*Headsets.also, *SoundLibrary.also, *Codecs.also, 'QueryPerformanceCounter', 'QueryPerformanceFrequency')
    caller_takes_off = 'chat_codec_encode_16khz', 'chat_codec_decode'

    def __init__(self, console, tell, **setup):
        super().__init__(console, tell, **setup)
        self.prepare_headsets()
        self.prepare_sound()
        self.prepare_codecs()

    def QueryPerformanceCounter(self, out):
        """How often the processor's counter has counted. It is one count behind a whole millisecond, so that rounding shows."""
        self.memory.write(out, struct.pack('<Q', self.now * FREQUENCY // 10_000_000 % (1 << 62) - 1))
        return 1

    def QueryPerformanceFrequency(self, out):
        """How often it counts in a second."""
        self.memory.write(out, struct.pack('<Q', FREQUENCY))
        return 1

    def KeSaveFloatingPointState(self, state):
        """Saves the registers for floating point numbers, for a deferred call that uses them."""
        return 0

    def KeRestoreFloatingPointState(self, state):
        """Puts them back."""
        return 0

    def MmCreateKernelStack(self, size, debug):
        """Memory for a stack. Returns its upper end. It is that of the last thread, which nobody uses here: what is on it is not compared."""
        return sum(STACKS) - STACK_SIZE // 2

    def MmDeleteKernelStack(self, base, limit):
        """Gives it back."""


class SoundHardware(Hardware):
    """What plays and records by itself, a millisecond at a time: the headsets, and the sound processor."""
    works = True

    def frame(self):
        self.console.kernel.headsets_millisecond()
        self.console.kernel.play_millisecond()


COUNTS = 1, 1, 2, 2, 3, 1, 1                           # how many arguments each of STREAM_METHODS and of METHODS has, with the object


class VoiceConsole(Console):
    kernel, hardware = VoiceKernel, SoundHardware
    others = {**MEMORY_OF_THE_GAME, **{name: AT[name] for name in VoiceKernel.also}}
    callbacks = {**{first + i: count for first in (FIRST_METHOD, FIRST_OF_HALF) for i, count in enumerate(COUNTS)},
                 **{FIRST_OF_TITLE + i: count for i, count in enumerate((4, 3, 4, 5, 4, 2))}}

    def prepare(self):
        """The methods of a stream and of a half of a headset are functions of the game, for the library."""
        for i in range(len(STREAM_METHODS)):
            self.game[FIRST_METHOD + i] = lambda *arguments, i=i: self.kernel.method(i, *arguments)
        for i in range(len(METHODS)):
            self.game[FIRST_OF_HALF + i] = lambda *arguments, i=i: self.kernel.method_of_half(i, *arguments)

    def side_words(self, address, count):
        """Numbers from memory, wherever it is."""
        return struct.unpack(f'<{count}I', self.side.read(address, 4 * count))
