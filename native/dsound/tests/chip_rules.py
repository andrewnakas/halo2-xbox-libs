"""Check the sound chip against hand calculations. Chip sends orders to chip_alone.cpp, bypassing DirectSound.
A single pulse shows the filter response. A steady signal shows the level. See docs/NATIVE_SOUND.md for the rules."""
import os
import re
import struct

from beside import ROOT, block, cases, number

REGISTER_HEADER = open(os.path.join(ROOT, 'include', 'dsound_registers.h'), encoding='utf-8').read()


def register_offsets(prefix, end=''):
    """Read hex constants from dsound_registers.h. Stop before end to exclude status bits."""
    text = REGISTER_HEADER.partition(end)[0] if end else REGISTER_HEADER
    return [(name, int(value, 16)) for name, value in re.findall(rf'#define {prefix}(\w+)\s+(0x[0-9a-f]+)', text)]


FILL, WRITE, PLAY, TELL = range(4)                     # e_order in chip_alone.cpp
WINDOW = 0xfe800000                                    # APU_BASE
REGISTERS = {name: WINDOW + offset for name, offset in register_offsets('APU_') if name not in ('BASE', 'LIST_STRIDE', 'RING_STRIDE')}
VOICES, PAGES, PIECES, NOTIFICATIONS, SAMPLES = 0x10000, 0x20000, 0x28000, 0x30000, 0x100000         # where the chip's tables and the samples lie
FRAME, PAGE = 32, 0x1000                               # samples in a frame, bytes in a page
HALF = 0x4000                                          # a sample of 16 bits that counts as one half
SILENT = 0xfff                                         # a volume of 12 bits
NO_VOICE = 0xffff
AT_HEAD = 1 << 16 | NO_VOICE                           # VOICE_PLACE: in front of the first list
PLACED, PLAIN = 61, 64                                 # the last three voices that can be placed in space, and the first of the others
SAMPLES_16, LOOPS, STEREO = 5 << 28, 0x2000000, 0x8000000 | 1 << 16                  # of VOICE_FORMAT, see k_format_ in native/dsound/console/mixer.c
SAMPLES_24, COMPRESSED = 14 << 28, 10 << 28            # the same, of samples of 24 bits in four bytes, and of IMA ADPCM
RETURNS_PAGE, RETURNS = 0x7ff, 0x38000                 # the entry of the page table for what the effects return, and where that lies here
LOW_PASS, PEAKING = 1 << 16, 2 << 16                   # of VOICE_MODES: bit 18 and the two after it are Q
MIXES = 0x43f0000                                      # the same, of a voice that plays a mix bin
STREAM, STAYS, PIECE_OF_16 = 0x1000000, 0x800000, 1 << 16               # the same, and in PIECE_FORMAT the size of a sample


class Chip:
    """A row of orders for the chip, and what has to come of them."""

    def __init__(self):
        self.orders, self.expected, self.page, self.pieces = [], [], 1, 0
        self.write(RUN=8, VOICES_ADDRESS=VOICES, PAGES_ADDRESS=PAGES, PIECES_ADDRESS=PIECES, NOTIFICATIONS_ADDRESS=NOTIFICATIONS, LIST_TOP=NO_VOICE)

    def order(self, kind, what, value):
        self.orders.append(number(kind) + number(what) + number(value))

    def write(self, **registers):
        """Writes registers by their names, in this order."""
        for name, value in registers.items():
            self.order(WRITE, REGISTERS[name], value)

    def volumes(self, *volumes):
        """Sets the volumes of the voice that is chosen on its eight routes into the mix bins, in 1/64 of a decibel below full strength; those left out are
        silent. The lowest four bits of the last two stand in the first register."""
        v = [*volumes, *[SILENT] * (8 - len(volumes))]
        self.write(**{f'VOICE_VOLUMES_{n}': v[2 * n + 1] << 20 | (v[7] >> 4 * n & 15) << 16 | v[2 * n] << 4 | v[6] >> 4 * n & 15 for n in range(3)})

    def voice(self, voice, samples, volumes=(0,), bins=range(8), format=0, size=SAMPLES_16, pitch=0, envelope=0, **registers):
        """Starts a voice with samples of 16 bits and one channel, or with bytes as they are. bins: the mix bin of each route; pitch: 4,096 for an octave;
        envelope: the mode of the one for the volume; registers: more of them, by their names, which count in place of those that follow from the samples."""
        b, bytes_ = [*bins], samples if isinstance(samples, bytes) else struct.pack(f'<{len(samples)}h', *samples)
        self.orders.append(number(FILL) + number(SAMPLES + self.page * PAGE) + block(bytes_))
        self.write(VOICE=voice, VOICE_SAMPLES=self.page * PAGE, VOICE_LAST_SAMPLE=len(samples) - 1, VOICE_LOOP_START=0, VOICE_PITCH=pitch << 16,
                   VOICE_FORMAT=size | format | b[7] << 5 | b[6], VOICE_MIXBINS=sum(b[i] << i * 5 + (i >= 3) for i in range(6)))
        for page in range(self.page, self.page + 1 + len(bytes_) // PAGE):
            self.write(PAGE=page, PAGE_ADDRESS=SAMPLES + page * PAGE)
            self.page += 1
        self.volumes(*volumes)
        self.write(**registers, VOICE_PLACE=AT_HEAD, VOICE_START=envelope << 28 | voice)

    def stream(self, voice, pieces, format=0, **others):
        """Starts a voice that plays pieces of samples, one after the other, as the first part of a stream. The others are those of voice()."""
        for i, samples in enumerate(pieces):
            address = SAMPLES + self.page * PAGE
            self.page += 1
            self.orders.append(number(FILL) + number(address) + block(struct.pack(f'<{len(samples)}h', *samples)))
            self.write(PIECE=self.pieces, PIECE_ADDRESS=address, PIECE_FORMAT=PIECE_OF_16 | len(samples))
            self.pieces += 1
        self.voice(voice, [0], format=format | STREAM, VOICE_PART_0=self.pieces - len(pieces) << 8 | len(pieces), **others)

    def ears(self, place, left, right, later=0):
        """Writes the filters for the ears into one of the places for them: up to 31 taps of eight bits for each ear, and how many samples later the left ear
        hears the sound, or below 0 the right one."""
        taps = [ear[i] if i < len(ear) else 0 for i in range(31) for ear in (left, right)]
        words = [sum(tap << 8 * n for n, tap in enumerate(taps[i:i + 4])) for i in range(0, 62, 4)]
        words[15] |= (later & 0x7f) << 25
        self.write(HEAD_FILTER=place)
        for i, word in enumerate(words):
            self.order(WRITE, REGISTERS['HEAD_FILTER_VALUES'] + 4 * i, word)

    def play(self, frames=1):
        self.order(PLAY, 0, frames)

    def expect(self, mixbin, sample, value):
        """Says what has to be in a mix bin at one of the 32 samples of the last frame."""
        self.order(TELL, mixbin, sample)
        self.expected.append(value)

    def case(self, name, what='levels'):
        """The case as beside.py wants it. what: 'levels', or 'rough levels' where the chip calculates with whole numbers."""
        return name, b''.join(self.orders), [(what, struct.pack(f'<{len(self.expected)}f', *self.expected))]


def levels_near(limit):
    """The levels may be so far from those that were worked out by hand."""
    def judge(pairs):
        (_, hand, chip), = pairs
        if len(hand) != len(chip):
            return False, f'{len(chip)} bytes, and not {len(hand)}'
        hand, chip = (struct.unpack(f'<{len(data) // 4}f', data) for data in (hand, chip))
        other = [f'number {i} is {b:.7f}, by hand {a:.7f}' for i, (a, b) in enumerate(zip(hand, chip)) if not abs(a - b) <= limit]
        return not other, f'{len(other)} of {len(hand)} levels are others: ' + '; '.join(other[:4]) if other else 'as by hand'
    return judge


NEAR = levels_near(1 / 2 ** 20)                        # the mixer calculates with 24 bits, and some steps come together
ROUGHLY = levels_near(1 / 2 ** 13)                     # an envelope has a level of 16 bits, and the curve of its release some 11


def one_half(length=64):
    """A single sample of one half, and zeros."""
    return [HALF] + [0] * (length - 1)


@cases(1, program='chip_alone')
def rule_of_the_taps(o, r, turn):
    """A tap of a filter for an ear has a sign in one bit, an exponent e in three and m in four. It counts m / 2048, or (16 + m) * 2^(e - 1) / 2048 if e is
    not 0. Nobody brings their sum to 1, and a sound can come up to 42 samples later to one of the ears."""
    chip = Chip()
    left = [0x01, 0x0f, 0x10, 0x1f, 0x20, 0x3a, 0x7f, 0x81, 0x95, 0xff]
    sizes = [1, 15, 16, 31, 32, 26 * 4, 31 * 64, -1, -21, -31 * 64]
    chip.write(SPACE_MIXBINS=0x3020100)
    chip.ears(7, left, [0x10, 0, 0x90], later=-42)
    chip.voice(PLACED, one_half(), volumes=(0, SILENT, 0), VOICE_HEAD_FILTER=7)
    chip.play()
    for i, size in enumerate(sizes):
        chip.expect(0, i, size / 2048 / 2)
    chip.expect(0, len(sizes), 0)
    chip.expect(2, 31, 0)
    chip.play()
    for sample, size in ((41, 0), (42, 16), (43, 0), (44, -16), (45, 0)):          # of the right ear, counted from the start of the sound
        chip.expect(2, sample - FRAME, size / 2048 / 2)
    chip.ears(8, [0x7f, 0x7f], [])                     # two taps of 31 * 64 / 2048 make the sound louder
    chip.voice(PLACED + 1, [HALF] * 64, volumes=(SILENT, 0), format=LOOPS, VOICE_HEAD_FILTER=8)
    chip.play(3)
    chip.expect(1, 31, 2 * 31 * 64 / 2048 / 2)
    return chip.case('the taps')


@cases(1, program='chip_alone')
def rule_of_the_routes(o, r, turn):
    """A voice in space plays its first channel alone. Its routes 0 and 1 are what the left ear hears, 2 and 3 what the right one hears, and 4 to 7 the voice
    without these filters, whatever mix bins they lead into."""
    chip = Chip()
    chip.write(SPACE_MIXBINS=9 << 24 | 7 << 16 | 8 << 8 | 6)           # as the library sets it
    chip.ears(9, [0x70], [0x60])                       # 16 * 64 / 2048 on the left, half as much on the right
    both = [HALF, -HALF] * 64                          # the two channels side by side: the second is the first turned over
    chip.voice(PLACED, both, volumes=[0] * 8, bins=(6, 7, 8, 9, 10, 11, 12, 13), format=LOOPS | STEREO, VOICE_HEAD_FILTER=9, VOICE_LAST_SAMPLE=63)
    chip.play(3)
    for bin, level in ((6, 1 / 4), (7, 1 / 4), (8, 1 / 8), (9, 1 / 8), (10, 1 / 2), (11, 1 / 2), (12, 1 / 2), (13, 1 / 2)):
        chip.expect(bin, 31, level)
    return chip.case('the routes of a voice in space')


@cases(1, program='chip_alone')
def rule_of_the_headroom(o, r, turn):
    """The headroom of a mix bin makes softer what comes into it, also from the filters for the ears. The register for the headroom of the ears changes nothing.
    That a unit of it is one half is a guess."""
    chip = Chip()
    chip.write(HEADROOM_32=7)
    for bin, headroom in ((0, 0), (1, 1), (2, 3), (4, 0), (5, 2)):
        chip.order(WRITE, REGISTERS['MIXBIN_HEADROOM'] + 4 * bin, headroom)
    chip.ears(9, [0x70], [])                           # 16 * 64 / 2048
    chip.voice(PLACED, [HALF] * 64, volumes=(0, 0), bins=(4, 5, 8, 9, 10, 11, 12, 13), format=LOOPS, VOICE_HEAD_FILTER=9)
    chip.voice(PLAIN, [HALF] * 64, volumes=(0, 0, 0), format=LOOPS)
    chip.play(3)
    for bin, level in ((0, 1 / 2), (1, 1 / 4), (2, 1 / 16), (4, 1 / 4), (5, 1 / 16)):
        chip.expect(bin, 31, level)
    return chip.case('the headroom')


@cases(1, program='chip_alone')
def rule_of_the_points(o, r, turn):
    """Between two samples the chip takes the curve of Lagrange through eight: three in front of the one where the voice is, that one, and four behind it. Each
    counts a whole number of parts of 1/65536. Behind the end of a loop or of a piece of a stream come those with which the voice goes on."""
    chip = Chip()
    # half as fast: each other sample lies in the middle. There the eight count -5, 49, -245, 1225, 1225, -245, 49, -5 parts of 2048
    middle = (-5, 49, -245, 1225, 1225, -245, 49, -5)
    chip.voice(PLAIN, [0] * 8 + [HALF] + [0] * 23, pitch=-4096)
    chip.play()
    for i, part in enumerate(middle):
        chip.expect(0, 2 * (4 + i) + 1, part / 2048 / 2)
    chip.expect(0, 14, 0)
    chip.expect(0, 16, 1 / 2)
    # a quarter as fast: a quarter of the way the eight count -123.75, 1251.25, -6756.75, 56306.25, 18768.75, -4826.25, 1023.75 and -107.25 parts of 65536
    chip.voice(PLAIN + 1, [0] * 4 + [HALF] + [0] * 27, volumes=(SILENT, 0), pitch=-8192)
    chip.play()
    for i, part in enumerate((-107, 1024, -4826, 18769, 56306, -6757, 1251, -124)):
        chip.expect(1, 4 * i + 1, part / 65536 / 2)
    # a loop of eight samples, whose first one is not zero, in its second round
    chip.voice(PLAIN + 2, one_half(8), volumes=(SILENT, SILENT, 0), pitch=-4096, format=LOOPS)
    chip.play(2)
    for i, part in enumerate(middle):
        chip.expect(2, (2 * (4 + i) + 1) % 16, part / 2048 / 2)
    # a stream with two pieces, of which the second one begins with the sample that is not zero
    chip.stream(PLAIN + 3, ([0] * 8, [HALF] + [0] * 23), volumes=(SILENT, SILENT, SILENT, 0), pitch=-4096)
    chip.play()
    for i, part in enumerate(middle):
        chip.expect(3, 2 * (4 + i) + 1, part / 2048 / 2)
    # a voice that gets another position goes on there, and a stream that has run dry with the part that comes then
    chip.voice(PLAIN + 4, [n * 64 for n in range(256)], volumes=(SILENT,) * 4 + (0,))
    chip.stream(PLAIN + 5, ([HALF] * 40,), volumes=(SILENT,) * 5 + (0,), format=STAYS)
    chip.voice(PLAIN + 6, [HALF] * 64, volumes=(SILENT,) * 6 + (0,), pitch=-4096)
    chip.play(2)
    chip.expect(5, 7, 1 / 2)
    chip.expect(5, 8, 0)
    chip.write(VOICE=PLAIN + 4, VOICE_POSITION=200)
    chip.write(VOICE=PLAIN + 5, VOICE_PART_1=chip.pieces - 1 << 8 | 1)
    chip.write(VOICE=PLAIN + 6, VOICE_POSITION=63)     # its last sample
    chip.play()
    chip.expect(4, 20, 220 / 512)
    chip.expect(5, 0, 1 / 2)
    chip.expect(6, 1, sum(middle[:4]) / 2048 / 2)      # behind the last sample is silence
    return chip.case('the points between two samples')


@cases(1, program='chip_alone')
def rule_of_the_volumes(o, r, turn):
    """A volume counts in 1/64 of a decibel. Between whole decibels the factor moves on a straight line, and from 48 dB on a straight line leads to nothing at
    63."""
    chip = Chip()
    # 20 dB are 1 / 10, and 1 dB less than that 0.1122018; 1 dB is 0.8912509; 48 dB are 0.0039811
    for voice, volumes in ((PLAIN, (20 * 64, 32, 19 * 64 + 16, 48 * 64, 48 * 64 + 480, 62 * 64, 63 * 64, SILENT)), (PLAIN + 1, (SILENT,) * 7 + (51 * 64,))):
        chip.voice(voice, [HALF] * 64, volumes=volumes, bins=[bin + 8 * (voice - PLAIN) for bin in range(8)], format=LOOPS)
    chip.play(2)
    for bin, factor in enumerate((1 / 10, (1 + 0.8912509) / 2, 0.1122018 * 3 / 4 + 1 / 10 / 4, 0.0039811, 0.0039811 / 2, 0.0039811 / 15, 0, 0)):
        chip.expect(bin, 31, factor / 2)
    chip.expect(15, 31, 0.0039811 * 12 / 15 / 2)
    return chip.case('the volumes')


@cases(1, program='chip_alone')
def rule_of_the_frame(o, r, turn):
    """What the library changes moves from the old value to the new one on a straight line across one frame: volume factors, sample step, the
    step of a filter, the gain of the equalizer, the two filters that a voice in space has besides, and the taps and the delay of those for the
    ears. Halfway is the 16th of 32 samples."""
    chip, rising = Chip(), [n * 64 for n in range(256)]                # each sample is 1/512 more than the one before
    steady = [HALF] * 64
    chip.voice(PLAIN, steady, format=LOOPS)
    chip.voice(PLAIN + 1, rising, volumes=(SILENT, 0))
    chip.voice(PLAIN + 2, [0] * (FRAME + 15) + [HALF] + [0] * 64, volumes=(SILENT, SILENT, 0), VOICE_MODES=LOW_PASS, VOICE_FILTER_0=0x8000 << 16)
    chip.ears(10, [0x70], [0x70])                      # 16 * 64 / 2048
    chip.ears(11, [0x60], [0x70], later=-32)           # half as much on the left, and on the right as much, but 32 samples later
    chip.voice(PLACED, steady, volumes=(0,), bins=(8, 9, 10, 11, 12, 13, 14, 15), format=LOOPS, VOICE_HEAD_FILTER=10)
    chip.voice(PLACED + 1, rising, volumes=(SILENT, SILENT, 0), bins=(8, 9, 10, 11, 12, 13, 14, 15), VOICE_HEAD_FILTER=10)
    chip.voice(PLAIN + 3, [0] * FRAME + one_half(), volumes=(SILENT,) * 3 + (0,), VOICE_MODES=PEAKING | 1 << 18)               # Q = 1, and no gain
    chip.voice(PLACED + 2, [0] * (FRAME + 15) + one_half(), volumes=(0,) + (SILENT,) * 3 + (0,), bins=(16, 17, 18, 19, 20, 21, 22, 23), VOICE_HEAD_FILTER=10)
    chip.play()
    chip.expect(1, 31, 31 / 512)
    chip.write(VOICE=PLAIN)
    chip.volumes(20 * 64)                              # from 1 to 1 / 10
    chip.write(VOICE=PLAIN + 1, VOICE_PITCH=-4096 << 16)                             # from a whole sample at a time to half of one
    chip.write(VOICE=PLAIN + 2, VOICE_FILTER_0=0x8000 << 16 | -4096 & 0xffff)        # the step of the filter from 1 to 1/2
    chip.write(VOICE=PLACED, VOICE_HEAD_FILTER=11)
    chip.write(VOICE=PLACED + 1, VOICE_HEAD_FILTER=11)
    chip.write(VOICE=PLAIN + 3, VOICE_FILTER_0=8192 << 16)                           # the gain from 0 to 1
    chip.write(VOICE=PLACED + 2, VOICE_FILTER_1=0x8000 << 16 | 0x4000)               # what stays of the last sample: from nothing to 1/4 and to 1/2
    chip.play()
    chip.expect(0, 15, (1 + 1 / 10) / 2 / 2)
    chip.expect(0, 31, 1 / 10 / 2)
    chip.expect(1, 31, (32 + 31 - 31 * 32 / 2 / 64) / 512)             # the steps before the 32nd sample are 1 - 1/64, 1 - 2/64 .. 1 - 31/64
    chip.expect(2, 15, 0)
    chip.expect(2, 16, 3 / 4 / 2 * (1 - 17 / 64))      # the filter takes the sample in with the one step, and gives it back with the next
    chip.expect(8, 15, (1 / 2 + 1 / 4) / 2 / 2)
    chip.expect(8, 31, 1 / 4 / 2)
    chip.expect(10, 15, (32 + 15 - 16) / 512 / 2)
    chip.expect(10, 31, (32 + 31 - 32) / 512 / 2)
    chip.expect(3, 1, 1 / 4 * 2 / 32)                  # with the whole gain it would be 1/4, and then -1/8: see rule_of_the_equalizer
    chip.expect(3, 2, -1 / 8 * 3 / 32)
    for bin, share, tap in ((16, 1 / 4, 1 / 2), (20, 1 / 2, 1)):
        chip.expect(bin, 15, (1 - share * 16 / 32) / 2 * tap)
        chip.expect(bin, 16, (1 - share * 16 / 32) / 2 * share * 17 / 32 * tap)
    return chip.case('the lines across a frame')


@cases(1, program='chip_alone')
def phases_of_the_envelope(o, r, turn):
    """Before its release an envelope has four phases, whose times count in 16 frames: silence, the way up to the full level, that level, and the
    way down to the one that stays. Both ways are straight lines. Mode 0 sustains, mode 1 begins with silence and the others with the way up.
    Only mode 2 is known from the library, the rest is a guess."""
    chip = Chip()
    times = dict(VOICE_ENVELOPE_2_ATTACK=1 << 12 | 2, VOICE_ENVELOPE_2_DECAY=51 << 24 | 1 << 12 | 1)           # 1, 2, 1 and 1; 51 / 255 stays
    for mode in 1, 2:
        chip.voice(PLAIN + mode, [HALF] * 64, volumes=(0,), bins=(mode, 9, 9, 9, 9, 9, 9, 9), format=LOOPS, envelope=mode, **times)
    for frames, first, second in ((16, 0, 1 / 2), (8, 1 / 4, 3 / 4), (16, 3 / 4, 1), (16, 1, 3 / 5), (8, 1, 1 / 5), (8, 3 / 5, 1 / 5), (16, 1 / 5, 1 / 5)):
        chip.play(frames)
        chip.expect(1, 31, first / 2)
        chip.expect(2, 31, second / 2)
    return chip.case('the phases of the envelope', 'rough levels')


@cases(1, program='chip_alone')
def compressed_samples(o, r, turn):
    """IMA ADPCM, a public format: a block for two channels has the first sample of each with the number of its step, and then 4 bits for the way to each next
    one, eight for the left channel, eight for the right one, and so on. Each step has another number, which grows after a long way."""
    def block_of_two(left, right, codes):
        """left, right: the first sample and the number of the step; codes: 16 for each channel, of 64."""
        ways = [codes[channel][8 * part:8 * part + 8] for part in range(2) for channel in range(2)]
        return struct.pack('<hBxhBx', *left, *right) + bytes(way[i] | way[i + 1] << 4 for way in ways for i in range(0, 8, 2)) + bytes(48)

    chip = Chip()
    quiet = (0, 0), [0, 11, 17, 25, 11, 13, -12, 22, 26, 81], [7, 1, 2, 12, 0, 15, 4, 0, 6, 0, 0, 0, 0, 0, 0, 0]
    loud = (-32760, 88), [-32760, -32768, 28668, 32767, 28672, 32396, 22240, 25317, 28115], [15, 7, 7, 8, 0, 9, 0, 0] + [0] * 8
    first = block_of_two(quiet[0], loud[0], (quiet[2], loud[2]))
    second = block_of_two((5000, 0), (-6000, 0), ([0] * 16, [0] * 16))
    chip.voice(PLAIN, first + second, volumes=(0, 0), format=STEREO, size=COMPRESSED, VOICE_LAST_SAMPLE=127)
    chip.play()
    for bin, (_, samples, _) in enumerate((quiet, loud)):
        for i, sample in enumerate(samples):
            chip.expect(bin, i, sample / 32768)
    chip.play(2)
    chip.expect(0, 0, 5000 / 32768)
    chip.expect(1, 0, -6000 / 32768)
    return chip.case('compressed samples')


@cases(1, program='chip_alone')
def rule_of_the_release(o, r, turn):
    """The release of an envelope holds the level for one frame. Then the level sinks to e^(-t / 2R) after t frames, where R is the time in the register, and
    from 11 R on a straight line leads to nothing at 15 R."""
    chip = Chip()
    chip.voice(PLAIN, [HALF] * 64, format=LOOPS, VOICE_LFO_DELTA=2)    # R = 2, in the low 12 bits
    chip.play()
    chip.write(VOICE_RELEASE=PLAIN)
    # e^-1 is 0.3678794, e^-5.5 is 0.0040868
    for frames, level in ((1, 1), (4, 0.3678794), (11 * 2 - 4, 0.0040868), (2 * 2, 0.0040868 / 2), (2 * 2, 0)):
        chip.play(frames)
        chip.expect(0, 31, level / 2)
    return chip.case('the release', 'rough levels')


@cases(1, program='chip_alone')
def rule_of_the_equalizer(o, r, turn):
    """The equalizer adds G * q * band to a sound, where G is its gain / 8192 and q is 2^-Q. At its frequency that makes the sound 1 + G times as loud. The tone
    here has 8,000 Hz, for which the register is 0, and repeats after six samples. In mode 3 the low-pass filter comes first: one without resonance lets its
    own frequency through as loud as it is, one sample later at 8,000 Hz. A low-pass filter changes nothing at 0 Hz."""
    chip, high = Chip(), 7094
    tone = [high, high, 0, -high, -high, 0]
    chip.voice(PLAIN, tone, format=LOOPS, VOICE_MODES=PEAKING | 1 << 18, VOICE_FILTER_0=8192 << 16)                  # G = 1, Q = 1
    chip.voice(PLAIN + 1, tone, volumes=(SILENT, 0), format=LOOPS, VOICE_MODES=PEAKING, VOICE_FILTER_0=-12288 << 16)              # G = -1.5, Q = 0
    chip.voice(PLAIN + 2, one_half(), volumes=(SILENT, SILENT, 0), VOICE_MODES=PEAKING | 1 << 18, VOICE_FILTER_0=8192 << 16)
    chip.voice(PLAIN + 3, tone, volumes=(SILENT, SILENT, SILENT, 0), format=LOOPS, VOICE_MODES=LOW_PASS | PEAKING, VOICE_FILTER_0=0x8000 << 16,
               VOICE_FILTER_1=8192 << 16)
    chip.voice(PLAIN + 4, [HALF] * 64, volumes=(SILENT,) * 4 + (0,), format=LOOPS, VOICE_MODES=LOW_PASS, VOICE_FILTER_0=0x8000 << 16 | -2048 & 0xffff)
    chip.play()
    for sample, level in enumerate((1 / 2, 1 / 4, -1 / 8)):            # the band is 1/2 behind the first sample, and -1/4 behind the next one
        chip.expect(2, sample, level)
    chip.play(7)                                       # until nothing is left of the beginning
    for sample in range(6):
        now = tone[(7 * FRAME + sample) % 6] / 32768
        chip.expect(0, sample, 2 * now)
        chip.expect(1, sample, -now / 2)
        chip.expect(3, sample, 2 * tone[(7 * FRAME + sample - 1) % 6] / 32768)
    chip.expect(4, 31, 1 / 2)
    return chip.case('the equalizer')


@cases(1, program='chip_alone')
def rule_of_the_oscillators(o, r, turn):
    """An oscillator goes up and down on straight lines, and up first. In each of the 1,500 frames of a second it turns by its speed / 65536. One unit of its
    depth is 8/64 of a decibel for the volume, 32 for the pitch and 256 for the frequency of a filter, of which 4,096 are an octave."""
    chip, rising = Chip(), [n * 8 for n in range(4096)]                # each sample is 1/4096 more than the one before
    speed = 512 << 12                                  # of the first oscillator: a quarter of a turn in 32 frames
    chip.voice(PLAIN, [HALF] * 64, volumes=(20 * 64,), format=LOOPS, VOICE_LFO_DELTA=speed, VOICE_LFO_AMOUNT=8)                # 8 units are a decibel
    chip.voice(PLAIN + 1, [HALF] * 64, volumes=(SILENT, 20 * 64), format=LOOPS, VOICE_LFO_DELTA=speed, VOICE_LFO_AMOUNT=8, VOICE_LFO_DELAY=32)
    chip.voice(PLAIN + 2, rising, volumes=(SILENT, SILENT, 0), VOICE_LFO_DELTA=speed, VOICE_LFO_AMOUNT=(-128 & 0xff) << 8)     # an octave down
    chip.voice(PLAIN + 3, rising, volumes=(SILENT,) * 3 + (0,), VOICE_LFO_DELTA=512 << 22, VOICE_LFO_AMOUNT=-128 << 24)        # the same with the second
    chip.voice(PLAIN + 4, [0] * 64 + one_half(), volumes=(SILENT,) * 4 + (0,), format=LOOPS, VOICE_LAST_SAMPLE=63, VOICE_MODES=LOW_PASS,
               VOICE_FILTER_0=0x8000 << 16, VOICE_LFO_DELTA=speed, VOICE_LFO_AMOUNT=(-16 & 0xff) << 16)
    chip.play(17)                                      # half way up: 19.5 dB, between those of 19 and 20
    chip.expect(0, 31, (0.1122018 + 1 / 10) / 2 / 2)
    chip.expect(1, 31, 1 / 10 / 2)
    chip.play(15)
    for voice in PLAIN + 2, PLAIN + 3, PLAIN + 4:      # at their highest place, which comes now, these stop turning
        chip.write(VOICE=voice, VOICE_LFO_DELTA=0)
    chip.play()
    chip.expect(0, 31, 0.1122018 / 2)
    chip.expect(1, 31, 1 / 10 / 2)                     # it has waited until now
    chip.write(VOICE=PLAIN + 2, VOICE_POSITION=100)
    chip.write(VOICE=PLAIN + 3, VOICE_POSITION=100)
    chip.write(VOICE=PLAIN + 4, VOICE_LAST_SAMPLE=127, VOICE_POSITION=64)
    chip.play()
    chip.expect(2, 30, (100 + 30 / 2) / 4096)
    chip.expect(3, 30, (100 + 30 / 2) / 4096)
    for sample, level in enumerate((0, 1 / 8, 5 / 32)):                # of a step of 1/2: an octave down is half of the one at 8,000 Hz
        chip.expect(4, sample, level)
    chip.play(31 + 32)
    chip.expect(0, 31, 0.0891251 / 2)                  # 21 dB, at the lowest place
    chip.expect(1, 31, 1 / 10 / 2)                     # in the middle again, on its way down
    return chip.case('the oscillators')


@cases(1, program='chip_alone')
def rule_of_the_mix_bins(o, r, turn):
    """A mix bin has 24 bits: what goes beyond 1 is cut off. So is the sum of the voices that another voice plays on, before that gives it its volume, and the
    headroom in its format makes it softer. That a unit of this is one half, too, is a guess."""
    chip = Chip()
    for voice, bin in ((PLAIN, 24), (PLAIN + 1, 25)):  # these play the last mix bin, the second one after the first has emptied it
        chip.voice(voice, [0], volumes=(20 * 64,), bins=(bin, 1, 2, 3, 4, 5, 6, 7), format=MIXES | (voice - PLAIN) << 13)
        for other in range(3):                         # one and a half together. A voice that starts later comes first in the list
            chip.voice(PLAIN + 10 * (voice - PLAIN + 1) + other, [HALF] * 64, volumes=(0, 0), bins=(31, voice - PLAIN, 2, 3, 4, 5, 6, 7), format=LOOPS)
    for other in range(3):
        chip.voice(PLAIN + 40 + other, [-HALF] * 64, volumes=(0,), bins=(10, 1, 2, 3, 4, 5, 6, 7), format=LOOPS)
    chip.play(2)
    chip.expect(0, 31, 1 - 1 / (1 << 23))
    chip.expect(10, 31, -1)
    chip.expect(24, 31, 1 / 10)
    chip.expect(25, 31, 1 / 10 / 2)
    return chip.case('the mix bins')


@cases(1, program='chip_alone')
def what_comes_back(o, r, turn):
    """What the effects leave in mix bins 11 through 30 lies in the memory for the next frame, 32 samples of 24 bits in four bytes each, and a
    buffer plays it from there in a loop. No sample of an older frame may come with it. That this takes just one frame is a guess."""
    chip = Chip()
    chip.voice(PLAIN, [n * 64 for n in range(256)], bins=(11, 1, 2, 3, 4, 5, 6, 7))                    # each sample is 1/512 more than the one before
    chip.write(PAGE=RETURNS_PAGE, PAGE_ADDRESS=RETURNS)
    chip.voice(PLAIN + 1, [0], volumes=(SILENT, 0), format=LOOPS, size=SAMPLES_24, VOICE_SAMPLES=RETURNS_PAGE * PAGE,
               VOICE_LAST_SAMPLE=FRAME - 1)
    chip.play(3)
    for sample in (0, 1, 3, 4, 31):
        chip.expect(1, sample, (FRAME + sample) / 512)
    return chip.case('what comes back')


RULES = [rule_of_the_taps, rule_of_the_routes, rule_of_the_headroom, rule_of_the_points, rule_of_the_volumes, rule_of_the_frame, rule_of_the_release,
         rule_of_the_equalizer, rule_of_the_oscillators, rule_of_the_mix_bins, what_comes_back,
         phases_of_the_envelope, compressed_samples]
