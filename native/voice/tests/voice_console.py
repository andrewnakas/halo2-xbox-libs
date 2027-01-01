"""The console for the runs of the voice engine: the USB chip with headsets, the made-up sound library, and a title that is told what the engine has for it."""
import struct

from beside import AT
from console_memory import PHYSICAL, STACK_SIZE, STACKS
from made_up_codecs import CHAT, MAIL, Codecs
from sound_library import FIRST_METHOD, STREAM_METHODS, SoundLibrary
from system_kernel import FREE
from usb_chip import UsbChip
from usb_console import SIZES, UsbConsole, UsbKernel, UsbRuns

TITLE_METHODS = ('packet_ready', 'device_changed', 'unknown_08', 'microphone_data', 'mail_recorded', 'mail_stopped')
FIRST_OF_TITLE = 20                                    # number of the first of them, as a function of the game
FREQUENCY = 733333333                                  # of the processor's counter
UNUSED_THREAD = 30                                     # no run has so many threads
CODECS, ENGINE = 0x2189, 0x218a                        # the upper half of the attributes with which the codecs and the engine ask for memory
# the lower half of those of the engine, and what it puts there: the tags of include/xhv_lib.h. Everything else are bytes
RECORDS = {0x22: 'void *', 0x23: 'void *', 0x8016: 'c_chat_encoder', 0x8017: 'c_chat_decoder', 0x8019: 'c_local_talker', 0x801a: 'CXHVEngine',
           0x801b: 'c_microphone_input', 0x801c: 'c_remote_talker', 0x8024: 'c_packet_queue', 0x8025: 's_queued_packet', 0x8028: 'c_mail_encoder',
           0x8029: 'c_mail_decoder'}
CHAT_ENCODER, SPURT_TIME = 0x8016, 8                   # the encoders, one for each player here; and where one keeps how long its player speaks already


class VoiceKernel(SoundLibrary, Codecs, UsbKernel):
    """The kernel for USB with a sound library, codecs, and what else the engine calls."""
    also = (*UsbKernel.also, *SoundLibrary.also, *Codecs.also, 'QueryPerformanceCounter', 'QueryPerformanceFrequency', 'malloc', 'free_block')
    caller_takes_off = 'malloc', 'free_block', 'chat_codec_encode_16khz', 'chat_codec_decode'
    taken = codec_memory = 0                           # bytes that `malloc` and XMemAlloc have given to the codecs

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
        """Memory for a library. That of the two codecs is not compared: what they calculate in it on the way differs from what the original leaves there (the
        tests of xvoice compare what comes out). It lies where the note of changes does not look, behind all other memory for the chips."""
        if attributes >> 16 != CODECS:
            address = super().XMemAlloc(size, attributes)
            if attributes >> 16 == ENGINE and attributes & 0xffff in RECORDS:
                self.memory.holds_records(address, size, RECORDS[attributes & 0xffff])
                self.blocks_of_engine.setdefault(attributes & 0xffff, []).append(address)
            return address
        address = PHYSICAL[0] + PHYSICAL[1] // 2 + self.codec_memory
        self.codec_memory += size + 31 & ~31
        self.memory.write(address, bytes([FREE]) * size)
        return address

    def XMemFree(self, address, attributes):
        """Gives it back. That of the codecs is not used again."""
        if attributes >> 16 != CODECS:
            super().XMemFree(address, attributes)

    def malloc(self, size):
        """Memory from the heap of the C library, which the tables of the codec's transform have. The C version of these gives them another order; so they lie
        on the stack of a thread that is not there, where nothing is compared."""
        address = STACKS[0] + UNUSED_THREAD * STACK_SIZE + self.taken
        self.taken += size + 15 & ~15
        return address

    def free_block(self, address):
        """Gives it back."""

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


# methods of a mode, by the names of native/voice/console/voice_functions.cpp. In the original those that only fail share their code, by the bytes of their
# arguments
MODE_METHODS = {'mode_register_remote': 0x3330fd, 'mode_get_remotes': 0x333128, 'mode_submit_packets': 0x333110, 'mode_is_talking': 0x33310b,
                'mode_set_mixbin_volumes': 0x333120, 'mode_unknown_40': 0x333118, 'chat_mode_set_mixbin_volumes': 0x333b3e,
                'mode_unregister_remote': 0x3330fd, 'mode_set_mixbin_mapping': 0x333110, 'mode_set_playback_priority': 0x333110,
                'mode_set_max_streams': 0x333118, 'mode_set_voice_mask': 0x333128, 'mode_stop_mail': 0x333128, 'mode_record_mail': 0x333120,
                'mode_play_mail': 0x333120, 'inactive_mode_check_enabled': 0x33325b}


class VoiceConsole(UsbConsole):
    kernel, hardware = VoiceKernel, VoiceChip
    addresses = {**UsbConsole.addresses, **MODE_METHODS}
    places = {**UsbConsole.places, **{name: 'ecx' + ' stack' * 6 for name in MODE_METHODS}}
    others = {**UsbConsole.others, 'malloc': AT['malloc'], 'free_block': AT['free'],
              **{name: AT[name] for name in (*SoundLibrary.also, 'QueryPerformanceCounter', 'QueryPerformanceFrequency')}}
    quiet = *UsbConsole.quiet, 'malloc', 'free_block'

    callbacks = {**UsbConsole.callbacks, **dict(zip(range(FIRST_METHOD, FIRST_METHOD + len(STREAM_METHODS)), (1, 1, 2, 2, 3, 1, 1))),
                 **dict(zip(range(FIRST_OF_TITLE, FIRST_OF_TITLE + len(TITLE_METHODS)), (4, 3, 4, 5, 4, 2)))}

    def __init__(self, program, reference, log=None, **setup):
        if not setup.get('real_codecs'):               # else the original has its own
            self.others = {**self.others, **{name: AT[name] for name in (*CHAT, *MAIL)}}
        super().__init__(program, reference, log, **setup)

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
