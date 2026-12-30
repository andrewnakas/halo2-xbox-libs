"""The console for the runs of the voice engine: the USB chip with headsets, the made-up sound library, and a title that is told what the engine has for it."""
import struct

from beside import AT
from console_memory import STACK_SIZE, STACKS
from made_up_codecs import CHAT, MAIL, Codecs
from sound_library import FIRST_METHOD, STREAM_METHODS, SoundLibrary
from usb_chip import UsbChip
from usb_console import SIZES, UsbConsole, UsbKernel, UsbRuns

TITLE_METHODS = ('packet_ready', 'device_changed', 'unknown_08', 'microphone_data', 'mail_recorded', 'mail_stopped')
FIRST_OF_TITLE = 20                                    # number of the first of them, as a function of the game
FREQUENCY = 733333333                                  # of the processor's counter
ENGINE = 0x218a                                        # the upper half of the attributes with which the engine asks for memory
# the lower half of these, and what the engine puts there: the tags of include/xhv_lib.h. Everything else are bytes
RECORDS = {0x22: 'void *', 0x23: 'void *', 0x8016: 'c_chat_encoder', 0x8017: 'c_chat_decoder', 0x8019: 'c_local_talker', 0x801a: 'CXHVEngine',
           0x801b: 'c_microphone_input', 0x801c: 'c_remote_talker', 0x8024: 'c_packet_queue', 0x8025: 's_queued_packet', 0x8028: 'c_mail_encoder',
           0x8029: 'c_mail_decoder'}
CHAT_ENCODER, SPURT_TIME = 0x8016, 8                   # the encoders, one for each player here; and where one keeps how long its player speaks already


class VoiceKernel(SoundLibrary, Codecs, UsbKernel):
    """The kernel for USB with a sound library, codecs, and what else the engine calls."""
    also = (*UsbKernel.also, *SoundLibrary.also, *Codecs.also, 'QueryPerformanceCounter', 'QueryPerformanceFrequency')
    caller_takes_off = 'chat_codec_encode_16khz', 'chat_codec_decode'

    def __init__(self, console, tell, **setup):
        super().__init__(console, tell, **setup)
        self.blocks_of_engine = {}                     # the lower half of the attributes -> the blocks that the engine has got with it, in order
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
            self.blocks_of_engine.setdefault(attributes & 0xffff, []).append(address)
        return address

    def MmCreateKernelStack(self, size, debug):
        """Memory for a stack. Returns its upper end. It is that of the last thread, which nobody uses here: what is on it is not compared."""
        return sum(STACKS) - STACK_SIZE // 2

    def MmDeleteKernelStack(self, base, limit):
        """Gives it back."""


class VoiceChip(UsbChip):
    """The USB chip, with whose frames the sound library plays."""

    def frame(self):
        super().frame()
        if hasattr(self.console.kernel, 'streams'):
            self.console.kernel.play_millisecond()


class VoiceConsole(UsbConsole):
    kernel, hardware = VoiceKernel, VoiceChip
    others = {**UsbConsole.others, **{name: AT[name] for name in (*SoundLibrary.also, *CHAT, *MAIL, 'QueryPerformanceCounter', 'QueryPerformanceFrequency')}}
    callbacks = {**UsbConsole.callbacks, **dict(zip(range(FIRST_METHOD, FIRST_METHOD + len(STREAM_METHODS)), (1, 1, 2, 2, 3, 1, 1))),
                 **dict(zip(range(FIRST_OF_TITLE, FIRST_OF_TITLE + len(TITLE_METHODS)), (4, 3, 4, 5, 4, 2)))}

    def prepare(self):
        """The methods of a stream are functions of the game, for the library."""
        super().prepare()
        for i in range(len(STREAM_METHODS)):
            self.game[FIRST_METHOD + i] = lambda *arguments, i=i: self.kernel.method(i, *arguments)

    def side_words(self, address, count):
        """Numbers from memory, wherever it is."""
        return struct.unpack(f'<{count}I', self.side.read(address, 4 * count))


class VoiceRuns(UsbRuns):
    """The runs of the voice engine."""
    sizes = {**SIZES, 'XMemAlloc': 0}
