"""The two voice codecs: made-up speech is encoded and decoded, with packets that are lost, doubled or altered, as the voice engine does it."""
import math
import random
import struct

from beside import AT, MEMORY_OF_THE_GAME, block, cases, number, original
from single_calls import NUMBER, single_call
from compare_values import values_of
from calculating import Calculations, cases_equal, doubles_near, floats_near, off_by_one, samples_near, words_near
from single_functions import functions_of_the_chat_codec, functions_of_the_speech_codec, functions_with_records, searches_of_the_speech_codec

FRAME, PACKET, PARAMETERS = 160, 8, 25
NOTHING_LEFT, NEED_DATA, FAIL, SPEECH_ONLY = 4, 0x80040004, 0x80004005, 1         # include/speech_codec_values.h
CPU_ASKED, CPU_FEATURES = 0x4847c0, 0x4847d8       # variables of src/xvoice/speech_cpu.c
WMAV_TAG = 10                                     # s_wmav_format::tag
FORMAT = 0x40                                     # bytes of an s_wmav_format, and where it has some numbers
BUFFER_PACKETS, LOOKAHEAD_PACKETS, FLAGS, BUFFER_BIT = 0x18, 0x20, 0x34, 15
EFFECT_VALUES = 0xc, 0x14, 0x3c, 0x40, 0x44       # of an s_voice_effect_block: factors of the pitch and of the envelope, two for the robot, one for whispering


def voice(r, rate, seconds, loudness=9000.0):
    """Samples of something like speech: pulses at a pitch that glides, through three resonances, with hiss, silence and sudden starts between."""
    samples, resonances, phase = [], [], 0.0
    while len(samples) < rate * seconds:
        kind = r.choice(('voice', 'voice', 'voice', 'hiss', 'silence', 'both'))
        length = int(rate * r.uniform(0.04, 0.35))
        pitch, glide = r.uniform(70, 320), r.uniform(-0.3, 0.3)
        formants = [(r.uniform(low, high), r.uniform(60, 180)) for low, high in ((250, 850), (900, 2300), (2300, 3500))]
        state = [[0.0, 0.0] for _ in formants]
        loud = loudness * r.choice((1.0, 1.0, 0.4, 0.1, 3.0))
        for i in range(length):
            phase += pitch * (1 + glide * i / length) / rate
            pulse = 0.0
            if phase >= 1.0:
                phase -= 1.0
                pulse = 1.0
            source = {'voice': pulse, 'hiss': r.gauss(0, 0.12), 'silence': r.gauss(0, 0.0002), 'both': pulse + r.gauss(0, 0.05)}[kind]
            value = 0.0
            for (frequency, width), old in zip(formants, state):
                radius = math.exp(-math.pi * width / rate)
                new = source + 2 * radius * math.cos(2 * math.pi * frequency / rate) * old[0] - radius * radius * old[1]
                old[1], old[0] = old[0], new
                value += new
            edge = min(1.0, i / 40, (length - i) / 40)
            samples.append(max(-32768, min(32767, int(value * loud * 0.3 * edge))))
    return struct.pack(f'<{int(rate * seconds)}h', *samples[:int(rate * seconds)])


def io_of(samples, bits, size, write_byte=0):
    """An s_chat_codec_io."""
    return struct.pack('<IIIHHBxHB3x', samples, 0, bits, size, 0, 0, write_byte, 0)


def prepare(o):
    """The console's processor: family 6, with SSE. The codecs have asked it already."""
    o.replace(AT['processor_check'], lambda a: 0)
    o.write(CPU_ASKED, struct.pack('<I', 1))
    o.write(CPU_FEATURES, struct.pack('<I', 1 << 25))


def original_chat_decoder(o, packets, want_parameters):
    count = len(packets) // PACKET
    codec = o.place(bytes(4))
    made = o.call(AT['chat_decoder_create'], codec, want_parameters)
    handle = struct.unpack('<I', o.read(codec, 4))[0]
    samples, parameters = o.place(bytes(count * FRAME * 2 + 64)), o.place(bytes(count * PARAMETERS * 4 + 64))
    ring, io, errors = o.place(bytes(16)), o.place(bytes(24)), 0
    for i in range(count):
        o.write(ring, packets[i * PACKET:(i + 1) * PACKET] + b'\0')
        o.write(io, io_of(samples + i * FRAME * 2, ring, PACKET + 1, PACKET))
        errors += o.call(AT['chat_codec_decode'], handle, io, parameters + i * PARAMETERS * 4)
    o.call(AT['chat_decoder_delete'], codec)
    found = [('the decoder', made), ('errors of the decoder', errors), ('decoded samples', o.read(samples, count * FRAME * 2))]
    return found + ([('parameters', o.read(parameters, count * PARAMETERS * 4))] if want_parameters else [])


def original_chat_encoder(o, mask, samples, is_8khz=False):
    size = (2 if is_8khz else 4) * FRAME                                     # bytes of the samples that become a packet
    count = len(samples) // size
    effect, codec, io = o.place(bytes(0x48)), o.place(bytes(4)), o.place(bytes(24))
    masked = o.call(AT['voice_effect_from_mask'], effect, o.place(struct.pack('<4f', *mask))) if mask else 0
    made = o.call(AT['chat_encoder_create'], codec, 1)
    handle = struct.unpack('<I', o.read(codec, 4))[0]
    source, packets, errors = o.place(samples), o.place(bytes(count * PACKET + 64)), 0
    for i in range(count):
        o.write(io, io_of(source + i * size, packets + i * PACKET, PACKET))
        errors += o.call(AT['chat_codec_encode' if is_8khz else 'chat_codec_encode_16khz'], handle, io, effect)
    o.call(AT['chat_encoder_delete'], codec)
    values = b''.join(o.read(effect + place, 4) for place in EFFECT_VALUES)
    return [('the mask', masked & 0xffff), ('its effect', values), ('the encoder', made), ('errors of the encoder', errors),
            ('packets', o.read(packets, count * PACKET))]


def some_voice(r):
    return voice(r, 16000, r.choice((0.5, 1.0, 1.6)), r.choice((9000, 9000, 2000, 30000)))


@cases(80)
def chat_encoder(o, r, turn):
    """Every fourth case has samples as the codec itself wants them, 8000 a second; the voice engine has twice as many."""
    prepare(o)
    is_8khz = turn % 4 == 3
    samples = voice(r, 16000, r.choice((0.1, 0.2, 0.3)), r.choice((9000, 9000, 2000, 30000)))
    mask = None if turn % 3 else tuple(r.choice((-1.0, r.random())) for _ in range(4))
    if turn % 12 == 6:                               # one or all of its values are beyond the highest, which is 1
        mask = tuple(3.0 if turn == 6 or i == turn // 12 - 1 else value for i, value in enumerate(mask))
    message = number(0) + number(mask is not None) + number(is_8khz) + block(struct.pack('<4f', *(mask or (0,) * 4))) + block(samples)
    return (f'{len(samples) // 2} samples, {8000 if is_8khz else 16000} a second, {"mask " + str([round(m, 2) for m in mask]) if mask else "no mask"}', message,
            original_chat_encoder(o, mask, samples, is_8khz))


@cases(40)
def chat_decoder(o, r, turn):
    """What the original's encoder has made, with packets that are lost or come in another order, and packets that no encoder has made: all bits are
    possible there."""
    prepare(o)
    if turn == 0:
        what, packets = 'zeros', bytes(PACKET * 40)
    elif turn == 1:
        what, packets = 'frames without an end', (b'\xff' * PACKET + r.randbytes(7) + b'\0') * 5
    elif turn < 16:
        what, packets = 'any bits', b''.join(r.randbytes(7) + bytes([r.randrange(128)]) for _ in range(r.randint(1, 60)))
    else:
        coded = dict(original_chat_encoder(o, None, some_voice(r)))['packets']
        order = list(range(len(coded) // PACKET))
        what = 'whole' if turn % 3 else 'packets lost or in another order'
        for _ in range(0 if turn % 3 else len(order) // 6):
            at = r.randrange(1, len(order))
            order[at] = r.choice((order[at - 1], r.randrange(len(order))))      # the engine plays the one before a lost packet twice
        packets = b''.join(coded[n * PACKET:(n + 1) * PACKET] for n in order)
    return f'{len(packets) // PACKET} packets, {what}', number(1) + number(turn % 2) + block(packets), original_chat_decoder(o, packets, turn % 2)


def failed(result):
    return result >> 31


class Kept:
    """The memory that a codec has in the original, as put_kept in native/xvoice/program.c tells it."""

    def __init__(self, o):
        self.o, self.blocks = o, {}                    # address -> size, in the order in which they were asked for
        o.replace(MEMORY_OF_THE_GAME['XMemAlloc'], self.give, pops=8)
        o.replace(MEMORY_OF_THE_GAME['XMemFree'], lambda a: self.blocks.pop(a(0), 0) * 0, pops=8)

    def give(self, a):
        address = self.o.allocate(a(0))
        self.blocks[address] = a(0)
        return address

    def told(self):
        return [('what it keeps', b''.join([number(len(self.blocks)), *(number(n) for pair in self.blocks.items() for n in pair),
                                            *(self.o.read(*pair) for pair in self.blocks.items())]))]


def original_speech_encoder(o, rate, bytes_per_second, buffer_packets, at_once, want_output, samples, kept=None):
    """As run_speech_encoder in native/xvoice/program.c."""
    form, encoder, numbers = o.place(bytes(FORMAT)), o.place(bytes(4)), o.place(bytes(32))
    used_at, written_at, output_written_at = numbers, numbers + 8, numbers + 16

    def got(at):
        return struct.unpack('<I', o.read(at, 4))[0]
    found = [('the format', o.call(AT['speech_encoder_init_format'], form, rate, 1, bytes_per_second, buffer_packets, SPEECH_ONLY, pops=24)),
             ('its numbers', o.read(form, FORMAT)), ('the encoder', o.call(AT['speech_encoder_create'], encoder, pops=4))]
    handle = got(encoder)
    result = o.call(AT['speech_encoder_set_up'], handle, form, pops=8)
    found.append(('its set-up', result))
    packet_size = struct.unpack('<H', o.read(form + 10, 2))[0]
    size = len(samples)
    room = size + 64 * (packet_size + 1)
    source, blocks, output = o.place(samples), o.place(bytes(room)), o.place(bytes(size + 65536))
    at = done = heard = 0
    while not failed(result) and at < size:
        o.write(numbers, bytes(32))
        result = o.call(AT['speech_encoder_encode'], handle, source + at, min(size - at, at_once * 2), used_at, 0, 0, blocks + done, packet_size, written_at,
                        0, 0, output + heard if want_output else 0, 32000, output_written_at, 0, pops=60)
        if failed(result) or not got(used_at) and not got(written_at):
            break
        at, done, heard = at + got(used_at), done + got(written_at), heard + got(output_written_at)
    found += kept.told() if kept else []
    while not failed(result) and done + packet_size <= room:
        o.write(numbers, bytes(32))
        result = o.call(AT['speech_encoder_flush'], handle, blocks + done, packet_size, written_at, 0, 0, output + heard if want_output else 0, 32000,
                        output_written_at, 0, pops=40)
        done, heard = done + got(written_at), heard + got(output_written_at)
        if not got(written_at):
            break
    o.call(AT['speech_encoder_delete'], handle, pops=4)
    return found + [('the end', result), ('taken bytes', at), ('blocks', o.read(blocks, done)), ('output samples', o.read(output, heard))]


def original_speech_decoder(o, form, most, piece, blocks, kept=None):
    """As run_speech_decoder there."""
    decoder = o.place(bytes(4))
    found = [('the decoder', o.call(AT['speech_decoder_create'], decoder, pops=4))]
    handle, = struct.unpack('<I', o.read(decoder, 4))
    for _ in range(2 if kept else 1):
        found += decoded_blocks(o, handle, form, most, piece, blocks) + (kept.told() if kept else [])
    o.call(AT['speech_decoder_delete'], handle, pops=4)
    return found


def decoded_blocks(o, handle, form, most, piece, blocks):
    """As decode_blocks there."""
    found, numbers = [], o.place(bytes(32))
    used_at, samples_at, written_at, time_at = (numbers + 8 * i for i in range(4))

    def got(at):
        return struct.unpack('<I', o.read(at, 4))[0]
    packet_size, = struct.unpack_from('<H', form, 10)
    result = o.call(AT['speech_decoder_init'], handle, o.place(form), pops=8)
    found.append(('its set-up', result))
    source, output, size = o.place(blocks), o.place(bytes(2 * most + 4096)), len(blocks)
    at = chunk = heard = steps = is_new = taken = 0
    is_ending = False
    if result:
        result = FAIL
    while result != FAIL and heard < most:
        if not chunk:
            is_new = 0
            if at < size:
                is_new, chunk = 1, min(size - at, packet_size)
            elif is_ending and not taken:
                break
            elif not is_ending:
                is_ending = True
                result = o.call(AT['speech_decoder_begin_flush'], handle, pops=4)
                if result in (NOTHING_LEFT, FAIL):
                    break
        taken = 0
        while True:
            o.write(numbers, bytes(32))
            result = o.call(AT['speech_decoder_decode'], handle, source + at, chunk, used_at, is_new, 0, 0, samples_at, pops=32)
            steps += 1
            if result == FAIL:
                break
            at, chunk, is_new = at + got(used_at), chunk - got(used_at), 0
            if got(samples_at):
                room = (most + 2048 - heard) * 2
                copied = o.call(AT['speech_decoder_get_samples'], handle, samples_at, output + 2 * heard, min(piece or room, room), written_at,
                                time_at if piece else 0, pops=24)
                heard += got(written_at) // 2
                if piece:
                    taken = got(written_at)
                    found.append(('time', o.read(time_at, 8)))
                if copied:
                    result = copied
                    break
                if taken:                                # the caller's room is full
                    break
            if result in (NOTHING_LEFT, NEED_DATA) or heard >= most:
                break
    return found + [('the end', result), ('steps', steps), ('decoded samples', o.read(output, 2 * heard))]


# samples and bytes per second of all formats that the speech codec has (src/xvoice/speech_format.c)
FORMATS = ((8000, 500), (8000, 625), (8000, 1000), (11025, 1250), (16000, 1500), (16000, 2000), (22050, 2500))


@cases(70)
def speech_encoder(o, r, turn):
    """Speech that is shorter than what the encoder looks ahead: all packets come when it is told that this is the end. See long_speech."""
    prepare(o)
    rate, bytes_per_second = FORMATS[turn % len(FORMATS)]
    samples = voice(r, rate, r.randint(480, 1920) / rate, 9000)
    settings = rate, bytes_per_second, r.randint(1, 5), r.choice((160, 480, 1000)), turn % 2
    return (f'{rate} samples and {bytes_per_second} bytes a second', number(2) + b''.join(map(number, settings)) + block(samples),
            original_speech_encoder(o, *settings, samples))


def decoding(o, coded, blocks, most, piece=0, kept=False):
    """The message to the program with which it decodes these blocks, and what the original makes of them. coded: what original_speech_encoder has returned, as a
    dictionary; most: how many samples may come out; piece: how many bytes of them are taken at once, 0 = all that are ready. With pieces the program asks for
    the time of each one, too. kept: also tells what the decoder keeps."""
    form = bytearray(coded['its numbers'])
    struct.pack_into('<H', form, 12, WMAV_TAG)
    o.forget()
    return (number(3) + block(form) + number(most) + number(piece) + block(blocks),
            original_speech_decoder(o, bytes(form), most, piece, bytes(blocks), Kept(o) if kept else None))


def with_pauses(r, rate, samples):
    """The same voice, but nearly silent in every second part of six."""
    values = list(struct.unpack(f'<{len(samples) // 2}h', samples))
    part = len(values) // 6 + 1
    return struct.pack(f'<{len(values)}h', *(value if i // part % 2 else round(r.gauss(0, 2)) for i, value in enumerate(values)))


def samples_of(values):
    return struct.pack(f'<{len(values)}h', *(max(-32768, min(32767, int(value))) for value in values))


def silence(r, count):
    return [r.gauss(0, 2) for _ in range(count)]


def clicks(r, rate):
    """Single loud samples in silence."""
    values = silence(r, rate // 2)
    for _ in range(r.randint(5, 40)):
        values[r.randrange(len(values))] += r.choice((-1, 1)) * r.uniform(2000, 32000)
    return values


def tones(r, rate):
    """One tone after the other, up to the highest that the rate allows, some of them two at once."""
    values = []
    while len(values) < rate // 2:
        steps, loudness = [2 * math.pi * r.uniform(60, rate * 0.49) / rate for _ in range(r.choice((1, 2)))], r.choice((300, 3000, 15000))
        values += [loudness * sum(math.sin(step * i) for step in steps) for i in range(int(rate * r.uniform(0.05, 0.2)))]
    return values


def voice_with_gaps(r, rate):
    """A voice that is interrupted about ten times a second, for 8 to 26 ms, by a hiss."""
    gap, every, loudness = int(rate * r.uniform(0.008, 0.026)), int(rate * r.uniform(0.06, 0.12)), 10 ** r.uniform(1.5, 3.5)
    return [r.gauss(0, loudness) if i % every < gap else value for i, value in enumerate(struct.unpack(f'<{int(rate * 0.8)}h', voice(r, rate, 0.8)))]


def swells(r, rate):
    """A voice that comes and goes several times a second."""
    speed = math.pi * r.uniform(1, 6) / rate
    return [value * (0.03 + abs(math.sin(speed * i))) for i, value in enumerate(struct.unpack(f'<{rate // 2}h', voice(r, rate, 0.5)))]


def pops(r, rate):
    """A voice, and then four sounds of 4 to 12 ms, each after half a second of silence."""
    values = list(struct.unpack(f'<{int(rate * 0.4)}h', voice(r, rate, 0.4)))
    for _ in range(4):
        values += silence(r, int(rate * r.uniform(0.45, 0.6)))
        length, loudness = int(rate * r.uniform(0.004, 0.012)), 10 ** r.uniform(1.2, 3.3)
        values += [r.gauss(0, loudness) for _ in range(length)]
    return values + silence(r, rate // 3)


# kind -> the numbers of its sounds. They are chosen: nowhere in these sounds are two ways so nearly equal for the encoder that another rounding leads to the
# other one, not even that of gcc with 32 bits and -O0 or -O3; and each decision about a single gap or a single pop changes the packets of some of them
OTHER_SOUNDS = {clicks: range(7), tones: (2, 16, 21, 30, 38, 57), swells: (1, 2, 3, 7, 8, 11, 17, 24, 29, 92),
                voice_with_gaps: (36, 49, 50, 105, 190, 196, 233, 240, 253), pops: (15, 56, 73, 127, 162, 176, 190)}

ALL_SOUNDS = [(kind, n) for kind, numbers in OTHER_SOUNDS.items() for n in numbers]


def other_sound(kind, number_of_it):
    """The settings of the encoder for this sound, and its samples."""
    r, (rate, bytes_per_second) = random.Random(f'{kind.__name__} {number_of_it}'), FORMATS[number_of_it % len(FORMATS)]
    return (rate, bytes_per_second, number_of_it % 5 + 1, 480, 0), samples_of(kind(r, rate))


@cases(len(ALL_SOUNDS))
def other_sounds(o, r, turn):
    """What is no usual speech: here the encoder decides things that it seldom does for a voice. Each kind of sound is judged by itself, so what goes wrong with
    one of them only is seen."""
    prepare(o)
    kind, number_of_it = ALL_SOUNDS[turn]
    settings, samples = other_sound(kind, number_of_it)
    return (f'{kind.__name__} {number_of_it}, {settings[0]} samples and {settings[1]} bytes a second',
            number(2) + b''.join(map(number, settings)) + block(samples),
            [(f'blocks of {kind.__name__}' if what == 'blocks' else what, value) for what, value in original_speech_encoder(o, *settings, samples)])


@cases(3)
def long_speech(o, r, turn):
    """Speech of 4.2 seconds: two voice mails, one that is too loud and one with pauses, and one in a better format. The encoder looks 11 to 14 packets ahead:
    only when speech is longer than three seconds does it write packets before the end, and moves all that it keeps on by one packet each time. In the loud
    mail more ways are nearly equal, so only its packets are compared, not what the encoder itself hears of them. All are decoded again."""
    prepare(o)
    rate, bytes_per_second, loudness = ((8000, 625, 40000), (8000, 625, 9000), (16000, 1500, 9000))[turn]
    samples = voice(r, rate, 4.2, loudness)
    if loudness == 9000:
        samples = with_pauses(r, rate, samples)
    settings = rate, bytes_per_second, 5, r.choice((160, 480, 1000)), turn % 2
    coded = original_speech_encoder(o, *settings, samples)
    message, decoded = decoding(o, dict(coded), dict(coded)['blocks'], len(samples) // 2 + 4000)
    names = {'blocks': 'packets of long speech', 'output samples': 'samples of long speech'}
    return (f'{rate} samples and {bytes_per_second} bytes a second', number(2) + b''.join(map(number, settings)) + block(samples) + message,
            [(names.get(what, what), value) for what, value in coded] + decoded)


def with_trouble(r, what, blocks, size):
    """The blocks of the speech codec, each of `size` bytes, as they may arrive."""
    blocks = bytearray(blocks)
    if what == 'a block is missing':
        lost = r.randrange(max(1, len(blocks) // size))
        del blocks[lost * size:(lost + 1) * size]
    elif what == 'cut off':
        del blocks[r.randrange(len(blocks)):]
    elif what in ('altered', 'altered very much'):
        for _ in range(r.randint(1, 6) if what == 'altered' else len(blocks) // 8):
            blocks[r.randrange(len(blocks))] ^= 1 << r.randrange(8)
    elif what == 'music':
        kind = 4 + 1 + 6 + (size * 8).bit_length()                         # the bit behind the head of a block: 1 for speech
        blocks[kind // 8] &= ~(0x80 >> kind % 8)
    return blocks


@cases(len(FORMATS))
def speech_decoder(o, r, turn):
    """A second of speech, which the original's encoder has packed, is unpacked six times: whole, in pieces, as the voice engine takes a mail, with a block that
    is missing, cut off, and with a few or many changed bits. In the first format once more: its first piece says that it is music, which the decoder of other
    programs knows and this one refuses."""
    prepare(o)
    rate, bytes_per_second = FORMATS[turn]
    samples = voice(r, rate, 1.0, 9000)
    coded = dict(original_speech_encoder(o, rate, bytes_per_second, r.randint(1, 5), 480, 0, samples))
    size, = struct.unpack_from('<H', coded['its numbers'], 10)
    troubles = ('whole', 'a block is missing', 'cut off', 'altered', 'in pieces', 'altered very much', 'music')[:7 if turn == 0 else 6]
    messages, found = zip(*(decoding(o, coded, with_trouble(r, what, coded['blocks'], size), len(samples) // 2 + 4000,
                                     r.randrange(60, 600) if what == 'in pieces' else 0) for what in troubles))
    found = [('samples at a low rate' if name == 'decoded samples' and rate < 16000 else name, value) for name, value in sum(found, [])]
    return f'{rate} samples and {bytes_per_second} bytes a second', b''.join(messages), found


@cases(len(ALL_SOUNDS) // 3, not_with_64_bits='the records of the codecs are longer there')
def what_the_speech_codec_keeps(o, r, turn):
    """A sound is encoded and decoded, and all memory that the codecs have is compared: that of the encoder before it is told that this is the end, for after that
    it chooses a pitch for the silence behind the sound, where all are equally good; that of the decoder at its end. The decoder is then set up again and does the
    same once more: now the memory is not fresh, and what it does not clear is not 0."""
    prepare(o)
    settings, samples = other_sound(*ALL_SOUNDS[3 * turn])
    coded = original_speech_encoder(o, *settings, samples, Kept(o))
    message, decoded = decoding(o, dict(coded), dict(coded)['blocks'], len(samples) // 2 + 4000, kept=True)
    return (f'{settings[0]} samples and {settings[1]} bytes a second',
            number(8) + number(1) + number(2) + b''.join(map(number, settings)) + block(samples) + message + number(8) + number(0), coded + decoded)


def floats(values):
    return struct.pack(f'<{len(values)}f', *values)


@cases(20)
def what_nothing_calls(o, r, turn):
    """Functions that the codecs have, but never call with the settings of the voice engine: the chat codec's words about itself, the phases of a voice whose
    phases are sent, the search through all pitch lags, a correlation without SSE, and a code of two pulses. As run_what_nothing_calls in program.c."""
    prepare(o)
    numbers = r.randrange(5000), r.choice((8000, 16000, 22050)), r.randrange(4000, 20000)
    blocks, count = r.randrange(1, 5), r.choice((40, 80))
    message, info = [number(4), *map(number, numbers), number(blocks)], o.place(bytes(0x4c))
    found = [('its words', o.call(AT['chat_codec_get_info'], info)), ('about itself', o.read(info, 0x4c)),
             ('bits', o.call(AT['speech_samples_to_bits'], *numbers))]
    state, out = o.place(floats([0, 0, 0, 0, 5])), o.place(bytes(8))
    for i in range(blocks):
        harmonics, spacing, restart = r.randrange(3, 40), floats([r.uniform(5, 60)]), r.randrange(2)
        own, levels, offsets = (floats([r.uniform(-3, 3) for _ in range(harmonics)]) for _ in range(3))
        message += [number(harmonics), spacing, number(restart), block(own), block(levels), block(offsets)]
        place = o.place(own)
        o.call(AT['harmonics_make_phases'], state, place, spacing, o.place(levels), o.place(offsets), harmonics, out, out + 4, 0, FRAME // 2, restart)
        found += [('phase and offset', o.read(out, 8)), ('phases of the harmonics', o.read(place, len(own)))]
    low, wanted = r.randrange(20, 60), r.randrange(1, 9)
    high = low + r.randrange(1, 90)
    excitation = [1000 * math.sin(i * 2 * math.pi / low) + r.uniform(-300, 300) for i in range(high + count)]
    target, response = [r.uniform(-1000, 1000) for _ in range(count)], [r.uniform(-1, 1) * 0.8 ** i for i in range(count)]
    if turn % 5 == 0:
        excitation = [0] * len(excitation)                           # silence before: no lag has any energy
    message += [*map(number, (count, low, high, wanted)), block(floats(target)), block(floats(excitation)), block(floats(response))]
    target, excitation, response = o.place(floats(target)), o.place(floats(excitation)), o.place(floats(response))
    lags, scores = o.place(bytes(4 * wanted)), o.place(bytes(4 * wanted))
    o.call(AT['lag_search_candidates'], target, excitation + 4 * high, response, count, low, high, lags, wanted, scores)
    found += [('lags', o.read(lags, 4 * wanted)), ('scores', o.read(scores, 4 * wanted))]
    out = o.place(bytes(4 * count))
    o.call(AT['correlate_with_response'], out, target, response, count)
    found.append(('correlation', o.read(out, 4 * count)))
    codes = [r.randrange(1024) for _ in range(20)]
    for code in codes:
        o.call(AT['window_two_pulses'], code, count, out)
        found.append(('two pulses', o.read(out, 4 * count)))
    return f'{blocks} blocks, lags from {low} to {high}', b''.join(message) + block(struct.pack('<20I', *codes)), found


# which codec, and how many requests for memory it makes; without those after which the original does not go on
REQUESTS = {'the encoder of the chat codec': (0, 13, ()), 'the decoder of the chat codec': (1, 11, (2,)), 'the encoder of the speech codec': (2, 49, ()),
            'the decoder of the speech codec': (3, 12, ())}
WITHOUT_MEMORY = [(what, which, n) for what, (which, count, without) in REQUESTS.items() for n in range(count) if n not in without]


@cases(len(WITHOUT_MEMORY))
def without_memory(o, r, turn):
    """A codec is made while one of its requests for memory is refused, each time another one; at 0 none is. What comes of it, and whether all other memory is given
    back. As run_without_memory in program.c."""
    what, which, refused = WITHOUT_MEMORY[turn]
    prepare(o)
    left, blocks, strange = refused, set(), []

    def allocate(a):
        nonlocal left
        left -= 1
        if left == 0:
            return 0
        blocks.add(o.allocate(a(0)))
        return max(blocks)                             # the emulator gives out one behind the other

    def release(a):
        if a(0) in blocks:
            blocks.remove(a(0))
        elif a(0):
            strange.append(a(0))
    form, place, result, set_up = o.place(bytes(FORMAT)), o.place(bytes(4)), 0, 0
    o.call(AT['speech_encoder_init_format'], form, 8000, 1, 625, 5, SPEECH_ONLY, pops=24)
    o.write(form + 12, struct.pack('<H', WMAV_TAG))
    o.replace(MEMORY_OF_THE_GAME['XMemAlloc'], allocate, pops=8)
    o.replace(MEMORY_OF_THE_GAME['XMemFree'], release, pops=8)

    def made():
        return struct.unpack('<I', o.read(place, 4))[0]
    if which < 2:
        result = o.call(AT[('chat_encoder_create', 'chat_decoder_create')[which]], place, 1 - which)
    else:
        result = o.call(AT[('speech_encoder_create', 'speech_decoder_create')[which - 2]], place, pops=4)
        if made():
            set_up = o.call(AT[('speech_encoder_set_up', 'speech_decoder_init')[which - 2]], made(), form, pops=8)
    left = 0
    found = [('the result', result), ('the set-up', set_up), ('blocks in use', len(blocks))]
    if which < 2 and result == 0:
        o.call(AT[('chat_encoder_delete', 'chat_decoder_delete')[which]], place)
    if which >= 2:
        o.call(AT[('speech_encoder_delete', 'speech_decoder_delete')[which - 2]], made(), pops=4)
    found += [('blocks left behind', len(blocks)), ('strange addresses', len(strange))]
    o.replace(MEMORY_OF_THE_GAME['XMemAlloc'], lambda a: o.allocate(a(0), clear=a(1) >> 30 & 1), pops=8)
    o.replace(MEMORY_OF_THE_GAME['XMemFree'], lambda a: 0, pops=8)
    return f'{what}, request {refused}', number(6) + number(which) + number(refused), found


# what is wrong with a call: the codec, the effect, whether there are samples and bits, then the size of the ring, and byte and bit from which is read and to
# which is written
RIGHT = 0, 1, 1, 1, 32, 0, 0, 8, 0
WRONG = [RIGHT, *((*RIGHT[:place], value, *RIGHT[place + 1:]) for place, value in (
    (0, 1), (0, 2), (1, 0), (1, 2), (2, 0), (3, 0), (4, 0), (5, 31), (5, 32), (6, 7), (6, 8), (7, 31), (7, 32), (8, 7), (8, 8)))]


@cases(3 * len(WRONG))
def refusals(o, r, turn):
    """The chat codec gets one argument after the other that it refuses, and some that it just takes. As run_refusal in program.c."""
    prepare(o)
    function, wrong = turn % 3, WRONG[turn // 3]
    which, effect, has_samples, has_bits, *numbers = wrong
    codecs = [o.place(bytes(4)), o.place(bytes(4))]
    o.call(AT['chat_encoder_create'], codecs[0], 1)
    o.call(AT['chat_decoder_create'], codecs[1], 0)
    io = o.place(struct.pack('<IIIHHBxHB3x', o.place(bytes(4 * FRAME)) if has_samples else 0, 0, o.place(bytes(32)) if has_bits else 0, *numbers))
    codec = 0 if which == 2 else struct.unpack('<I', o.read(codecs[(function == 2) ^ which], 4))[0]
    if function == 2:
        result = o.call(AT['chat_codec_decode'], codec, io, 0)
    else:
        block_of_effect = o.place(struct.pack('<II', 0, effect == 2) + bytes(0x40)) if effect else 0
        result = o.call(AT[('chat_codec_encode', 'chat_codec_encode_16khz')[function]], codec, io, block_of_effect)
    _, _, _, _, read, _, write, _ = struct.unpack('<IIIHHBxHB3x', o.read(io, 24))
    found = [('the result', result), ('places in the ring', read << 16 | write), ('the end of the encoder', o.call(AT['chat_encoder_delete'], codecs[which == 1])),
             ('the end of the decoder', o.call(AT['chat_decoder_delete'], codecs[which != 1]))]
    return f'function {function}, {wrong}', number(7) + number(function) + b''.join(map(number, wrong)), found


@cases(len(FORMATS))
def formats(o, r, turn):
    """The checks of the speech codec: its format as it has to be, with another number in each place, and with two numbers of packets that should be equal, but
    only have the right sum."""
    prepare(o)
    rate, bytes_per_second = FORMATS[turn]
    form = o.place(bytes(FORMAT))
    o.call(AT['speech_encoder_init_format'], form, rate, 1, bytes_per_second, r.randint(2, 5), SPEECH_ONLY, pops=24)
    right = o.read(form, FORMAT)
    wrong = [bytes(b ^ 1 << r.randrange(8) if i == place else b for i, b in enumerate(right)) for place in range(-1, FORMAT)]
    two_wrong = bytearray(right)
    two_wrong[LOOKAHEAD_PACKETS] += 1
    two_wrong[BUFFER_PACKETS] -= 1
    flags, = struct.unpack_from('<I', two_wrong, FLAGS)
    struct.pack_into('<I', two_wrong, FLAGS, flags - (1 << BUFFER_BIT))
    messages, found = zip(*(single_call(o, 'speech_check_format', NUMBER, [form]) for form in [*wrong, bytes(two_wrong)]))
    return f'{rate} samples and {bytes_per_second} bytes a second', b''.join(number(5) + message for message in messages), sum(found, [])


def bytes_equal(share):
    """Long speech: where two ways are nearly equal the encoder may take the other one, but some packets later it is on the same way again. So at least this
    share of all bytes must be equal. What is moved by a packet, or coded from the wrong place, has far fewer."""
    def judge(pairs):
        equal, count = sum(x == y for _, a, b in pairs for x, y in zip(a, b)), sum(max(len(a), len(b)) for _, a, b in pairs)
        return equal >= share * count, f'{equal} of {count} bytes equal'
    return judge


def words_kept(data):
    """What put_kept has told: the blocks as a list of (address, size), and the words in them."""
    count, = struct.unpack_from('<I', data)
    numbers = struct.unpack_from(f'<{2 * count}I', data, 4)
    blocks, at, words = list(zip(numbers[::2], numbers[1::2])), 4 + 8 * count, []
    for _, size in blocks:
        words += struct.unpack(f'<{-(-size // 4)}I', data[at:at + size] + bytes(-size % 4))
        at += size
    return blocks, words


# where the addresses lead to that are none of the codec's own memory: its functions and tables, and the packets of whoever calls it
NOT_OF_THE_CODEC = (original.IMAGE_FIRST, original.IMAGE_END), (original.DATA, original.DATA + 0x1000000)


def places_in(blocks, address):
    """In which blocks an address lies, and how far behind their beginnings. Where one block ends another can begin, so there can be two."""
    return {(i, address - first) for i, (first, size) in enumerate(blocks) if first <= address <= first + size}


def floats_of(words):
    return struct.unpack(f'<{len(words)}f', struct.pack(f'<{len(words)}I', *words))


def other_words(a, b):
    """Compares what put_kept has told of the original and of a build: the numbers of the words that are others, or None if the blocks are others. Addresses have to lead
    to the same place. Floats may be off by a fiftieth of the largest number near them, and samples by two steps."""
    (ours, x), (theirs, y) = words_kept(a), words_kept(b)
    if [size for _, size in ours] != [size for _, size in theirs]:
        return None
    found = []
    for i in [i for i, (one, two) in enumerate(zip(x, y)) if one != two]:
        places = places_in(ours, x[i])
        elsewhere = any(first <= x[i] < end for first, end in NOT_OF_THE_CODEC) and y[i] >= original.IMAGE_FIRST
        if places & places_in(theirs, y[i]) or not places and elsewhere:
            continue
        near = floats_of(x[max(i - 16, 0):i + 17])
        one, two = floats_of([x[i], y[i]])
        largest = max((abs(value) for value in near if abs(value) < 1e9), default=0)
        is_number = all(value == 0 or 1e-12 < abs(value) < 1e9 for value in (one, two))
        pairs = zip(*(struct.unpack('<2h', struct.pack('<I', word)) for word in (x[i], y[i])))
        if not (is_number and abs(one - two) <= largest / 50 or not is_number and all(abs(m - n) <= 2 for m, n in pairs)):
            found.append(i)
    return found


def kept_alike(pairs):
    """All memory of a codec, see other_words."""
    for name, a, b in pairs:
        other = other_words(a, b)
        if other is None or other:
            return False, f'{name}: ' + ('other blocks' if other is None else f'{len(other)} words are others, the first is {other[0]}')
    return True, 'the same but for rounding'


TESTS = Calculations('xvoice', [chat_encoder, chat_decoder, speech_encoder, other_sounds, long_speech, speech_decoder, what_the_speech_codec_keeps, what_nothing_calls,
                                functions_of_the_chat_codec, functions_of_the_speech_codec, searches_of_the_speech_codec, functions_with_records, without_memory, refusals, formats, values_of('xvoice')], {
    'floats of single functions': floats_near(1e-4), 'records of single functions': words_near(1e-4), 'rounded results of single functions': off_by_one(0.1),
    'doubles of single functions': doubles_near(2),
    'what it keeps': kept_alike, 'packets': bytes_equal(0.98), 'its effect': floats_near(1e-6), 'blocks': bytes_equal(0.97), 'output samples': cases_equal(0.6),
    # a packet that goes another way changes a fourteenth of the samples
    'packets of long speech': bytes_equal(0.5), 'samples of long speech': samples_near(2, 0.1), 'decoded samples': samples_near(2, 0.01),
    'samples at a low rate': samples_near(2, 0.0),                       # today's compilers decode these all the same
    'parameters': floats_near(1e-3), 'phase and offset': floats_near(1e-5), 'phases of the harmonics': floats_near(1e-5), 'scores': floats_near(1e-4),
    'correlation': floats_near(1e-5), **{f'blocks of {kind.__name__}': bytes_equal(0.995) for kind in OTHER_SOUNDS}})
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('chat_random.c', 'low += (high & 0x7fff) << 16;', 'low += (high & 0x3fff) << 16;',
     'other random numbers for what is not voiced'),
    ('chat_pitch.c', 'return (previous_pitch + pitch) * 0.5f;', 'return (previous_pitch + pitch) * 0.45f;',
     'the voice is too high between two frames'),
    ('speech_decode_frame.c', '(pitch * 0.25f + last * 0.75f + 0.5f)', '(pitch * 0.25f + last * 0.75f)',
     'the pitch in the first half of a frame is cut off, not rounded'),
    ('chat_phases.c', 'return ((n * circle + second) * 0.5f + first) * 0.5f;', 'return (second * 0.5f + first) * 0.5f;',
     'the step from one harmonic to the next is wrong when it is more than half a circle'),
    ('speech_decoder_packets.c', 'if (bit == k_superframe_music)', 'if (0)', 'music is taken for speech, and a noise comes out'),
    ('speech_encoder.c', 'encoder->part_analyses[i] = encoder->part_analyses[i + size];\n\tencoder_shift_input_times(encoder);',
     ';\n\tencoder_shift_input_times(encoder);',
     'after three seconds of a voice mail the encoder takes the pitch of what came before'),
    ('speech_window_decode.c', '\t\t\t\tdistance += 2;', '\t\t\t\tdistance += 1;', 'the two pulses can be an even distance apart'),
    ('chat_effect_settings.c', 'value = 3.5f;', 'value = 3.0f;', 'a mask beyond the highest pitch gives too low a voice'),
    ('speech_decoder.c', 'if (*samples * decoder->sample_bytes > size)', 'if (0)', 'whoever takes speech in pieces gets more samples than there is room for'),
    ('speech_decoder.c', '\tif (time)\n\t\t*time', '\tif (0)\n\t\t*time', 'nobody gets the time of a piece of speech'),
    ('chat_encoder.c', '\tif (effect->is_whisper)', '\tif (0)', 'a voice that shall whisper gets another pitch and does not whisper'),
    ('speech_input_analysis.c', 'if (encoder->samples_per_second == 16000 && encoder->frame_types[frame] > k_class_unvoiced)', 'if (0)',
     'at 16,000 samples a second a soft hiss is taken for a voice'),
    ('speech_input_analysis.c', 'if (energy - last_energy < 0.0f && next_energy - energy < 0.0f && third_energy - next_energy < 0.0f &&\n',
     'if (0 && energy - last_energy < 0.0f && next_energy - energy < 0.0f && third_energy - next_energy < 0.0f &&\n',
     'the end of a word is taken for a voice that goes on'),
    ('speech_input_analysis.c', 'if (silent_before > 20 && type != k_class_silence)', 'if (0)', 'a short soft sound in a long silence is coded like speech'),
    ('speech_input_analysis.c', 'if (last_type == k_class_voiced && next_type == k_class_voiced && type == k_class_unvoiced)', 'if (0)',
     'a gap of ten milliseconds in a voice is coded as a hiss'),
    ('speech_decode_frame.c', 'if (decoder->window_starts[1] != k_no_epoch && second_repeats == 1)', 'if (0)',
     'a pulse at the end of the first half of a frame is not heard in the second one'),
    ('xvoice/from_executable.c', 'g_lsf_10_vectors, 3840, 0x4372c0', 'g_lsf_10_vectors, 3840, 0x4372ca', 'each vector of a code book is the next one'),
    ('xvoice/from_executable.c', 'g_noise, 1000,', 'g_noise, 500,', 'the second half of the noise is silent'),
    ('xvoice/from_executable.c', 'NUMBERS(uint32_t, g_encoder_modes', 'NUMBERS(uint16_t, g_encoder_modes', 'half of a table is read: its numbers are taken for short ones'),
    ('xvoice/variables.c', '"dwwdwdwaa"', '"wwwdwdwaa"', 'the numbers of a bit rate go into the wrong members'),
    ('xvoice/variables.c', '(k_turns / 4 - i, k_turns)', '(k_turns / 4 + i + 1, k_turns)', 'the cosines of a transform are one step off'),
]
