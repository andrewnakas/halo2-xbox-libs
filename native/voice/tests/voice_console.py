"""The console for the runs of the voice engine: made-up headsets, codecs and a sound library, and a title that is told what the engine has for it."""
import struct

from beside import AT, MEMORY_OF_THE_GAME
from console_memory import GAME, HEAP, PHYSICAL, STACK_SIZE, STACKS
from headsets import FIRST_OF_HALF, METHODS, Headsets
from made_up_codecs import Codecs
from runs import Console, Hardware, Runs
from sound_library import FIRST_METHOD, STREAM_METHODS, SoundLibrary
from system_kernel import SystemKernel

TITLE_METHODS = ('packet_ready', 'device_changed', 'unknown_08', 'microphone_data', 'mail_recorded', 'mail_stopped')
FIRST_OF_TITLE = 20                                    # number of the first of them, as a function of the game
FREQUENCY = 733333333                                  # of the processor's counter
ENGINE = 0x218a                                        # the upper half of the attributes with which the engine asks for memory
# the lower half of these, and what the engine puts there: the tags of include/xhv_lib.h. Everything else are bytes
RECORDS = {0x22: 'void *', 0x23: 'void *', 0x8016: 'c_chat_encoder', 0x8017: 'c_chat_decoder', 0x8019: 'c_local_talker', 0x801a: 'CXHVEngine',
           0x801b: 'c_microphone_input', 0x801c: 'c_remote_talker', 0x8024: 'c_packet_queue', 0x8025: 's_queued_packet', 0x8028: 'c_mail_encoder',
           0x8029: 'c_mail_decoder'}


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

    def XMemAlloc(self, size, attributes):
        """Memory for a library. The engine says with each request whom it is for."""
        address = super().XMemAlloc(size, attributes)
        if attributes >> 16 == ENGINE and attributes & 0xffff in RECORDS:
            self.memory.holds_records(address, size, RECORDS[attributes & 0xffff])
        return address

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
        if self.side.is_whole:
            self.log.append(WITH_64_BITS)
        for i in range(len(STREAM_METHODS)):
            self.game[FIRST_METHOD + i] = lambda *arguments, i=i: self.kernel.method(i, *arguments)
        for i in range(len(METHODS)):
            self.game[FIRST_OF_HALF + i] = lambda *arguments, i=i: self.kernel.method_of_half(i, *arguments)

    def side_words(self, address, count):
        """Numbers from memory, wherever it is."""
        return struct.unpack(f'<{count}I', self.side.read(address, 4 * count))


# ---- how the builds with 64 bits are compared

WITH_64_BITS = 'note', 'addresses have 64 bits'        # the first entry of the list of such a build
OF_THE_LIBRARY = 0x4c494252                            # stands for each address in memory that the library has for itself


def as_seen_from_outside(log):
    """What a build with 64 bits has in common with the original: all that the engine says to the title, to the headsets, to the sound library, to the codecs and
    to the kernel. Its records are longer, so each block of its memory lies elsewhere. What it keeps there is left out, and an address of it is only known to
    be one."""
    def value(number):
        return OF_THE_LIBRARY if isinstance(number, int) and (HEAP[0] <= number < GAME or PHYSICAL[0] <= number < sum(PHYSICAL)) else number
    for entry in log:
        kind, *rest = entry
        if kind == 'memory' and GAME <= rest[0] < PHYSICAL[0]:
            for at in range(0, len(rest[1]), 4):
                yield kind, rest[0] + at, value(int.from_bytes(rest[1][at:at + 4], 'little')).to_bytes(4, 'little')
        elif kind in ('kernel', 'call'):
            name, values = rest
            yield kind, name, tuple(map(value, values[name == 'XMemAlloc':]))      # without the size of what lies there
        elif kind == 'result':
            yield kind, value(rest[0])
        elif kind != 'memory' and entry != WITH_64_BITS:
            yield entry


class VoiceRuns(Runs):
    """The runs of the voice engine."""

    def compare(self, ours, theirs):
        if WITH_64_BITS in (ours[0], theirs[0]):
            ours, theirs = (list(as_seen_from_outside(log)) for log in (ours, theirs))
        return super().compare(ours, theirs)
