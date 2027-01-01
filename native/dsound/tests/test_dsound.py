"""The sound tests compare call results, ordered register writes, shared memory checksums and effect states.
See with_64_bits for what the 64-bit builds omit. native/dsound/program.cpp makes the calls on both sides.
The original runs in the emulator (original_sound.py)."""
import os
import random
import re
import struct
import subprocess

import chip_rules
import entries
from beside import ROOT, block, cases, number
from compare_values import values_of
from calculating import Calculations, samples_near
from original_sound import CODEC, WINDOW, OriginalSound

SOURCE = open(os.path.join(ROOT, 'native', 'dsound', 'program.cpp'), encoding='utf-8').read()
CALLS = re.findall(r'\b_call_(\w+)', re.search(r'enum e_call\n\{(.*?)\};', SOURCE, re.S)[1])
IGNORE_STOPS, OVERWRITE_ENCODER, FAIL_ENCODER, USE_UP_MEMORY, FILE, DEFER_OUTPUT, BEGIN_OUTPUT, WATCH_BUFFER = range(8)      # e_disturbance in program.cpp
ONLY_STOP = 0x100                                      # k_only_stop there
FILE_IS_WELL, FILE_IS_MISSING, FILE_IS_EMPTY, FILE_CANNOT_BE_READ = range(4)         # e_file_trouble in console/system.h
NONE = 0xffffffff
FRAME = 6667                                      # a frame of the chip, in units of 100 ns

PCM, PACKED, EXTENSIBLE = 1, 0x69, 0xfffe         # kinds of samples: WAVE_FORMAT_ numbers
IN_SPACE, MIXES, MUTE_FAR, TAKES_LATE, PLAYS_RETURN, PLAYS_RETURN_ONLY, FIRST_64, WANTS_RESULT, PACKET_PER_PART, PACKETS_AT_ONCE = (
    0x10, 0x2000, 0x20000, 0x40000, 0x80000, 0x100000, 0x200000, 0x400000, 0x20000000, 0x40000000)       # k_voice_ numbers of include/dsound_parameters.h
STEREO, MONO, SURROUND, ENCODED = 0, 1, 2, 0x10000         # settings of the speakers: k_speakers_ numbers, there; ENCODED can come with each of the others
FROM_START, LOOPING, WITH_GROUP = 2, 1, 4         # k_play_ numbers of include/dsound_device.h
FLUSH_LATER, FLUSH_BY_RELEASE, FLUSH_AFTER_RELEASE = 1, 2, 4               # k_flush_ numbers of include/media_objects.h
FIRST_RETURN, MIXING = 11, 31                     # mix bins: the first for the effects, and that of the buffers with MIXES; _mixbin_ numbers of dsound_parameters.h
DEFERRED = 1                                      # a change that counts only from the next `commit` on
BLOCKS = ('results', 'writes', 'memory', 'effects')        # of the answer to each call; each begins with the number of the call


def real(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


class Row:
    """A row of calls. The methods add one, with random arguments that a game could give, or make up such arguments."""
    def __init__(self, r):
        self.r, self.message = r, []
        self.has_errors = False                   # of the signal processors, see effect_call
        self.most_samples = 50000                 # bytes in a piece for a stream, or some more
        self.samples, self.buffers, self.streams, self.packets, self.has_effects = {}, {}, {}, 0, 0

    def add(self, call, *arguments):
        self.message.append(number(CALLS.index(call)) + b''.join(a if isinstance(a, bytes) else number(a) for a in arguments))

    # ---- values

    def format(self, channels=None, extensible=True):
        """A format as s_wave_format, with the mask of the speakers and the kind of an extensible one."""
        r = self.r
        channels = channels or r.choice((1, 1, 1, 2, 2, 4, 6, 3, 5))
        tag = r.choice((PCM, PCM, PACKED)) if channels <= 2 else PCM
        bits = 4 if tag == PACKED else r.choice((8, 16, 16, 16, 24, 32))
        size = 36 * channels if tag == PACKED else channels * bits // 8
        rate = r.choice((8000, 11025, 22050, 32000, 44100, 48000, 48000, r.randint(1000, 190000)))
        mask, kind = 0, tag
        if extensible and r.random() < 0.15:
            tag, mask = EXTENSIBLE, r.choice((0, 3, 0x33, 0x3f, r.randrange(1 << 6)))
        self.block, self.bits, self.channels = size, bits, channels
        return tag, channels, rate, size, bits, mask, kind

    def mixbins(self):
        """A list of mix bins with volumes, or none."""
        r = self.r
        if r.random() < 0.2:
            return (NONE,)
        count = r.randint(1, 8)
        return (count, *(v for _ in range(count) for v in (r.randrange(31), self.volume())))

    def some_volumes(self):
        """The same, but never none."""
        mixbins = self.mixbins()
        return mixbins if mixbins[0] != NONE else (1, 0, self.volume())

    def volume(self):
        r = self.r
        return r.choice((0, 0, -600, -r.randint(0, 3000), -r.randint(0, 10000), -10000))

    def filter(self):
        """An s_filter, or none."""
        r = self.r
        return (0,) if r.random() < 0.1 else (1, r.randrange(4), r.randrange(8), *(r.randrange(1 << 16) for _ in range(4)))

    def pass_time(self, frames=None):
        r = self.r
        some = r.choice((0, 1, FRAME, FRAME * 3, r.randrange(FRAME * 60), r.randrange(FRAME * 300)))
        self.add('pass_time', some if frames is None else FRAME * frames)

    def place(self):
        """A place in the room, or a vector: often on an axis, at the same place, or far away."""
        r = self.r
        scale = r.choice((0.1, 1.0, 1.0, 10.0, 10.0, 300.0))
        return tuple(real(r.choice((0.0, 0.0, 1.0, -1.0, r.uniform(-1, 1), r.uniform(-1, 1))) * scale) for _ in range(3))

    def deferred(self):
        return self.r.random() < 0.4

    # ---- the device

    def console(self, speakers=STEREO, cable=1, forced=NONE, codec_is_dead=False):
        """Sets up the console: the setting of the speakers, the kind of video cable, the setting that the game forces, and whether the codec never answers.
        And chooses the 3-D functions, which has to come before the first sound."""
        self.add('console', speakers, cable, forced, codec_is_dead)
        self.add('use_3d')

    def begin(self):
        """Sets up the console and makes the device."""
        r = self.r
        self.console(r.choice((STEREO, MONO, SURROUND, ENCODED, ENCODED | SURROUND, ENCODED | MONO)), cable=r.choice((0, 1, 1, 3, 6)),
                     forced=r.choice((NONE, NONE, STEREO, SURROUND, ENCODED | SURROUND, 3, 0x40000)))        # the last two do not exist
        self.add('create_device')
        self.add('caps')
        self.add('speakers')

    def end(self):
        """Gives everything back, in a random order."""
        r = self.r
        things = [('buffer_release', n) for n in self.buffers] + [('stream_release', n) for n in self.streams]
        r.shuffle(things)
        for call, slot in things:
            self.add(call, slot)
        self.add('work')
        self.add('caps')
        self.add('release_device', 1)

    # ---- buffers

    def some_samples(self, size=None):
        """Has the program load samples. Returns the number of the piece and its size."""
        r = self.r
        slot = len(self.samples) % 32
        size = size or r.choice((r.randint(200, 3000), r.randint(2000, 20000), r.randint(4000, 60000)))
        self.samples[slot] = size
        self.add('samples', slot, block(r.randbytes(size)))
        return slot, size

    def create_buffer(self, flags=None):
        """Makes a buffer, and mostly gives it samples."""
        r = self.r
        slot = len(self.buffers)
        if slot >= 32:
            return
        if flags is None:
            flags = r.choice((0, 0, 0, TAKES_LATE, FIRST_64, WANTS_RESULT, MIXES, PLAYS_RETURN, PLAYS_RETURN_ONLY))
        form = self.format(1 if flags & (IN_SPACE | FIRST_64) and r.random() < 0.8 else None)
        own = r.randint(1, 100) * self.block if r.random() < 0.3 and not flags & (MIXES | PLAYS_RETURN | PLAYS_RETURN_ONLY) else 0
        self.buffers[slot] = dict(flags=flags, block=self.block, size=own, reads=flags & (MIXES | PLAYS_RETURN | PLAYS_RETURN_ONLY))
        self.add('create_buffer', slot, flags, own, *form, *(self.mixbins() if r.random() < 0.4 else (NONE,)), r.randint(11, 30))
        if own:
            self.add('buffer_fill', slot, 0, block(r.randbytes(own)))
        elif not self.buffers[slot]['reads']:
            self.set_data(slot)

    def create_buffer_only(self):
        """Makes a buffer without samples, or with room for some."""
        r = self.r
        slot = len(self.buffers)
        flags = r.choice((0, IN_SPACE, WANTS_RESULT, MIXES, TAKES_LATE))
        form = self.format(1 if flags else None)
        self.buffers[slot] = dict(flags=flags, block=self.block, size=0, reads=True)
        self.add('create_buffer', slot, flags, r.choice((0, 0 if flags == MIXES else r.randint(1, 100) * self.block)), *form, NONE, 0)

    def set_data(self, slot):
        r, buffer = self.r, self.buffers[slot]
        if buffer['reads']:
            return
        if r.random() < 0.1:                      # memory of its own
            buffer['size'] = r.randint(1, 50) * buffer['block']
            self.add('buffer_data', slot, NONE, 0, buffer['size'])
            self.add('buffer_fill', slot, 0, block(r.randbytes(buffer['size'])))
            return
        piece, size = self.some_samples(max(r.randint(200, 40000), buffer['block'] * 3))
        offset = r.choice((0, 0, r.randrange(size // 2)))
        buffer['size'] = max(1, (size - offset) // buffer['block']) * buffer['block']
        self.add('buffer_data', slot, piece, offset, buffer['size'])

    def time(self):
        """A time for an end: at once, from now on, or one that has passed."""
        r = self.r
        value = r.choice((0, -r.randrange(FRAME * 100), -r.randrange(FRAME * 100), 1000))
        return value & 0xffffffff, value >> 32 & 0xffffffff

    def buffer_call(self):
        """One of the calls for a buffer."""
        r = self.r
        slot = r.choice(list(self.buffers))
        buffer = self.buffers[slot]
        size = buffer['size']
        calls = [(5, 'buffer_play', lambda: (r.choice((0, LOOPING, FROM_START, FROM_START | LOOPING, 0, LOOPING)),)), (2, 'buffer_stop', lambda: ()),
                 (2, 'buffer_stop_at', lambda: (*self.time(), r.choice((0, 1, 3, 1)))), (2, 'buffer_pause', lambda: (r.choice((0, 0, 1, 1, 3)),)),
                 (2, 'buffer_status', lambda: ()), (3, 'buffer_volume', lambda: (self.volume(),)),
                 (2, 'buffer_rate', lambda: (r.choice((0, 48000, 22050, r.randint(100, 200000))),)), (2, 'buffer_filter', self.filter),
                 (1, 'buffer_headroom', lambda: (r.choice((0, 600, r.randrange(2000))),)), (2, 'buffer_mixbins', self.mixbins),
                 (2, 'buffer_mixbin_volumes', self.some_volumes), (2, 'buffer_levels', lambda: ())]
        if size:
            calls += [(3, 'buffer_get_position', lambda: ()), (2, 'buffer_set_position', lambda: (r.choice((0, size, r.randrange(size + size // 4 + 1))),)),
                      (1, 'buffer_lock', lambda: (r.randrange(size), r.randint(1, size), r.randrange(4)))]
        if buffer['flags'] & IN_SPACE:
            calls += [(12, 'buffer_place', lambda: (*self.place(), self.deferred())), (2, 'buffer_cone_volume', lambda: (self.volume(), self.deferred())),
                      (2, 'buffer_max_distance', lambda: (real(r.choice((1e9, r.uniform(1, 500)))), self.deferred())),
                      (2, 'buffer_min_distance', lambda: (real(r.uniform(0.1, 20)), self.deferred())),
                      (1, 'buffer_doppler', lambda: (real(r.uniform(0, 10)), self.deferred())),
                      (2, 'buffer_rolloff', lambda: (real(r.uniform(0, 10)), self.deferred())), (4, 'buffer_reverb', self.voice_reverb)]
        _, call, arguments = r.choices(calls, [c[0] for c in calls])[0]
        self.add(call, slot, *arguments())

    def voice_reverb(self):
        """An s_voice_reverb_values, with `deferred` in front."""
        r = self.r
        return (self.deferred(), self.volume(), self.volume(), self.volume(), self.volume(), real(r.uniform(0, 10)), self.volume(), real(r.uniform(0, 1)),
                self.volume(), real(r.uniform(0, 1)))

    # ---- streams

    def create_stream(self, flags=None):
        r = self.r
        slot = len(self.streams)
        if slot >= 32:
            return
        if flags is None:
            flags = r.choice((0, 0, TAKES_LATE, PACKET_PER_PART, PACKETS_AT_ONCE, FIRST_64, PACKETS_AT_ONCE | TAKES_LATE))
        form = self.format(1 if flags & FIRST_64 else None)
        while self.bits == 24:                    # a stream has no form for samples of three bytes
            form = self.format()
        self.streams[slot] = dict(flags=flags, block=self.block)
        self.add('create_stream', slot, flags, r.randint(1, 6), *form, r.random() < 0.7, *(self.mixbins() if r.random() < 0.4 else (NONE,)))

    def add_packet(self, slot):
        r, size = self.r, self.streams[slot]['block']
        if not self.samples or r.random() < 0.3:
            self.some_samples(r.randint(size * 2 + 64, size * 2 + self.most_samples))
        piece = r.choice([n for n, s in self.samples.items() if s > size + 64] or [self.some_samples(size * 3 + 64)[0]])
        offset = r.choice((0, r.randrange(64)))
        blocks = (self.samples[piece] - offset) // size
        self.packets += 1
        self.add('stream_packet', slot, piece, offset, r.randint(1, blocks) * size, self.packets, self.packets % 16)

    def stream_call(self):
        r = self.r
        slot = r.choice(list(self.streams))
        outputs = [n for n, b in self.buffers.items() if b['flags'] & (MIXES | PLAYS_RETURN)]
        calls = [(8, None, None), (3, 'stream_status', lambda: ()), (1, 'stream_info', lambda: ()), (2, 'stream_end', lambda: ()),
                 (1, 'stream_flush', lambda: ()), (2, 'stream_flush_at', lambda: (*self.time(), r.choice((0, 1, 2, 4, 6, 5)))),
                 (3, 'stream_pause', lambda: (r.choice((0, 0, 1, 4) if self.streams[slot]['flags'] & TAKES_LATE else (0, 0, 1, 3, 4)),)),
                 (3, 'stream_volume', lambda: (self.volume(),)),
                 (2, 'stream_pitch', lambda: (r.choice((0, -4096, r.randint(-40000, 10000))),)), (2, 'stream_oscillator', self.oscillator),
                 (3, 'stream_envelope', self.envelope), (2, 'stream_filter', self.filter), (1, 'stream_headroom', lambda: (r.randrange(1000),)),
                 (2, 'stream_mixbins', self.mixbins), (2, 'stream_mixbin_volumes', self.some_volumes), (2, 'stream_levels', lambda: ()),
                 (2 if outputs else 0, 'stream_output', lambda: (r.choice((NONE, *outputs)),))]
        _, call, arguments = r.choices(calls, [c[0] for c in calls])[0]
        if call:
            self.add(call, slot, *arguments())
        else:
            self.add_packet(slot)

    def oscillator(self):
        """An s_oscillator."""
        r = self.r
        return (r.choice((0, 1, 0, 1, 2)), r.randrange(0x10000), r.randrange(0x400), *(r.randint(-128, 127) for _ in range(3)))

    def envelope(self):
        """An s_envelope. Mostly it is that for the volume, with short times."""
        r = self.r
        return (r.choice((1, 1, 1, 0, 2)), r.choice((0, 1, 2, 2, 2)), *(r.choice((0, r.randrange(8), r.randrange(0x1000))) for _ in range(5)),
                r.randrange(256), r.randint(-128, 127), r.randint(-128, 127))

    # ---- streams that play into buffers in space

    def start_sound(self, slot):
        """Starts a new sound with a stream, which plays into one of the buffers in space: all calls that a game makes for that, in its order."""
        r = self.r
        self.add('stream_pause', slot, 0)
        # the envelope for the volume, an s_envelope: the sound comes at once or slowly, stays at its full volume, and is released within a third of a second
        attack, release = r.choice((0, 0, r.randrange(40))), r.randrange(1, 32)            # in units of 512 samples
        self.add('stream_envelope', slot, 1, 2, 0, attack, 0, 0, release, 255, 0, 0)
        self.add('stream_output', slot, r.choice(list(self.buffers)))
        self.add('stream_volume', slot, -r.randrange(3000))
        others = r.sample(range(FIRST_RETURN, MIXING), r.randrange(4))
        self.add('stream_mixbins', slot, len(others) + 1, *(v for mixbin in others for v in (mixbin, self.volume())), MIXING, -r.randrange(3000))
        self.add('stream_pitch', slot, r.randint(-6000, 2000))
        for _ in range(r.choice((1, 1, 2))):
            self.add_packet(slot)
        if r.random() < 0.7:
            self.add('stream_end', slot)

    def end_sound(self, slot):
        """Ends the sound of a stream: by the release of its envelope, or at once."""
        if self.r.random() < 0.7:
            self.add('stream_flush_at', slot, 0, 0, FLUSH_BY_RELEASE | FLUSH_LATER)
        else:
            self.add('stream_flush', slot)

    def picture(self):
        """What a game tells the library in each picture, and the time that a picture takes. Places and directions count for all buffers at once."""
        r = self.r
        for slot in self.buffers:
            self.add('buffer_place', slot, *self.place(), DEFERRED)
            if r.random() < 0.5:
                self.add('buffer_volume', slot, -r.randrange(3000))
            if r.random() < 0.3:
                self.add('buffer_reverb', slot, DEFERRED, *self.voice_reverb()[1:])
            if r.random() < 0.1:
                self.add('buffer_filter', slot, *self.filter())
        self.add('commit')
        self.pass_time(50)                        # a thirtieth of a second
        self.add('work')

    # ---- the sound of a movie

    def movie_open(self, own_device):
        """Opens a track. The length of the movie says how much has to be there before it starts to play."""
        r = self.r
        self.movie_rate, self.movie_bits, self.movie_channels = r.choice((11025, 22050, 32000, 44100, 48000)), r.choice((8, 16, 16)), r.choice((1, 2, 2))
        self.add('movie_open', own_device, self.movie_rate, self.movie_bits, self.movie_channels, r.choice((0, 30, 2997)), r.choice((1, 100)),
                 r.randint(1, 3000))

    def movie_call(self):
        r = self.r
        second = self.movie_rate * self.movie_channels * self.movie_bits // 8
        bins = [r.randrange(31) for _ in range(9)]            # one more than a track can have
        call, arguments = r.choices((('movie_feed', lambda: (block(r.randbytes(r.randint(1, second // 4) * 4)),)),
                                     ('movie_volume', lambda: (r.choice((0, 32767, 40000, r.randrange(100), r.randrange(32768))),)),
                                     ('movie_pan', lambda: (r.choice((70000, r.randrange(70000))),)),
                                     ('movie_mixbins', lambda: (*bins, r.choice((9, r.randrange(9))))),
                                     ('movie_mixbin_volumes', lambda: (*bins, *(r.randrange(40000) for _ in bins), r.choice((9, r.randrange(9))))),
                                     ('movie_turn_on', lambda: (r.randrange(2),)), ('movie_pause', lambda: (r.randrange(2),))),
                                    (24, 2, 2, 2, 2, 3, 1))[0]
        self.add(call, *arguments())

    # ---- the listener

    def listener_call(self):
        r = self.r
        call = r.choice(('position', 'position', 'orientation', 'distance_factor', 'doppler_factor', 'rolloff_factor', 'commit', 'commit'))
        if call == 'position':
            self.add(call, *self.place(), self.deferred())
        elif call == 'orientation':
            front = r.choice(((0, 0, 1), (1, 0, 0), (0, 0, -1), (0.6, 0, 0.8), (r.uniform(-1, 1), 0, r.uniform(-1, 1))))
            self.add(call, *map(real, (*front, 0, 1, 0)), self.deferred())
        elif call == 'commit':
            self.add(call)
        else:
            self.add(call, real(r.choice((1.0, r.uniform(0, 10)))), self.deferred())

    # ---- effects

    def load_effects(self, from_section=None):
        """Makes up an image: a head, code, the states of the effects, and the encrypted table of them (src/dsound/effects.cpp). The first effect has the
        state of a reverb: the ends of its delay lines are there, which the library asks for. from_section: whether the image comes from a section of the
        program, not from a file; None = by chance."""
        r = self.r
        count = r.randint(1, 4)
        states = [0x220] + [r.randrange(16, 200) * 4 for _ in range(count - 1)]
        codes = [r.randrange(8, 100) * 4 for _ in range(count)]
        code = b''.join(r.randbytes(n) for n in codes)
        data = bytearray(r.randbytes(sum(states)))
        for line in range(14):
            struct.pack_into('<II', data, 0xa8 + 8 * line, 0, r.randrange(100, 8000) * 4)
        start, table, scratch = 0x818 + len(code), b'', r.choice((0, 0x1000, 0x3800))
        at_code, at_state = 0x818, start
        for n in range(count):
            table += struct.pack('<8I', at_code, codes[n], at_state, states[n], r.randrange(0x100) * 4, 4, 0xc000 + n * 16, 16)
            at_code, at_state = at_code + codes[n], at_state + states[n]
        image = (r.randbytes(0x800) + struct.pack('<6I', 0, len(code) // 4, 0x818, len(data) // 4, 0, 0) + code + data
                 + struct.pack('<II', count, scratch) + table + r.randbytes(8 * count))
        self.has_effects, self.states = count, states
        self.add('load_effects', r.randrange(2) if from_section is None else from_section, r.choice((0, 0, NONE)), block(image))

    def effect_call(self):
        r = self.r
        if not self.has_effects or r.random() < 0.1:
            self.load_effects()
            return
        # Three variables of the original share an address, so that after an error of a signal processor it takes one for another, if set_effect_units was
        # there before (c_hardware::init_ring_registers): a row has either such errors or that call
        call, effect = r.choice(('get', 'set', 'set', *(() if self.has_errors else ('units', 'units')))), r.choice((*range(self.has_effects), 9))
        size = self.states[effect] if effect < self.has_effects else 64
        first = r.randrange(size // 4) * 4
        if effect == 0 and call == 'set':
            first = max(first, 0x118)             # not in front of the parameters: there are the lengths of the reverb's delay lines
        length = r.randint(1, size - first)
        if call == 'get':
            self.add('get_effect', effect, first, length)
        elif call == 'set':
            self.add('set_effect', effect, first, r.randrange(2), block(r.randbytes(length)))
        else:
            kind = r.choice((4, 10, 12))
            if kind == 12:
                effect = 0
            elif effect < self.has_effects and size < 0x1c + 44:
                return
            self.add('set_effect_units', effect, r.randrange(2), block(struct.pack('<I', kind) + self.units(kind)))

    def units(self, kind):
        """The values of an effect in hertz, decibels and seconds: two filters, one filter, or a reverb."""
        r = self.r
        one = (r.uniform(20, 20000), r.uniform(-20, 20), r.uniform(0.1, 10))
        if kind == 10:
            values = struct.pack('<3f', *one)
        elif kind == 4:
            values = struct.pack('<7f', r.uniform(-1.2, 1.2), *one, r.uniform(20, 20000), r.uniform(-20, 20), r.uniform(0.1, 10))
        else:                                     # within the limits of the guideline I3DL2
            values = struct.pack('<iifffififfff', -r.randint(0, 10000), -r.randint(0, 10000), r.uniform(0, 10), r.uniform(0.1, 20), r.uniform(0.1, 2),
                                 r.randint(-10000, 1000), r.uniform(0, 0.3), r.randint(-10000, 2000), r.uniform(0, 0.1), r.uniform(0, 100),
                                 r.uniform(0, 100), r.uniform(20, 20000))
        return values.ljust(48, b'\0')


def blocks(said):
    """Takes the answer of the program apart: a list of (name, block)."""
    at, found = 0, []
    while at < len(said):
        size = struct.unpack_from('<I', said, at)[0]
        found.append((BLOCKS[len(found) % len(BLOCKS)], said[at + 4:at + 4 + size]))
        at += 4 + size
    return found


def finish(o, row, name, turn):
    """Runs a row with the original. Returns the case as beside.py wants it. Without the original, for --show, there is no answer."""
    message = b''.join(row.message)
    return f'{name} {turn}, {len(row.message)} calls', message, blocks(o.answer(message)) if o else []


@cases(1)
def short_sound(o, r, turn):
    """The row that docs/NATIVE_SOUND.md follows: a sound of one channel, 16 bits and 22,050 samples a second, a tenth of a second long."""
    size = 2 * 2205
    row = Row(r)
    row.console()
    row.add('create_device')
    row.add('samples', 0, block(bytes(size)))
    row.add('create_buffer', 0, 0, 0, PCM, 1, 22050, 2, 16, 0, PCM, NONE, 0)
    row.add('buffer_data', 0, 0, 0, size)
    row.add('buffer_play', 0, 0)
    row.pass_time(160)
    row.add('buffer_status', 0)
    return finish(o, row, 'a short sound', turn)


@cases(12)
def without_device(o, r, turn):
    """The first buffer or stream makes the device by itself, and the last one takes it along."""
    row = Row(r)
    row.console(r.choice((STEREO, SURROUND, ENCODED)))
    for make in r.sample((row.create_buffer, row.create_buffer, row.create_stream), 3):
        make()
    for _ in range(12):
        row.buffer_call()
        row.stream_call()
        if r.random() < 0.3:
            row.pass_time()
    row.add('stream_share', 0)
    things = [('buffer_release', 0), ('buffer_release', 1), ('stream_release', 0)]
    r.shuffle(things)
    for call, slot in things:
        row.add(call, slot)
    return finish(o, row, 'without a device', turn)


@cases(12)
def forced_ends(o, r, turn):
    """Voices that the chip does not let go when they are stopped: after half a second the library takes them out of the lists itself."""
    row = Row(r)
    row.begin()
    for _ in range(r.randint(2, 4)):
        row.create_buffer(flags=r.choice((0, IN_SPACE, TAKES_LATE)))
    row.create_stream(flags=r.choice((0, TAKES_LATE)))
    for slot in row.buffers:
        row.add('buffer_play', slot, LOOPING)
    for _ in range(4):
        row.add_packet(0)
    row.pass_time(r.randrange(20))
    row.add('disturb', IGNORE_STOPS, 1)
    for _ in range(3):
        slot = r.choice(list(row.buffers))
        row.add('buffer_stop', slot)
        if r.random() < 0.5:
            row.add('buffer_play', slot, LOOPING)
        row.add('pass_time', r.choice((0, 4000000, 6000000)))       # less than half a second, or more
        row.add('work')
    row.add('stream_flush', 0)
    row.add('disturb', IGNORE_STOPS, 0)
    row.pass_time(10)
    row.end()
    return finish(o, row, 'forced ends', turn)


@cases(16, not_with_64_bits='the objects are larger, so the memory is used up at another time')
def no_memory(o, r, turn):
    """The memory is used up while buffers and streams are made, and then a movie wants a buffer, too."""
    row = Row(r)
    row.begin()
    row.add('disturb', USE_UP_MEMORY, turn % 5)
    for _ in range(24):
        r.choice((row.create_buffer_only, row.create_buffer_only, row.create_stream))()
    row.add('caps')
    row.add('disturb', USE_UP_MEMORY, 0)
    for _ in range(6):
        row.create_buffer_only()
    row.movie_open(False)
    row.add('disturb', USE_UP_MEMORY, NONE)
    row.pass_time(5)
    row.end()
    return finish(o, row, 'no memory', turn)


@cases(4)
def no_memory_for_the_device(o, r, turn):
    """A buffer or a stream should make the device by itself, but there is no memory at all. When there is some again, it does."""
    row = Row(r)
    row.console()
    row.add('disturb', USE_UP_MEMORY, 0)
    (row.create_buffer_only if turn % 2 else row.create_stream)()
    row.add('disturb', USE_UP_MEMORY, NONE)
    row.create_buffer()
    row.add('buffer_play', 0 if turn % 2 == 0 else 1, 0)
    row.pass_time(20)
    return finish(o, row, 'no memory for the device', turn)


@cases(8)
def output_in_two_steps(o, r, turn):
    """What the library never asks for: the interrupt of the output only counts the blocks that were played, and a deferred procedure goes on to the next ones. Now
    and then the output begins in the middle of a block."""
    row = Row(r)
    row.begin()
    row.create_buffer()
    row.add('buffer_play', 0, LOOPING)
    row.add('disturb', DEFER_OUTPUT, 0)
    for _ in range(12):
        row.pass_time(r.choice((1, 20, 200)))
        if r.random() < 0.3:
            row.add('disturb', BEGIN_OUTPUT, r.randrange(1000))
        row.add('work')
    row.end()
    return finish(o, row, 'output in two steps', turn)


@cases(16)
def told_at_places(o, r, turn):
    """The library sets events when a buffer passes some places, and when it stops. No function of this program asks for that, so the test writes the places into the
    settings of the buffer."""
    row = Row(r)
    row.begin()
    row.create_buffer(flags=0)
    row.add('disturb', WATCH_BUFFER, ONLY_STOP * (turn % 4 == 3))
    row.add('buffer_play', 0, r.choice((0, LOOPING)))
    for _ in range(25):
        kind = r.random()
        if kind < 0.6:
            row.pass_time(r.choice((1, 20, 200)))
        elif kind < 0.7:
            row.add('buffer_set_position', 0, r.randrange(row.buffers[0]['size']))
        elif kind < 0.8:
            row.add(r.choice(('buffer_stop', 'buffer_get_position')), 0)
        elif kind < 0.9:
            row.add('buffer_play', 0, r.choice((0, LOOPING, FROM_START)))
        else:
            row.add('work')
    row.end()
    return finish(o, row, 'told at places', turn)


@cases(12)
def late_ends(o, r, turn):
    """The chip keeps a stream after the release of its envelope, so the next part that was played reports the end of the release."""
    row = Row(r)
    row.begin()
    row.create_stream(flags=r.choice((0, TAKES_LATE, PACKET_PER_PART)))
    row.add('stream_envelope', 0, 1, 2, 0, 0, 0, 0, r.randrange(1, 9), 255, 0, 0)          # an s_envelope, whose release takes a tenth of a second at most
    row.most_samples = 3000
    for _ in range(12):
        row.add_packet(0)
    row.pass_time(3)
    row.add('disturb', IGNORE_STOPS, 1)
    row.add('stream_flush_at', 0, 0, 0, FLUSH_AFTER_RELEASE)
    for _ in range(12):
        row.pass_time(r.randrange(40, 200))
        row.add('stream_status', 0)
        row.add('work')
    row.add('disturb', IGNORE_STOPS, 0)
    row.add_packet(0)
    row.add('stream_status', 0)
    row.pass_time(10)
    row.end()
    return finish(o, row, 'late ends', turn)


@cases(2)
def too_many_pages(o, r, turn):
    """Sounds of more bytes than the chip can see at once: the second does not play until the first has gone."""
    row, large = Row(r), 5 << 20                  # the chip sees 8 MB
    row.console()
    row.add('create_device')
    for slot in range(2):
        row.add('create_buffer', slot, TAKES_LATE * turn, 0, PCM, 1, 22050, 2, 16, 0, PCM, NONE, 0)
        row.add('buffer_data', slot, NONE, 0, large)
        row.add('buffer_play', slot, 0)
        row.add('buffer_status', slot)
        row.add('caps')
    row.pass_time(3)
    row.add('buffer_release', 0)
    row.add('work')
    row.add('buffer_play', 1, 0)
    row.pass_time(3)
    row.add('buffer_status', 1)
    row.add('buffer_release', 1)
    row.add('release_device', 1)
    return finish(o, row, 'too many pages', turn)


@cases(24)
def device(o, r, turn):
    """Making and giving back the device with all settings of the speakers; a codec that does not answer; a console that shuts down."""
    row = Row(r)
    row.console((STEREO, MONO, SURROUND, ENCODED, ENCODED | MONO, ENCODED | SURROUND)[turn % 6], (1, 3, 6, 0)[turn // 6 % 4], codec_is_dead=turn == 23)
    row.add('create_device')
    if turn < 23:
        row.add('speakers')
        row.pass_time(200)
        for _ in range(6):
            row.add('mixbin_headroom', r.randrange(32), r.randrange(10))
        row.create_buffer(flags=IN_SPACE)
        row.create_buffer(flags=0)
        for slot in (0, 1):
            row.add('buffer_play', slot, LOOPING)
        row.pass_time(10)
        row.add('caps')
        if turn % 4 == 3:
            row.create_stream()
            row.add('shut_down')
            for _ in range(60):                       # each of them fails, or does nothing
                r.choice((row.buffer_call, row.buffer_call, row.stream_call, row.stream_call, row.listener_call, row.effect_call))()
            for call in 'start_group', 'speakers':
                row.add(call)
            row.add('stream_output', 0, 1)
            row.create_buffer_only()
            row.add('caps')
            row.add('work')
        row.end()
    return finish(o, row, 'speakers', turn)


@cases(48)
def buffers(o, r, turn):
    """Sounds that lie in the memory whole, without a place in space."""
    row = Row(r)
    row.begin()
    for _ in range(r.randint(1, 4)):
        row.create_buffer()
    for _ in range(r.randint(20, 60)):
        kind = r.random()
        if kind < 0.72:
            row.buffer_call()
        elif kind < 0.9:
            row.pass_time()
        elif kind < 0.95:
            row.add('work')
        elif kind < 0.97:
            row.create_buffer()
        else:
            row.set_data(r.choice(list(row.buffers)))
    row.end()
    return finish(o, row, 'buffers', turn)


@cases(48)
def space(o, r, turn):
    """Sounds in space and the listener."""
    row = Row(r)
    row.begin()
    for _ in range(r.randint(1, 4)):
        row.create_buffer(flags=IN_SPACE | r.choice((0, 0, MUTE_FAR, TAKES_LATE)))
    for slot in row.buffers:
        row.add('buffer_play', slot, LOOPING)
    for _ in range(r.randint(25, 70)):
        kind = r.random()
        if kind < 0.6:
            row.buffer_call()
        elif kind < 0.9:
            row.listener_call()
        else:
            row.pass_time()
    row.end()
    return finish(o, row, 'in space', turn)


@cases(60)
def streams(o, r, turn):
    """Sounds that come in packets."""
    row = Row(r)
    row.begin()
    if turn % 3 == 0:
        row.create_buffer(flags=r.choice((MIXES, PLAYS_RETURN)))
    if turn % 6 == 5:                             # packets that fill a part of the stream, which has room for 16 pieces of 16 KB at most
        row.most_samples = 400000
    for _ in range(r.randint(1, 3)):
        row.create_stream()
    for _ in range(r.randint(25, 80)):
        kind = r.random()
        if kind < 0.7:
            row.stream_call()
        elif kind < 0.92:
            row.pass_time()
        else:
            row.add('work')
    row.end()
    return finish(o, row, 'streams', turn)


@cases(40)
def streams_in_space(o, r, turn):
    """Sounds that come in packets and play into a buffer in space, as a game plays most of its sounds. The buffer has the place, the walls and a filter, and
    each stream its own volume, pitch and envelope. Several can play into one buffer, and when a sound has ended its stream is given to another buffer."""
    row = Row(r)
    row.begin()
    row.most_samples = 12000                      # so that some sounds end by themselves
    for _ in range(r.randint(1, 3)):
        row.create_buffer(flags=IN_SPACE | MIXES)
    for _ in range(r.randint(1, 4)):
        row.create_stream(flags=PACKET_PER_PART)
    for slot in row.streams:
        row.start_sound(slot)
    for _ in range(r.randint(10, 25)):
        row.picture()
        slot = r.choice(list(row.streams))
        kind = r.random()
        if kind < 0.25:
            row.end_sound(slot)
        elif kind < 0.5:                          # another sound in place of the old one
            row.add('stream_flush', slot)
            row.start_sound(slot)
        elif kind < 0.6:
            row.add_packet(slot)
        for slot in row.streams:
            row.add('stream_status', slot)
        for slot in row.buffers:
            row.add('buffer_status', slot)
    row.end()
    return finish(o, row, 'streams in space', turn)


@cases(4)
def movie_without_sound(o, r, turn):
    """There is no memory for the device of a movie, which then plays without sound; or just enough for a movie. The next one has as much as it wants."""
    row, own_device = Row(r), turn % 2 == 0
    row.console()
    if not own_device:
        row.add('create_device')
    row.add('disturb', USE_UP_MEMORY, 0 if own_device else 1)          # 1: for the ring
    row.movie_open(own_device)
    row.add('disturb', USE_UP_MEMORY, NONE)
    row.movie_open(own_device)
    for _ in range(12):
        row.movie_call()
        row.pass_time(20)
    row.add('movie_close')
    return finish(o, row, 'its own device' if own_device else 'the device of the game', turn)


@cases(30)
def effects(o, r, turn):
    """Loading effects and changing them, one of them as the listener's reverb, which hears sounds in space."""
    row = Row(r)
    row.begin()
    row.create_buffer(flags=IN_SPACE)
    row.add('buffer_play', 0, LOOPING)
    for _ in range(r.randint(12, 36)):
        kind = r.random()
        if kind < 0.6:
            row.effect_call()
        elif kind < 0.7:
            row.buffer_call()
        elif kind < 0.8:
            row.listener_call()
        else:
            row.pass_time()
    row.add('commit')
    row.end()
    return finish(o, row, 'effects', turn)


@cases(6)
def images(o, r, turn):
    """The file with the effects, or the section of the program, is missing, empty or cannot be read, or there is no memory for it, or no device yet. After each
    trouble an image without trouble is loaded. Then an effect gets values of a kind that does not exist."""
    row = Row(r)
    row.console()
    row.load_effects(turn % 2)
    row.add('set_effect_units', 0, 1, block(struct.pack('<I', 10) + row.units(10)))
    row.add('create_device')
    for trouble in r.sample((FILE_IS_MISSING, FILE_IS_EMPTY, FILE_CANNOT_BE_READ), 3):
        row.add('disturb', FILE, trouble)
        row.load_effects(turn % 2)
        row.add('disturb', FILE, FILE_IS_WELL)
        row.load_effects(turn % 2)
    row.add('disturb', USE_UP_MEMORY, 1)              # one block is left, which the program takes for the file: the library gets none
    row.load_effects(turn % 2)
    row.add('disturb', USE_UP_MEMORY, NONE)
    row.load_effects(turn % 2)
    row.add('set_effect_units', 0, 1, block(struct.pack('<I', 7) + row.units(10)))
    row.end()
    return finish(o, row, 'from a section' if turn % 2 else 'from a file', turn)


@cases(30)
def movie_sound(o, r, turn):
    """The sound of a movie, which src/bink hands to a buffer in pieces, sometimes too late."""
    row = Row(r)
    own_device = turn % 3 == 0
    if own_device:
        row.console()
    else:
        row.begin()
    row.movie_open(own_device)
    for _ in range(r.randint(20, 60)):
        kind = r.random()
        if kind < 0.6:
            row.movie_call()
        elif kind < 0.95:
            row.add('pass_time', r.randrange(FRAME * r.choice((100, 300, 1000))))
        else:
            row.add('work')
    row.add('movie_close')
    if not own_device:
        row.end()
    return finish(o, row, 'the sound of a movie', turn)


@cases(40)
def everything(o, r, turn):
    """All of it in one row, with groups that start together, voices that do not stop, and errors of the signal processors."""
    row = Row(r)
    row.has_errors = turn % 2 == 1
    row.begin()
    for _ in range(r.randint(1, 3)):
        row.create_buffer(flags=r.choice((None, IN_SPACE)))
    row.create_stream()
    for _ in range(r.randint(30, 90)):
        kind = r.random()
        if kind < 0.35:
            row.buffer_call()
        elif kind < 0.65:
            row.stream_call()
        elif kind < 0.72:
            row.listener_call()
        elif kind < 0.78:
            row.effect_call()
        elif kind < 0.9:
            row.pass_time()
        elif kind < 0.94:
            row.add('work')
        elif kind < 0.96:                         # they start together
            for slot in row.buffers:
                if not row.buffers[slot]['reads']:
                    row.add('buffer_play', slot, WITH_GROUP)
            for slot in row.streams:
                row.add('stream_pause', slot, 2)
            row.pass_time(3)
            row.add('start_group')
        elif not row.has_errors:
            row.listener_call()
        elif kind < 0.98:
            row.add('disturb', OVERWRITE_ENCODER, 0)
            row.add('work')
        else:
            row.add('disturb', FAIL_ENCODER, 0)
    row.end()
    return finish(o, row, 'everything', turn)


@cases(1, program='tune')
def tune(o, r, turn):
    """The tune of native/dsound/tune.cpp, played by both and mixed by the same mixer: a WAV file."""
    return 'the tune', b'', [('sound', o.answer(b'', 'tune'))]


from sound_output import in_a_program


# ---- comparing

def registers():
    """The names of the registers by their addresses, from include/dsound_registers.h: those of the chip, of the codec, and of its two outputs."""
    text = open(os.path.join(ROOT, 'include', 'dsound_registers.h'), encoding='utf-8').read()

    def numbers(start, end=''):
        return [(name, int(value, 16)) for name, value in re.findall(rf'#define {start}(\w+)\s+(0x[0-9a-f]+)', text.split(end)[0] if end else text)]
    names = {WINDOW + value: name for name, value in numbers('APU_') if name != 'BASE'}
    # below 0x100 lie the registers of the codec itself, whose numbers are their places divided by two
    names.update({CODEC + value * (1 if value > 0x100 else 2): f'codec: {name}' for name, value in numbers('k_codec_')
                  if name in ('global_control', 'global_status', 'digital_format', 'master_volume', 'samples_volume', 'power')})
    for output, first in (('analog', 0x110), ('digital', 0x170)):
        names.update({CODEC + first + value: f'{output} output: {name}' for name, value in numbers('k_channel_', '#define k_channel_status_')})
    return names


NAMES = registers()


def words(data):
    return struct.unpack(f'<{len(data) // 4}I', data)


def different(pairs):
    """The pairs of blocks that differ, with the number of the call in its row: a case has such a block for each call."""
    calls = {}
    for case, a, b in pairs:
        calls[case] = calls.get(case, -1) + 1
        if a != b:
            yield f'{case}, call {calls[case]} ({CALLS[words(a)[0]]})', words(a)[1:], words(b)[1:]


def spelled(writes, i):
    """The write that begins at place `i` of a block, with address, size and value: the register by its name, and what went into it."""
    return f'{NAMES.get(writes[i], hex(writes[i]))} = {writes[i + 2]:#x}' if i < len(writes) else 'nothing'


ADDRESSES = {address for address, name in NAMES.items() if name.endswith('_ADDRESS') or name in ('PAGE', 'VOICE_SAMPLES')}


def without_addresses(block):
    """The writes without those of addresses."""
    writes = [struct.unpack_from('<3I', block, i) for i in range(4, len(block), 12)]
    return block[:4] + b''.join(struct.pack('<3I', *write) for write in writes if write[0] not in ADDRESSES)


def writes_equal(pairs):
    """All writes have to be the same, in the same order."""
    other = list(different(pairs))
    if not other:
        return True, ''
    call, a, b = other[0]
    at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b))) // 3 * 3
    return False, (f'{len(other)} of {len(pairs)} calls differ; {call}, write {at // 3} of {len(a) // 3}: the original writes {spelled(a, at)}, '
                   f'the native library {spelled(b, at)}')


def effects_near(calls):
    """The filters of the effects are fractions of 24 bits and may be off by one in the last place. A delay of the reverb is a number of samples with its
    fraction cut off, and then a multiple of 4 samples, 16 bytes: if it lies just below a whole sample it may be the next such multiple. `calls`: the
    calls that give such numbers, as a pattern. With all others everything has to be equal."""
    def judge(pairs):
        count, near, steps = sum(len(a) // 4 for _, a, _ in pairs), 0, 0
        for call, a, b in different(pairs):
            if len(a) != len(b) or not re.search(calls, call):
                return False, f'{call}: {[hex(x) for x in a[:8]]} in the original, {[hex(x) for x in b[:8]]} in the native library'
            for i, (x, y) in enumerate(zip(a, b)):
                if abs(x - y) == 1:
                    near += 1
                elif abs(x - y) == 16 and x % 16 == 0 and x < 1 << 20:
                    steps += 1
                elif x != y:
                    return False, f'{call}, number {i} of {len(a)}: {x:#x} in the original, {y:#x} in the native library'
        return near + steps < count / 100, f'of {count} numbers {near} off by one in the last of 24 bits, {steps} delays of the reverb by 16 bytes'
    return judge


def with_64_bits(judge, keep):
    """Apply the same filter to both answers before comparing them. Larger objects change addresses and memory use."""
    def judge_rest(pairs):
        pairs = [(case, keep(a), keep(b)) for case, a, b in pairs]
        good, said = judge(pairs)
        return good, said or 'equal after the 64-bit exclusions'
    return judge_rest


def all_equal(pairs):
    other = list(different(pairs))
    return not other, f'{len(other)} of {len(pairs)} calls differ, the first is {other[0][0]}' if other else ''


def without_memory(block):
    """Keep only the call number for `caps`. Keep all results for other calls."""
    return block[:4] if CALLS[words(block)[0]] == 'caps' else block


RESULTS_NEAR = effects_near(r'\(get_effect|\(set_effect_units')
JUDGES = {'writes': writes_equal, 'effects': effects_near(''), 'results': RESULTS_NEAR,
          'sound': samples_near(1, 0), 'levels': chip_rules.NEAR, 'rough levels': chip_rules.ROUGHLY}
for name in ('x86-64-clang', 'x86-64-gcc', 'arm64-clang', 'x86-64-windows', 'x86-64-windows-gcc'):
    JUDGES['writes', name] = with_64_bits(writes_equal, without_addresses)
    # Keep the call number and time. Drop shared memory checksums, bytes in use, page counts and event counts.
    JUDGES['memory', name] = with_64_bits(all_equal, lambda block: block[:4] + block[-4:])
    JUDGES['results', name] = with_64_bits(RESULTS_NEAR, without_memory)


class Sounds(Calculations):
    """The tests of the sound library, which can also show a row."""

    def show(self, group, program):
        """Runs the first row of a group and prints each call, and what it has written into registers. Returns whether the program came to its end."""
        _, message, _ = self.groups[group](None, random.Random(f'native {group} 0'), 0)
        done = subprocess.run([program], input=message, capture_output=True)
        for name, data in blocks(done.stdout):
            if name == 'writes':
                call, *writes = words(data)
                written = [('register', writes[i], writes[i + 2], writes[i + 1]) for i in range(0, len(writes), 3)]
                if len(written) >= 100:
                    written = [('note', f'{len(written)} writes, which make the chip ready')]
                for entry in (('call', CALLS[call], ()), *written):
                    print(entries.words_of(entry, NAMES))
        return done.returncode == 0


TESTS = Sounds('dsound', [short_sound, device, without_device, forced_ends, late_ends, no_memory, no_memory_for_the_device, output_in_two_steps, told_at_places, too_many_pages, buffers, space, streams, streams_in_space,
                          movie_sound, movie_without_sound, effects, images, everything, tune, in_a_program, *chip_rules.RULES, values_of('dsound')],
                         JUDGES, alone=True,
                         emulator=OriginalSound)
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('hardware_voice_sound.cpp', '(values[7] >> 4 * n & 0xf) << 16', '(values[6] >> 4 * n & 0xf) << 16',
     'the eighth mix bin of a voice is as loud as the seventh'),
    ('flat_3d.cpp', 'angle * RECIPROCAL(90.0f)', 'angle * RECIPROCAL(90.1f)',
     'a sound that turns behind the listener comes to the rear speakers a little later'),
    ('hardware_stream.cpp', 'written < size && to->count < k_pieces_per_part', 'written < size && to->count < k_pieces_per_part - 1',
     'a part of a stream takes one piece less than it has room for'),
    ('effects.cpp', 'dword first = changed < start ? changed : start;', 'dword first = start;',
     'a second change of the effects forgets where the first one began'),
    ('page_pool.cpp', 'else if (range->count < found->count)', 'else if (range->count > found->count)',
     'samples get the largest free range of the page table, not the smallest that is large enough'),
    ('hardware_buffer.cpp', 'to >= settings->loop_start + settings->loop_length)', 'to > settings->loop_start + settings->loop_length)',
     'a buffer that is set to the very end of its loop goes on with the loop'),
    ('hardware_stream.cpp', 'if (flush_flags & (k_flush_by_release | k_flush_after_release))',
     'if (flush_flags & k_flush_after_release || flush_flags == k_flush_by_release)',
     'a stream that shall give its packets back later stops at once, without the release of its envelope'),
    ('device.cpp', 'result = HRESULT_FROM_POINTER(device);', 'result = 0;', 'without memory for the device the library goes on as if there were one'),
    ('public_entries.cpp', 'if (!ReadFile(handle, image, size, &size, 0))', 'if (!ReadFile(handle, image, size, &size, 0) && 0)',
     'effects that could not be read from their file are loaded all the same'),
    ('effect_parameters.cpp', '\t\tdefault:\n\t\t\tresult = k_dserr_invalidcall;\n', '\t\tdefault:\n', 'nobody hears that a kind of effect does not exist'),
    ('stream.cpp', 'HRESULT __stdcall c_stream::pause(dword mode)\n{\n\tc_library_lock lock;\n\tif (g_sound_shut_down)\n\t\treturn E_FAIL;',
     'HRESULT __stdcall c_stream::pause(dword mode)\n{\n\tc_library_lock lock;', 'a stream can still be stopped after the console was shut down'),
    ('hardware_stream.cpp', 'if ((flags & k_state_ends_after_release) && !notifier.entries[number].envelope_runs)', 'if (0)',
     'a stream plays on although a part of it says that the release has ended'),
    ('hardware_buffer.cpp', '\t\tif (!pages)', '\t\tif (0)', 'nobody hears that a sound has more bytes than the chip can see'),
    # where addresses have 64 bits, and built for that
    ('effects.cpp', 'dword start = SHORT_ADDRESS(entry->state)', 'dword start = (dword)(size_t)(dword *)entry->state',
     'the place of an effect in the memory of its processor is the lower half of its address', 'x86-64'),
    ('effects.cpp', '.scratch += SHORT_ADDRESS(processor->scratch.address)', '.scratch += (dword)(size_t)processor->scratch.address',
     'the same with the memory that an effect has besides', 'x86-64'),
    ('page_pool.cpp', 'data = (void *)((size_t)data & ~k_page_mask);', 'data = (void *)(size_t)((dword)(size_t)data & ~k_page_mask);',
     'of the first page of a sound only the lower half of the address is kept', 'x86-64'),
    ('dsound/console/chip.c', '!(format & k_format_mixes)', '(format & 0xe000)', 'a buffer that plays what the effects return is silent'),
    ('dsound/console/mixer.c', '(bin - k_mixbin_returns) * k_chip_frame', '(bin - k_mixbin_returns + 1) * k_chip_frame',
     'each buffer that plays what the effects return hears the next mix bin'),
    ('dsound/console/mixer.c', 'uint32_t place = start + source->channels * 4 + i / 8', 'uint32_t place = start + source->channels * 4 + (i + 1) % 64 / 8',
     'one in eight steps of a compressed block is taken from the next eight'),
    ('dsound/console/mixer.c', '!in_space && !stereo)', '!in_space)', 'filter mode 3 is a low-pass filter for sounds of two channels as well'),
    # the rules of the chip, each as it was guessed before somebody measured it, or nearly so
    ('dsound/console/mixer.c', 'return tap & 0x80 ? -size : size;', 'return (tap & 0x80 ? -1.0f : 1.0f) * (tap & 0x7f) / 256.0f;',
     'a tap of a filter for an ear counts as a whole number'),
    ('dsound/console/mixer.c', '? ears[i / k_routes_to_an_ear]', '? ears[i % 2]', 'the second route of a sound in space leads to the right ear'),
    ('dsound/console/mixer.c', '1.0f / (1 << headroom)', '1.0f', 'the headroom of a mix bin has no effect'),
    ('dsound/console/mixer.c', '\tif (fraction)\n\t\tweigh(fraction, weights);',
     '\tmemset(weights, 0, sizeof(weights));\n\tweights[3] = 1.0f - fraction / 65536.0f;\n\tweights[4] = fraction / 65536.0f;',
     'between two samples lies a straight line'),
    ('dsound/console/mixer.c', 'decibels >= k_softest)', 'decibels >= k_nothing)',
     'the softest volumes sink on, and do not come to silence on a straight line'),
    ('dsound/console/mixer.c', 'return from == to ? to :', 'return 1 ? to :', 'what changes while a sound plays jumps'),
    ('dsound/console/chip.c', '(from + ((int64_t)step - from) * (t + 1) / k_chip_frame)', '(step + 0 * from)', 'a new pitch counts at once'),
    ('dsound/console/chip.c', 'return t < line ? level : level * (end - t) / (end - line);', 'return level;', 'the release of an envelope ends with a jump'),
    ('dsound/console/mixer.c', '? frequency + higher : frequency > 0', '? frequency : frequency > 0', 'an oscillator does not move the frequency of a filter'),
    ('dsound/console/chip.c', '#define k_oscillator_pitch 32 ', '#define k_oscillator_pitch 16 ', 'an oscillator moves the pitch half as far'),
    ('dsound/console/mixer.c', '(1 << k_filter_quality(registers[k_voice_modes]))', '1', 'the equalizer is always as wide as it can be'),
    ('dsound/console/mixer.c', 'in_24_bits(g_bins[k_mixbins - 1][t])', 'g_bins[k_mixbins - 1][t]',
     'sounds that are too loud together at one place are not cut off there'),
    ('dsound/console/mixer.c', '\tif (t == 0)\n', '\tif (0)\n', 'a voice that gets another position still plays the samples that it has read'),
    ('dsound/console/mixer.c', 'memset(&voice->row[channel][k_points_before], 0,', 'if (0) memset(&voice->row[channel][k_points_before], 0,',
     'behind the last sample of a voice come some that it has played before'),
    ('dsound/from_executable.c', 'g_head_filters, 3904, 0x385a58', 'g_head_filters, 3904, 0x385a78', 'each ear hears what the other one should'),
    ('dsound/from_executable.c', 'g_echo_times, 8,', 'g_echo_times, 6,', 'the last two echoes come at once'),
    ('dsound/from_executable.c', 'NUMBERS(uint32_t, g_default_reverb,', 'NUMBERS(uint16_t, g_default_reverb,', 'half of the values of a room is read'),
]
