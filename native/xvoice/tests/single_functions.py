"""Single functions of the two voice codecs, called with made-up numbers: see native/tests/single_calls.py. An encoder looks for the best of many ways to pack a
sound, and what one function has counted a little wrong mostly leads to the same way; here it shows. Each row has the name of a function, what it returns, and
what makes its arguments."""
import math
import struct

from beside import addresses, cases
from single_calls import NUMBER, POINTER, ROUNDED, SHORT, WORD, Address, Double, Floats, Hidden, Qword, Record, Within, one_is_missing, single_case

CALL = 5                                               # the number of these cases in native/xvoice/program.c
ORDER, LEVELS, SPECTRUM = 12, 64, 256                  # k_chat_codec_order, k_envelope_size and k_spectrum_size of include/chat_codec.h
NO_PEAK = 0x7fff
WHERE = addresses(only='xvoice')                       # other libraries have functions with some of these names, too
RATES, BYTE_RATES = (8000, 11025, 16000, 22050, 44100), (500, 625, 1000, 1250, 1500, 2000, 2500, 4000)


def noise(r, count, size=1.0):
    return Floats([r.uniform(-size, size) for _ in range(count)])


def positive(r, count, low=0.01, high=100.0):
    """Numbers that are spread evenly by their logarithm."""
    return Floats([math.exp(r.uniform(math.log(low), math.log(high))) for _ in range(count)])


def rising(r, count, step):
    """Numbers in their order, about `step` apart."""
    found, value = [], 0.0
    for _ in range(count):
        value += r.uniform(0.2, 1.8) * step
        found.append(value)
    return Floats(found)


def tone(r, count, period, loudness=1000.0):
    """A sound that comes back after `period` samples, with some noise."""
    phases = [r.uniform(0, 6) for _ in range(5)]
    return Floats([loudness * (sum(math.sin(2 * math.pi * (k + 1) * i / period + p) / (k + 1) for k, p in enumerate(phases)) + r.uniform(-0.1, 0.1))
                   for i in range(count)])


def whole(values):
    return struct.pack(f'<{len(values)}i', *values)


def shorts(values):
    return struct.pack(f'<{len(values)}h', *values)


def some_samples(r, count):
    return shorts([r.randrange(-32768, 32768) for _ in range(count)])


def falling(r, count):
    """What a filter answers to one pulse."""
    return Floats([r.uniform(-1, 1) * 0.9 ** i for i in range(count)])


def some_lsf(r):
    """Line spectral frequencies: they rise from 0 to half of the sample rate, which is 1 here."""
    return Floats([(i + r.uniform(0.2, 0.8)) / 34 for i in range(16)])


def spectrum(r, count, loudness=1.0):
    """Pairs of a real and an imaginary part, whose first and last imaginary part is 0, as in that of real numbers."""
    values = [r.uniform(-loudness, loudness) for _ in range(count)]
    for i in (64, 128, 256, 512):
        values[i + 1] = 0.0
    return Floats([values[0], 0.0, *values[2:]])


def some_spectrum(r):
    """The real parts of a spectrum: with many peaks, or with a one-in-three chance of adding zero to four peaks to a descending line, where the
    search for them takes other ways."""
    if r.randrange(3):
        return noise(r, SPECTRUM + 1, 99)
    peaks = r.sample(range(3, SPECTRUM - 2), r.randrange(5))
    return Floats([1000.0 - i + 9999.0 * (i in peaks) for i in range(SPECTRUM + 1)])


def whole_turns(r, count):
    return Floats([r.uniform(0, 6.28) for _ in range(count)])


def correlation(r, count):
    """The products of a sound with itself, moved by 0, 1, .. samples."""
    sound = struct.unpack('<200f', tone(r, 200, r.uniform(20, 90), 1.0))
    return Floats([sum(a * b for a, b in zip(sound, sound[i:])) * 0.99 ** i for i in range(count)])


def peak_places(r, count, below):
    return sorted(r.sample(range(1, below), count))


def mask(r):
    return Floats([r.choice((-1.0, 0.0, 1.0, 3.0, r.random())) for _ in range(4)])


def overlapped(r):
    """Two blocks to be faded, the samples in the middle and all."""
    size = r.randrange(10, 81)
    return [noise(r, size), noise(r, size), r.choice((size, size - size % 2, max(2, size - 6))), size, noise(r, size)]


def split_harmonics(r):
    count, parts = r.randrange(2, 20), r.randrange(1, 5)
    return [noise(r, count * parts), noise(r, count * parts), count, count * parts, parts, r.randrange(count + 1)]


def harmonic_levels(r):
    count = r.randrange(3, 60)
    spacing = 250.0 / count
    return [r.uniform(-2, 2), spacing, Floats([0] * count), Floats([0] * count), count, r.randrange(count + 1), noise(r, LEVELS + 1, 9), noise(r, LEVELS + 1, 9),
            noise(r, LEVELS + 1, 3), noise(r, LEVELS + 1, 3), r.random()]


def pitches_to_rate(r):
    """Levels of a spectrum, the places of its peaks and those behind them, and a factor."""
    levels, count = positive(r, 100, 0.05, 1.0), r.randrange(3, 30)
    return [whole(peak_places(r, count, 96) + [NO_PEAK] * 4), count, levels, 96, r.uniform(0.1, 3)]


def frames_in_a_ring(r):
    """Four frames of 8 bytes; each has a one-in-ten chance of a continuation bit in its last byte."""
    return b''.join(r.randbytes(7) + bytes([r.randrange(128) | 128 * (r.random() < 0.1)]) for _ in range(4))


def pair_tables(r):
    """What pair_quantize and pair_dequantize take from a code book: 32 pairs and as many rotations, 16 pairs of a second table and of one for special codes, and
    these codes."""
    special = sorted(r.sample(range(32), 5))
    return [32, noise(r, 64), noise(r, 64), 16, noise(r, 32, 0.3), noise(r, 32, 0.3), len(special), whole(special)]


def refused_filter(r):
    """A block for the post filter without the transforms that it needs: either it is only copied, or an address is missing, or one of the numbers is wrong."""
    blocks, why = [noise(r, 160), noise(r, 160), noise(r, 16), noise(r, 1000)], r.randrange(4)
    if why == 0:
        blocks[r.randrange(4)] = 0
    count, mode, order = (80, 1, 10) if why < 2 else r.choice(((15, 1, 10), (161, 0, 10), (81, 1, 10), (80, -1, 10), (80, 9, 10), (80, 1, 1), (80, 1, 0),
                                                              (80, 1, 17)))
    return [*blocks, 40, count, mode, order, 160, 20, 147, 0, 0, 0, 0, 0, shorts([0]), int(why != 1)]


def sorted_part(r):
    """What part_classify knows of the sound so far, and the part that it sorts, as records with addresses that it does not look at. One time in
    three on average, choose a classification threshold to calculate the energy of the part."""
    noise_level, range_ = r.choice((0.0, 0.0, 16.0)), r.choice((32.0, 64.0, 5.0))
    limit, = struct.unpack('<f', struct.pack('<f', r.choice((0.2, 0.3, 0.4, 0.5, 0.6, 0.7))))
    energy = noise_level + range_ * (limit if r.randrange(3) == 0 else r.uniform(-0.1, 1.2))
    crossings = r.choice((0.1, 0.35, 0.45, 0.6, 0.8, r.random()))
    known = struct.pack('<IHHi', r.choice(RATES), 2, 160, 0) + bytes(24) + whole([r.randrange(6), r.randrange(6), r.choice((0, 0, 5))]) + Floats(
        [energy + r.choice((0, 5, 30)), crossings * r.choice((0.25, 0.75))]) + bytes(12) + Floats([noise_level + range_, noise_level]) + bytes(12)
    part = bytes(12) + Floats([r.choice((0.35, 0.65, 0.8, r.random()))]) + bytes(60) + Floats([energy, 0, crossings, r.choice((1.2, 1.55, r.uniform(1, 2.6)))])
    return [Record(known), Record(part + bytes(0x138 - len(part)))]


def ring(r, size, samples):
    """An s_sample_ring with its samples: a record, the hidden samples, and the address of these in it."""
    return [struct.pack('<iiI', size, r.randrange(size), 0), Hidden((samples,)), Address((0, 8, 1))]


# ---- the searches of the speech codec for the pulses of a frame, and for the places where a pitch period begins

HALF, WIDE, NARROW, NO_EPOCH = 80, 24, 16, -255        # k_half_frame, k_wide_window, k_narrow_window and k_no_epoch of include/wmav_lib.h


def pulses_in_a_window(r, window, pulses):
    """A code of window_search, and what makes the pulses of it."""
    places = [r.choice((-1, r.randrange(HALF))) for _ in range(window)]
    return [Floats([0] * HALF), shorts([0]), shorts([r.choice((-1, 1)) for _ in range(window)]), r.randrange(512 if pulses == 3 else 256), HALF, shorts(places),
            r.randrange(20, 148)]


def window_to_search(r):
    """All places of the window are in the half frame, those in front of it a pitch later: a pulse that is left out makes several codes equally good."""
    window = r.choice((WIDE, NARROW))
    start = r.randrange(-window + 1, HALF - window + 1)
    return [noise(r, HALF, 9), noise(r, HALF, 9), noise(r, HALF, 9), falling(r, HALF), HALF, Floats([0] * 4 * HALF), shorts([0] * 16), Floats([0] * 4),
            start, window, noise(r, HALF), r.uniform(1, 99), r.uniform(-9, 9), r.randrange(WIDE, 148 if start >= 0 else HALF - window), 0, r.randrange(2)]


def extra_pulse(r):
    """Four code vectors with three pulses each, and a window in this half of the frame or none."""
    vectors, window = [0.0] * 4 * HALF, r.choice((WIDE, NARROW))
    for vector in range(4):
        for place in r.sample(range(HALF), 3):
            vectors[vector * HALF + place] = r.choice((-1.0, 1.0))
    start = r.choice((NO_EPOCH, r.randrange(-window + 1, HALF)))
    return [noise(r, HALF, 9), falling(r, HALF), HALF, Floats(vectors), shorts([r.randrange(512) for _ in range(16)]), Floats([0]), r.randrange(20, 148), noise(r, HALF),
            r.uniform(1, 99), r.randrange(2), shorts([r.randrange(2), r.randrange(3)]), start, window, noise(r, HALF, 9), noise(r, HALF, 9), r.uniform(-9, 9),
            r.randrange(2), shorts([r.randrange(HALF)]), shorts([0])]


def energies_of_pulses(r, first, count, period):
    """Energies with a pulse in each period, as an array that is not an argument and the address of sample 0 in it. The first samples lie before the frame."""
    values = [r.uniform(0, 9) + (i % period < 3) * r.uniform(50, 999) for i in range(count + 400)]
    return [Hidden((Floats(values),)), Within((0, 4 * 100)), first]


def first_epochs(r, with_window):
    """The arguments of epoch_follow, and with a window those of epoch_restart."""
    period, count = r.randrange(20, 80), 160
    energies = energies_of_pulses(r, 0, count, period)[:2] if with_window else []
    return [*energies, *[r.randrange(5, 30)] * with_window, r.randrange(count), struct.pack('<2H', period, period + r.randrange(-3, 4)), shorts([0]), r.randrange(2),
            r.randrange(-60, 10), count]


def epochs_to_find(r):
    period, count, first = r.randrange(20, 80), 160, r.choice((0, -r.randrange(1, 60)))
    return [*energies_of_pulses(r, first, count, period), struct.pack('<2H', period, period + r.randrange(-3, 4)), shorts([0]), Floats([0]), r.randrange(-60, 10),
            r.randrange(5, 30), count]


def shift_limits(r):
    """An s_shift_limits for 8000 samples a second."""
    return Record(struct.pack('<11H2xf', HALF, 10, 2 * HALF, r.randrange(2, 9), 7, 4, 2, 10, r.choice((20, 30)), 2, 5, r.choice((3.5, r.uniform(0.5, 8)))))


SEARCHES = {
    'window_search_extra_pulse': (None, extra_pulse),
    'window_code_3_pulses': (None, lambda r: pulses_in_a_window(r, WIDE, 3)),
    'window_code_4_pulses': (None, lambda r: pulses_in_a_window(r, NARROW, 4)),
    'two_pulse_code': (None, lambda r: [noise(r, HALF), r.randrange(-3, 512), r.choice((HALF, HALF // 2))]),
    'pulse_guess_signs': (None, lambda r: [shorts([0] * HALF), noise(r, HALF, r.choice((0.01, 9))), noise(r, HALF, 9), r.choice((HALF, HALF // 2))]),
    'epoch_quantize': (None, lambda r: [shorts([r.choice((r.randrange(-60, 200), 17, 18))]), shorts([0])]),
    'window_search': (None, window_to_search),
    'two_pulse_search': (None, lambda r: [falling(r, HALF), HALF, Floats([0] * 4 * HALF), shorts([0] * 16), Floats([0] * 4), r.uniform(1, 99), r.uniform(-9, 9),
                                          noise(r, HALF, 9), noise(r, HALF, 9), r.randrange(2)]),
    'epoch_follow': (None, lambda r: first_epochs(r, False)),
    'epoch_restart': (None, lambda r: first_epochs(r, True)),
    'epoch_find_new': (None, epochs_to_find),
    'epoch_find_next': (None, epochs_to_find),
    'warp_energy_contour': (None, lambda r: [noise(r, 180, 99), noise(r, 180), r.choice((160, 170)), shift_limits(r)]),
    'warp_lag_contour': (None, lambda r: [noise(r, 100), r.uniform(20, 147), r.uniform(20, 147), HALF, shift_limits(r)]),
    'warp_update_shift': (None, lambda r: [r.randrange(1, 6), r.choice((0.1, 0.4, r.random())), Floats([r.uniform(18, 150)]),
                                           Floats([r.choice((r.uniform(-32, 32), 2.0, -2.0, 5.0, -5.0, 20.0))]), shorts([r.randrange(-1, 2)]), shorts([9]), 20, 147,
                                           shift_limits(r)]),
    'warp_check_pulse': (None, lambda r: [shorts([1]), noise(r, 90, 9), r.choice((r.randrange(1, 91), 4, 5, 6)), positive(r, 90, 1, 999), shift_limits(r)]),
    'warp_interpolate': (None, lambda r: [Floats([0]), Hidden((noise(r, 300),)), Within((1, 4 * 200)), r.choice((-1, 1, 1)) * r.randrange(0, 720) / 8 + r.uniform(0, 0.1)]),
    'warp_make_target': (None, lambda r: [Hidden((noise(r, 300),)), Within((0, 4 * 200)), Floats([r.uniform(20, 147) for _ in range(90)]), shift_limits(r)]),
}


# the arguments of these depend on each other, or the last bit of a sum decides at a border
WITHOUT_BORDERS = 'post_filter_block', 'voicing_find', 'onset_find', 'harmonics_synthesize', 'lag_search'
# without records that hold addresses
CHAT = {
    'vector_dot_product': (float, lambda r: [noise(r, 40), noise(r, 40), r.randrange(1, 41)]),
    'vector_scale': (None, lambda r: [noise(r, 40), r.randrange(1, 41), r.uniform(-3, 3), noise(r, 40)]),
    'vector_compress': (None, lambda r: [positive(r, 40), r.randrange(1, 41), r.choice((0.0, 100.0, 250.0)), noise(r, 40)]),
    'spectrum_compress': (float, lambda r: [10 ** r.uniform(-8, 0)]),
    'parabola_find_peak': (float, lambda r: [r.uniform(0, 5), r.uniform(5, 9), r.uniform(0, 5), Floats([0])]),
    'log2_fast': (float, lambda r: [10 ** r.uniform(-9, 9)]),
    'exp2_fast': (float, lambda r: [r.choice((r.uniform(-20, 20), float(r.randrange(-9, 9))))]),
    'root4_fast': (float, lambda r: [r.random() ** 4]),
    'table_find_nearest': (NUMBER, lambda r: [r.uniform(-1, 9), rising(r, 16, 0.5), 16]),
    'table_get': (float, lambda r: [noise(r, 8), 8, r.randrange(10)]),
    'pair_find_nearest': (NUMBER, lambda r: [noise(r, 2), noise(r, 64), 32]),
    'pair_get': (None, lambda r: [r.randrange(36), noise(r, 64), 32, noise(r, 2)]),
    'pair_quantize': (None, lambda r: [whole([0, 0]), noise(r, 2), r.randrange(1, 3), *pair_tables(r)]),
    'pair_dequantize': (None, lambda r: [whole([r.randrange(32), r.randrange(16)]), noise(r, 2), *pair_tables(r)]),
    'pitch_quantize': (NUMBER, lambda r: [r.uniform(8, 160)]),
    'pitch_dequantize': (float, lambda r: [r.randrange(256)]),
    'pitch_of_first_half': (float, lambda r: [r.uniform(8, 160), r.uniform(8, 160), r.random(), r.random()]),
    'pitch_between': (float, lambda r: [r.choice((20.0, 29.0, 60.0)), r.choice((20.0, 22.0, 29.0, 61.0)), r.random() ** 3, r.random() ** 3]),
    'voicing_quantize': (NUMBER, lambda r: [r.random(), r.random(), r.random()]),
    'voicing_dequantize': (None, lambda r: [r.randrange(16), r.random(), Floats([0]), Floats([0])]),
    'frame_gain_quantize': (NUMBER, lambda r: [r.uniform(-20, 20)]),
    'frame_gain_dequantize': (float, lambda r: [r.randrange(66)]),
    'spectrum_quantize': (None, lambda r: [noise(r, ORDER, 1.2), whole([0] * 13), ORDER, r.choice((0.0, 0.3, 0.9))]),
    'spectrum_dequantize': (None, lambda r: [whole([r.randrange(8) for _ in range(13)]), noise(r, ORDER), ORDER, r.choice((0.0, 0.3, 0.9))]),
    'voicing_get_band': (NUMBER, lambda r: [r.randrange(20, 100), r.uniform(8, 160)]),
    'voicing_correct': (float, lambda r: [r.random(), r.random(), r.random(), r.uniform(30, 60), r.uniform(30, 60)]),
    'voicing_of_pitch': (float, lambda r: [r.uniform(20, 160), noise(r, 2 * SPECTRUM + 2, 100), r.randrange(60, 200)]),
    'voicing_find': (None, lambda r: [Floats([r.random()]), positive(r, SPECTRUM + 1), Floats([r.uniform(20, 160)]), Floats([0]), positive(r, 20),
                                      rising(r, 20, 5), 20]),
    'window_symmetric': (None, lambda r: [noise(r, 41), noise(r, 21), noise(r, 41), r.randrange(2, 42)]),
    'window_cosine': (None, lambda r: [noise(r, 81), r.randrange(4, 82), 0.54, 0.46]),
    'window_hamming': (None, lambda r: [noise(r, 81), r.randrange(4, 82)]),
    'window_length_for_pitch': (NUMBER, lambda r: [r.uniform(8, 160)]),
    'peaks_pick': (None, lambda r: [positive(r, 100), r.randrange(3), r.randrange(50, 99), r.choice((5, 48)), whole([0] * 60), whole([0])]),
    'peaks_select': (None, lambda r: [positive(r, 100, 0.1, 1e6), r.randrange(40, 98), whole([0] * 60), whole([0]), r.choice((1e6, 1e8))]),
    'peaks_add_differences': (None, lambda r: [positive(r, 20, 0.01, 1), rising(r, 20, 9), r.randrange(1, 21), 54.4, noise(r, 100), noise(r, 100),
                                               whole([0])]),
    'random_next': (NUMBER, lambda r: [whole([r.randrange(1, 0x7ffffffe)])]),
    'phases_randomize': (None, lambda r: [noise(r, 64), 64, r.randrange(65), whole([r.randrange(1, 0x7ffffffe)])]),
    'phases_disperse': (None, lambda r: [r.uniform(20, 160), noise(r, 80), r.randrange(9), r.randrange(10, 81)]),
    'phases_add_excitation': (None, lambda r: [r.uniform(-3, 3), r.uniform(-3, 3), noise(r, 8, 3), noise(r, 80, 3), r.randrange(8, 81), r.randrange(9)]),
    'harmonics_split': (None, split_harmonics),
    'harmonics_get_levels': (None, harmonic_levels),
    'unvoiced_get_level': (float, lambda r: [r.uniform(20, 160), r.uniform(1, 25)]),
    'overlap_add': (None, overlapped),
    'cycle_resample': (float, lambda r: [noise(r, 60), 60, Hidden((noise(r, 1 + 64 + 3),)), Within((1, 4)), 6, r.uniform(0.2, 3), r.random()]),
    'reflections_to_angles': (None, lambda r: [ORDER, noise(r, ORDER), noise(r, ORDER)]),
    'reflections_from_angles': (None, lambda r: [ORDER, noise(r, ORDER, 1.5), noise(r, ORDER)]),
    'filter_from_reflections': (None, lambda r: [noise(r, 18, 0.9), noise(r, 19), r.choice((1, 2, 5, 12, 18))]),
    'filter_from_correlation': (None, lambda r: [correlation(r, 19), r.choice((1, 2, 5, 12, 18)), noise(r, 19), noise(r, 18), Floats([0])]),
    'filter_widen': (None, lambda r: [noise(r, 19), noise(r, 19), r.choice((5, 12, 18)), r.uniform(0.9, 1)]),
    'filter_to_cepstrum': (None, lambda r: [r.uniform(-3, 3), noise(r, 13, 0.3), 12, noise(r, 44), r.choice((1, 2, 13, 44))]),
    'envelope_interpolate': (None, lambda r: [r.uniform(3.3, 20), positive(r, SPECTRUM + 1), SPECTRUM + 1]),
    'envelope_from_peaks': (None, lambda r: [positive(r, SPECTRUM + 1), positive(r, 31), rising(r, 31, 8), 30, noise(r, SPECTRUM + 1), r.uniform(4, 25)]),
    'spectrum_warp': (None, lambda r: [noise(r, SPECTRUM), noise(r, SPECTRUM)]),
    'frequency_warp': (float, lambda r: [r.uniform(0, 256)]),
    'envelope_to_filter': (None, lambda r: [Floats([r.uniform(4, 9) for _ in range(SPECTRUM)]), ORDER, Floats([0]), noise(r, 13), noise(r, 12)]),
    'spectrum_to_envelope': (None, lambda r: [noise(r, ORDER, 1.0), r.uniform(-2, 9), noise(r, LEVELS + 1), noise(r, LEVELS + 1), noise(r, ORDER), noise(r, 13)]),
    'envelope_sharpen': (None, lambda r: [noise(r, LEVELS + 1, 6), r.uniform(-2, 9), noise(r, ORDER, 0.9)]),
    'cepstrum_to_envelope': (None, lambda r: [noise(r, 44, 0.4), r.choice((13, 44)), r.choice((6, 7)), noise(r, 130)]),
    'spectrum_find_peaks': (None, lambda r: [some_spectrum(r), noise(r, SPECTRUM + 1, 0.01), noise(r, SPECTRUM + 1), noise(r, 100), noise(r, 100), whole([0])]),
    'fft_forward': (None, lambda r: [noise(r, 514), r.randrange(5, 11)]),
    'fft_centered': (None, lambda r: [noise(r, 261), r.randrange(161, 262), noise(r, 514), 9]),
    'pitch_find': (float, lambda r: [spectrum(r, 514, 10.0), Floats([r.uniform(20, 160), r.uniform(0, 6)])]),
    'harmonics_overlap_add': (None, lambda r: [noise(r, 80), r.uniform(1, 9), whole_turns(r, 80), r.randrange(5, 25), 80, noise(r, 80), noise(r, 80)]),
    'harmonics_make_phases': (None, lambda r: [Floats([r.uniform(-3, 3), r.uniform(-3, 3), 0, 0, r.uniform(5, 60)]), noise(r, 80, 3), r.uniform(5, 60),
                                               noise(r, 80), noise(r, 80, 3), r.randrange(9, 40), Floats([0]), Floats([0]), r.randrange(2), 80, r.randrange(2)]),
    'harmonics_synthesize': (None, lambda r: [Floats([r.uniform(-3, 3), r.uniform(-3, 3), 0, 0, r.uniform(5, 60)]), 1, noise(r, 80), noise(r, 80), noise(r, 80),
                                              r.uniform(20, 160), r.random(), noise(r, LEVELS + 1, 4), noise(r, LEVELS + 1, 4), noise(r, LEVELS + 1, 3),
                                              noise(r, LEVELS + 1, 3), r.choice((0.25, 0.5, 1.0)), r.randrange(2), whole([r.randrange(1, 0x7ffffffe)])]),
    'pairs_split': (None, lambda r: [noise(r, 80), noise(r, 40), noise(r, 40), r.randrange(1, 41)]),
    'spectrum_energies': (None, lambda r: [noise(r, 40), noise(r, 40), r.randrange(1, 41), noise(r, 40)]),
    'spectrum_energies_of_pairs': (None, lambda r: [noise(r, 80), r.randrange(1, 41), noise(r, 40)]),
    'pitch_refine_in_time': (float, lambda r: [tone(r, 261, 47.3), 261, r.uniform(42, 52), Floats([0]), r.choice((0.0, 0.05, 0.2))]),
    'pitch_refine_in_spectrum': (SHORT, lambda r: [r.uniform(20, 100), positive(r, 20, 0.01, 1), rising(r, 20, 9), 20, Floats([0]), Floats([0]), Floats([0])]),
    'pitch_search': (None, lambda r: [r.uniform(0.2, 2), 20.0, 90.0, Floats([0]), 12, positive(r, 12, 0.01, 1), 6.0,
                                      whole([p * 2048 + r.randrange(2048) for p in peak_places(r, 12, 250)]), Floats([0])]),
    'pitch_rate': (float, lambda r: [r.uniform(20, 160), *pitches_to_rate(r)]),
    'pitch_rate_all': (None, lambda r: [noise(r, 89), *pitches_to_rate(r)]),
    'pitch_list_candidates': (NUMBER, lambda r: [positive(r, 100, 0.05, 1.0), 96, *pitches_to_rate(r)[:2], noise(r, 3), noise(r, 3), r.uniform(20, 160),
                                                 r.uniform(0, 6), whole([0])]),
    'input_high_pass': (None, lambda r: [shorts([r.randrange(-32768, 32768) for _ in range(80)]), noise(r, 40), 40, Floats([r.uniform(-99, 99), 50.0, 0.94]),
                                         r.randrange(2)]),
    'output_give_held': (None, lambda r: [noise(r, 80, 40000), 80, shorts([0] * 80)]),
    'voice_effect_set': (WORD, lambda r: [mask(r), bytes(0x54)]),
    'voice_effect_copy': (WORD, lambda r: [noise(r, 21), noise(r, 21)]),
    'voice_effect_export': (WORD, lambda r: [noise(r, 21), noise(r, 18)]),
    'voice_effect_import': (WORD, lambda r: [r.choice((bytes(0x48), noise(r, 18))), noise(r, 21)]),
    'ring_find_frame_end': (WORD, lambda r: [frames_in_a_ring(r), 8 * r.randrange(4), 8 * r.randrange(4), 32, r.choice((1, 2)), 0]),
}
# the same for the speech codec
SPEECH = {
    'absolute': (Double, lambda r: [Double(r.uniform(-9, 9))]),
    'power': (Double, lambda r: [Double(r.uniform(0.1, 9)), Double(r.uniform(-3, 3))]),
    'square_root': (Double, lambda r: [Double(r.uniform(0, 99))]),
    'bits_put': (None, lambda r: [r.randbytes(16), r.randrange(60), r.getrandbits(16), r.randrange(17)]),
    'bits_move': (None, lambda r: [r.randbytes(24), r.randrange(60), r.randbytes(24), r.randrange(60), r.randrange(110)]),
    'bits_get': (NUMBER, lambda r: [r.randbytes(16), r.randrange(60), r.choice((0, 1, 7, 8, 24, 32, r.randrange(33)))]),
    'bits_for_count': (WORD, lambda r: [r.choice((0, 1, 2, 1 << r.randrange(32), r.getrandbits(r.randrange(1, 33))))]),
    'bits_get_numbers': (NUMBER, lambda r: [r.randbytes(16), whole([r.randrange(20)]), r.choice((128, 40)), shorts([0] * 10), r.randrange(-9, 1),
                                            r.randrange(2, 40), r.randrange(1, 11)]),
    'excitation_at_lag': (None, lambda r: [Floats([0]), Hidden((noise(r, 400),)), Within((1, 4 * 300)), r.uniform(20, 250)]),
    'adaptive_code_along_lags': (None, lambda r: [Hidden((noise(r, 380),)), Within((0, 4 * 300)), r.choice((40, 80)), Floats([r.uniform(20, 250) for _ in range(80)])]),
    'adaptive_code_decode': (None, lambda r: [Hidden((noise(r, 480),)), Within((0, 4 * 300)), r.choice((40, 80)), noise(r, 80), r.randrange(80, 1000) / 4]),
    'lag_from_code': (NUMBER, lambda r: [r.randrange(260), shorts([20, 40, 80, 147]), Floats([0])]),
    'lag_to_code': (None, lambda r: [r.randrange(80, 588) / 4, Floats([20, 40, 80, 147]), whole([0])]),
    'lag_search_range': (NUMBER, lambda r: [noise(r, 80), Hidden((noise(r, 230),)), Within((1, 4 * 150)), falling(r, 80), r.choice((40, 80)), 80, 140, Floats([0]),
                                            whole([0])]),
    'lag_search': (NUMBER, lambda r: [noise(r, 80), Hidden((noise(r, 416 + 160, 1000),)), Within((1, 0)), falling(r, 80), 1, r.choice((40, 80)),
                                      Floats([20, 40, 80, 147]), Floats([r.choice((r.randrange(72, 600) / 4, 20.0, 147.0))]), shorts([0]), noise(r, 80),
                                      r.choice((4, 8, 32))]),
    'lattice_filter': (None, lambda r: [some_samples(r, 80), noise(r, 80), noise(r, 5), noise(r, 4, 0.9), noise(r, 5), 80, 4]),
    'high_pass_filter': (None, lambda r: [some_samples(r, 80), noise(r, 80), noise(r, 16), 80, r.choice(RATES)]),
    'lpc_weight': (None, lambda r: [noise(r, 16), noise(r, 16), r.uniform(0.5, 1), r.choice((10, 16))]),
    'synthesis_filter': (None, lambda r: [Hidden((noise(r, 96),)), Within((0, 64)), noise(r, 80), noise(r, 16, 0.1), noise(r, 16), r.choice((40, 80)),
                                          r.choice((10, 16)), r.randrange(2), r.randrange(2)]),
    'prediction_filter': (NUMBER, lambda r: [noise(r, 80), noise(r, 80), noise(r, 16), noise(r, 16), r.choice((40, 80)), r.choice((10, 16))]),
    'post_filter_block': (NUMBER, refused_filter),
    'speech_find_rate': (POINTER, lambda r: [r.choice(RATES), r.choice((1, 1, 1, 2)), r.choice(BYTE_RATES)]),
    'speech_find_post_filter': (POINTER, lambda r: [r.choice(RATES), r.choice(BYTE_RATES), r.choice((0, 1))]),
    'speech_find_mode_tree': (POINTER, lambda r: [r.choice(RATES), r.choice(BYTE_RATES), r.choice((0, 1))]),
    'speech_check_config': (NUMBER, lambda r: [whole([r.choice(RATES)]), shorts([r.choice((1, 1, 1, 2))]), whole([r.choice(BYTE_RATES)]),
                                               shorts([r.choice((r.randrange(20, 200), 50))]), shorts([r.randrange(8)]), whole([r.choice((1, 1, 0))])]),
    'speech_decoder_buffer_bits': (NUMBER, lambda r: [r.choice(RATES), r.choice(BYTE_RATES), r.randrange(20, 200), r.randrange(6), 3, r.choice((0, 512)),
                                                      r.randrange(2), whole([0])]),
    'speech_check_format': (NUMBER, lambda r: [r.randbytes(0x40)]),
    # a codec of zeros is one that was not set up
    'speech_encoder_encode': (NUMBER, lambda r: one_is_missing(r, [bytes(0x4000), some_samples(r, 80), 160, whole([0]), Qword(0), bytes(40), 40, whole([0]), whole([0]),
                                                                   bytes(8), some_samples(r, 80), 160, whole([0]), 0], (0, 1, 3, 5, 7, 8, 9, 10, 12)), 60),
    'speech_encoder_flush': (NUMBER, lambda r: one_is_missing(r, [bytes(0x4000), bytes(40), 40, whole([0]), whole([0]), bytes(8), some_samples(r, 80), 160,
                                                                  whole([0]), 0], (0, 1, 3, 4, 5, 6, 8)), 40),
    'speech_decoder_decode': (NUMBER, lambda r: one_is_missing(r, [0, bytes(40), 40, whole([0]), 0, Qword(0), whole([0])], (1, 3, 6)), 32),
    'speech_decoder_get_samples': (NUMBER, lambda r: [0, whole([9]), some_samples(r, 9), 18, whole([0]), bytes(8)], 24),
    'speech_decoder_begin_flush': (NUMBER, lambda r: [0], 4),
    'speech_decoder_reset': (NUMBER, lambda r: [0], 4),
    'fourier_transform_complex': (None, lambda r: [noise(r, 128), noise(r, 128), r.randrange(1, 8), r.randrange(2)]),
    'fourier_transform_real': (NUMBER, lambda r: [noise(r, 1026), r.choice((0, 2, 5, 7, 10, 11))]),
    'fourier_inverse_real': (NUMBER, lambda r: [noise(r, 260), r.choice((7, 7, 6))]),
    'fourier_inverse_half_spectrum': (NUMBER, lambda r: [noise(r, 260), r.choice((7, 7, 6)), r.choice((1, 1, 0))]),
    'adaptive_gain': (None, lambda r: [r.choice((0.0, r.uniform(0.1, 9))), r.uniform(-9, 9), Floats([0])]),
    'gain_quantize': (None, lambda r: [rising(r, 16, 1.0), rising(r, 16, 1.0), 16, Floats([r.uniform(-1, 20)]), shorts([0])]),
    'gain_quantize_silence': (None, lambda r: [Floats([10 ** r.uniform(-2, 4)]), shorts([0])]),
    'gain_quantize_unvoiced': (None, lambda r: [Floats([10 ** r.uniform(-2, 4)]), shorts([0])]),
    'lsf_interpolate': (None, lambda r: [noise(r, 16), noise(r, 16), noise(r, 16), r.random(), r.choice((10, 16))]),
    'lsf_stabilize': (None, lambda r: [Floats([r.uniform(-0.01, 0.52) for _ in range(16)]), r.choice(RATES), r.choice((10, 16))]),
    'lsf_to_lpc': (None, lambda r: [some_lsf(r), noise(r, 17), r.choice((10, 16))]),
    'lsf_weights': (None, lambda r: [some_lsf(r), noise(r, 16, 0.3), noise(r, 16), r.choice((10, 16))]),
    'lpc_to_lsf': (NUMBER, lambda r: [noise(r, 16, 0.4), noise(r, 17), some_lsf(r), r.choice((10, 16))]),
    'chebyshev_value': (float, lambda r: [r.uniform(-1, 1), noise(r, 8), r.choice((10, 16))]),
    'noise_position': (SHORT, lambda r: [r.getrandbits(16), r.randrange(4), r.choice((40, 80, 160))]),
    'noise_next_seed': (None, lambda r: [shorts([r.randrange(-32768, 32768)])]),
    'noise_code_for_silence': (None, lambda r: [r.getrandbits(16), r.choice((40, 80)), noise(r, 80), noise(r, 80, 50), Floats([0]), r.randrange(4)]),
    'noise_code_search': (None, lambda r: [noise(r, 80, 50), falling(r, 80), r.choice((40, 80)), noise(r, 80), Floats([0]), shorts([0])]),
    'zero_crossing_rate': (float, lambda r: [r.choice((noise(r, 80), Floats([1.0] * 80))), r.randrange(81)]),
    'pitch_low_pass': (None, lambda r: [noise(r, 80), noise(r, 200), 200, 80, r.choice(RATES)]),
    'pitch_multiple_error': (float, lambda r: [r.uniform(20, 150), r.uniform(20, 150)]),
    'find_two_lowest': (None, lambda r: [noise(r, 12), r.randrange(2, 13), whole([0]), whole([0])]),
    'levinson_durbin': (float, lambda r: [Floats([1000 * c for c in struct.unpack('<17f', correlation(r, 17))]), noise(r, 17), noise(r, 17), noise(r, 17), r.choice((10, 16))]),
    'spectrum_multiply': (None, lambda r: [noise(r, 130), noise(r, 130)]),
    'pulses_decode': (None, lambda r: [r.randrange(5, 11), r.choice((40, 80)), noise(r, 80), shorts([r.randrange(128) for _ in range(5)])]),
    'pulse_from_code': (None, lambda r: [r.randrange(512), r.choice((8, 16)), r.randrange(1, 3), shorts([0, 0]), shorts([0, 0])]),
    'pulse_to_code': (NUMBER, lambda r: [shorts([r.randrange(8), r.randrange(8)]), shorts([r.choice((-1, 1)), r.choice((-1, 1))]), 8, r.randrange(4), shorts([0])]),
    'correlate_with_response': (None, lambda r: [noise(r, 80), noise(r, 80), falling(r, 80), r.choice((40, 80))]),
    'convolve_start': (None, lambda r: [noise(r, 80), noise(r, 80), noise(r, 80), r.choice((8, 40, 80))]),
    'speech_convolve': (None, lambda r: [noise(r, 80), noise(r, 80), noise(r, 80), r.choice((8, 40, 80))]),
    'convolve_sparse': (None, lambda r: [noise(r, 80), noise(r, 80), Floats([r.choice((0, 0, 0, 1.5)) for _ in range(80)]), r.choice((8, 40, 80))]),
    'float_sum': (float, lambda r: [noise(r, 40), r.randrange(41)]),
    'float_max': (float, lambda r: [Floats([r.randrange(-9, 9) for _ in range(12)]), r.randrange(1, 13), shorts([0])]),
    'float_max_allow_empty': (float, lambda r: [Floats([r.randrange(-9, 9) for _ in range(12)]), r.randrange(13), shorts([0])]),
    'float_dot_product': (float, lambda r: [noise(r, 40), noise(r, 40), r.randrange(41)]),
    'speech_dot_product': (float, lambda r: [noise(r, 40), noise(r, 40), r.randrange(41)]),
    'float_magnitude': (float, lambda r: [r.uniform(-9, 9)]),
    'float_add': (None, lambda r: [noise(r, 40), noise(r, 40), noise(r, 40), r.randrange(41)]),
    'float_sub': (None, lambda r: [noise(r, 40), noise(r, 40), noise(r, 40), r.randrange(41)]),
    'float_mul': (None, lambda r: [noise(r, 40), r.uniform(-3, 3), noise(r, 40), r.randrange(41)]),
    'float_muladd': (None, lambda r: [noise(r, 40), r.uniform(-3, 3), noise(r, 40), noise(r, 40), r.randrange(41)]),
    'float_copy': (None, lambda r: [noise(r, 40), noise(r, 40), r.randrange(41)]),
    'float_clear': (None, lambda r: [noise(r, 40), r.randrange(41)]),
    'float_fill': (None, lambda r: [noise(r, 40), r.uniform(-3, 3), r.randrange(41)]),
    'short_copy': (None, lambda r: [some_samples(r, 40), shorts([0] * 40), r.randrange(41)]),
    'short_fill': (None, lambda r: [shorts([0] * 40), r.randrange(-99, 99), r.randrange(41)]),
    'mean_magnitude': (None, lambda r: [noise(r, 40, r.choice((1, 50))), Floats([0]), r.randrange(1, 41)]),
    'samples_to_short': (None, lambda r: [noise(r, 40, 50000), shorts([0] * 40), r.randrange(41)]),
}
# with such records: these need addresses of 32 bits
RECORDS = {
    'part_classify': (None, sorted_part),
    'sample_ring_put': (None, lambda r: [*ring(r, 50, noise(r, 50)), r.randrange(-50, 50), r.randrange(1, 51), noise(r, 50)]),
    'sample_ring_get': (None, lambda r: [*ring(r, 300, noise(r, 300)), r.randrange(300), r.randrange(1, 200), noise(r, 200)]),
    'onset_find': (ROUNDED, lambda r: [Record(struct.pack('<10f', *struct.unpack('<8f', noise(r, 8, 100)), r.uniform(0, 500), r.uniform(0, 500))
                                              + whole([r.randrange(4), r.choice((0, 80, 158))])),
                                      Hidden((whole([400, r.randrange(400), 0]),)), Hidden((Floats([a * (30 if i % 180 > 90 else 1) for i, a in enumerate(
                                          struct.unpack('<400f', noise(r, 400, 100)))]),)), Address((1, 8, 2)), Within((1, 0)), r.randrange(80, 200),
                                      r.randrange(161, 262), noise(r, 161)]),
    'creak_detect': (NUMBER, lambda r: [Floats([0] * 10 + [r.uniform(60, 90), r.random()] + [0] * 8 + [r.uniform(-1, 1)] + [0] * 24),
                                        Floats([r.uniform(30, 45), r.uniform(0, 9), 0]), Hidden((noise(r, 13, r.choice((0.05, 0.15, 0.4))),)), Address((1, 8, 2)),
                                        noise(r, 13, r.choice((0.02, 0.1))), 12]),
    'creak_note_frame': (None, lambda r: [Floats([r.uniform(39, 42), r.random()] + [0] * 8 + [r.uniform(39, 42), r.random()] + [0] * 33),
                                          Floats([r.choice((1000.0, r.uniform(39, 42))), float(r.randrange(9)), 0])]),
}


def prepare_calls(o):
    """The processor of the console, and the tables of the transforms, which a codec makes when it is created."""
    from test_xvoice import prepare
    prepare(o)
    o.call(WHERE['fft_create_tables'])


@cases(len(CHAT))
def functions_of_the_chat_codec(o, r, turn):
    prepare_calls(o)
    return single_case(o, r, CHAT, turn, CALL, where=WHERE, without_borders=WITHOUT_BORDERS)


@cases(len(SPEECH))
def functions_of_the_speech_codec(o, r, turn):
    prepare_calls(o)
    return single_case(o, r, SPEECH, turn, CALL, where=WHERE, without_borders=WITHOUT_BORDERS)


@cases(len(SEARCHES))
def searches_of_the_speech_codec(o, r, turn):
    """The searches by themselves: inside of the encoder a wrong number in one of them mostly leads to the same choice."""
    prepare_calls(o)
    return single_case(o, r, SEARCHES, turn, CALL, times=60, where=WHERE, without_borders=SEARCHES)


@cases(len(RECORDS), not_with_64_bits='these records hold addresses, and are longer there')
def functions_with_records(o, r, turn):
    """Functions that get a record with addresses."""
    prepare_calls(o)
    return single_case(o, r, RECORDS, turn, CALL, times=1000 if turn == 0 else 100, where=WHERE, without_borders=WITHOUT_BORDERS)
