"""Made-up codecs for the voice engine. The real ones calculate with floats, and what they make is equal on both sides only within limits (the tests of xvoice);
these here keep how loud the voice is, so that the engine around them can be compared bit by bit. With the setup `real_codecs` they step aside."""
import functools
import struct

LET_THE_CODEC = 0x434f4445                             # k_let_the_codec in native/voice/console/codecs.cpp
NOTHING_LEFT, FAILED = 4, 0x80004005                   # k_wmav_nothing_left: the packet, or the whole mail, is used up; and k_wmav_fail
OUT_OF_MEMORY = 0x8007000e
BLOCK_SAMPLES = 1920                                   # of a mail: 240 milliseconds in each block
CHAT = ('chat_encoder_open', 'chat_encoder_close', 'chat_decoder_open', 'chat_decoder_close', 'chat_codec_encode_16khz', 'chat_codec_decode',
        'chat_codec_make_voice_effect')
MAIL = ('speech_encoder_create', 'speech_encoder_set_up', 'speech_encoder_encode', 'speech_encoder_flush', 'speech_encoder_delete', 'speech_decoder_create',
        'speech_decoder_init', 'speech_decoder_begin_flush', 'speech_decoder_decode', 'speech_decoder_get_samples', 'speech_decoder_delete')


def peaks(data, count):
    """How loud each of `count` equal parts of the samples is, from 0 to 255."""
    samples = struct.unpack(f'<{len(data) // 2}h', data)
    part = len(samples) // count
    return bytes(max(abs(value) for value in samples[i * part:(i + 1) * part]) >> 7 for i in range(count))


def buzz(levels, count):
    """Samples that are as loud: `count` for each level, up and down."""
    return b''.join(struct.pack('<h', (level << 7) - 1 if i // 8 % 2 else -(level << 7)) for level in levels for i in range(count))


def made_up(function):
    """Marks a method that stands for a function of a codec: with the setup `real_codecs` the codec does the work itself."""
    @functools.wraps(function)
    def answer(self, *arguments):
        if function.__name__ == self.failing:
            return FAILED
        return LET_THE_CODEC if self.setup.get('real_codecs') else function(self, *arguments)
    return answer


class Codecs:
    """Part of a kernel. All functions return 0 if nothing went wrong."""
    also = (*CHAT, *MAIL)
    failing = ''                                       # the name of the method that fails now

    def let_fail(self, function):
        """From now on this function of a codec fails, by its name; '' = none does. Those that share a method here fail together."""
        self.failing = getattr(type(self), function).__name__ if function else ''

    def prepare_codecs(self):
        """Before the first call."""
        self.codecs = {}                               # address of a codec -> what it still holds: samples, the length of a block
        self.decoded = []
        self.last_effect = None
        self.last_codec = 0x60000000

    def new_codec(self, out):
        """`out` gets the address of a codec that holds nothing yet, if there is memory for one."""
        if not self.has_room():
            return OUT_OF_MEMORY
        self.last_codec += 0x100
        self.codecs[self.last_codec] = [b'', 0]
        self.memory.write(out, struct.pack('<I', self.last_codec))
        return 0

    @made_up
    def open_codec(self, out, unused):
        """Makes an encoder or a decoder."""
        return self.new_codec(out)

    chat_encoder_open = chat_decoder_open = open_codec

    @made_up
    def close_codec(self, codec):
        """Frees one."""
        return 0

    chat_encoder_close = chat_decoder_close = speech_encoder_delete = speech_decoder_delete = close_codec

    # ---- chat: 20 milliseconds become 8 bytes

    @made_up
    def chat_codec_encode_16khz(self, codec, block, effect):
        """Packs 320 samples: each byte is how loud one of 8 parts is."""
        samples, _, bits, *_ = self.console.side_words(block, 6)
        self.last_effect = self.console.side.read(effect, 16)
        self.memory.write(bits, peaks(self.console.side.read(samples, 640), 8))
        return 0

    @made_up
    def chat_codec_decode(self, codec, block, parameters):
        """Unpacks them, 160 samples."""
        samples, _, bits, *_ = self.console.side_words(block, 6)
        data = self.console.side.read(bits, 8)
        self.decoded.append(data)
        self.memory.write(samples, buzz(data, 20))
        return 0

    @made_up
    def chat_codec_make_voice_effect(self, effect, mask):
        """Makes of the mask of a voice what the encoder needs of it."""
        self.memory.write(effect, self.console.side.read(mask, 16))
        return 0

    # ---- mails: 240 milliseconds become a block

    @made_up
    def speech_encoder_create(self, out):
        """Makes an encoder or a decoder."""
        return self.new_codec(out)

    speech_decoder_create = speech_encoder_create

    @made_up
    def set_format(self, codec, wave_format):
        """Tells a codec the length of its blocks."""
        self.codecs[codec][1], = struct.unpack('<H', self.console.side.read(wave_format + 0xa, 2))
        return 0

    speech_encoder_set_up = speech_decoder_init = set_format

    @made_up
    def speech_encoder_encode(self, codec, samples, size, used, time, time_high, packet, room, written, count, packet_time, output, output_size, done, more=0):
        """Takes samples, and gives a packet as soon as there are enough for one. The last argument does not fit into a message of the native library."""
        state = self.codecs[codec]
        state[0] += self.console.side.read(samples, size)
        if used:
            self.memory.write(used, struct.pack('<I', size))
        ready = len(state[0]) >= 2 * BLOCK_SAMPLES
        if ready:
            self.memory.write(packet, peaks(state[0][:2 * BLOCK_SAMPLES], state[1]))
            state[0] = state[0][2 * BLOCK_SAMPLES:]
        self.memory.write(written, struct.pack('<I', state[1] * ready))
        return 0

    @made_up
    def speech_encoder_flush(self, codec, packet, room, written, count, packet_time, output, output_size, done, more):
        """Gives the last packet, filled up with silence."""
        state = self.codecs[codec]
        size = min(state[1], room) if state[0] else 0
        self.memory.write(packet, peaks(state[0].ljust(2 * BLOCK_SAMPLES, b'\0'), state[1])[:size])
        state[0] = b''
        self.memory.write(written, struct.pack('<I', size))
        return 0

    @made_up
    def speech_decoder_begin_flush(self, codec):
        """No packet comes any more. Returns NOTHING_LEFT if all samples were taken."""
        return 0 if self.codecs[codec][0] else NOTHING_LEFT

    @made_up
    def speech_decoder_decode(self, codec, data, size, used, is_new, time, time_high, count):
        """Takes a packet, if the samples of the last one were taken. `count` gets how many samples are ready."""
        state, taken = self.codecs[codec], 0
        if not state[0] and size:
            taken = size
            state[0] = buzz(self.console.side.read(data, size), BLOCK_SAMPLES // state[1])
        self.memory.write(used, struct.pack('<I', taken))
        self.memory.write(count, struct.pack('<I', len(state[0]) // 2))
        return 0 if state[0] else NOTHING_LEFT if size else FAILED      # without data after the last sample: the engine waits for this

    @made_up
    def speech_decoder_get_samples(self, codec, count, out, room, written, time):
        """Gives samples, as many as there is room for."""
        state = self.codecs[codec]
        size = min(room // 2 * 2, len(state[0]))
        self.memory.write(out, state[0][:size])
        state[0] = state[0][size:]
        self.memory.write(count, struct.pack('<I', size // 2))
        self.memory.write(written, struct.pack('<I', size))
        return 0
