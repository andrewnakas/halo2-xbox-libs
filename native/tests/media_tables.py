"""Invented media tables shared by the game-free runner and standalone examples."""
import math
import struct

from beside import number
from own_media import floats


def audio(put):
    # Four 1 kHz bands at 8 kHz. The edge beyond Nyquist is clipped to the last line. Code 00 holds the exponent steady (delta 0) or ends the spectrum.
    put('g_critical_bands', struct.pack('<25H', 1000, 2000, 3000, *range(5000, 27000, 1000)))
    for name, symbol in [('exponent', 60), ('noise_gain', 18)]:
        put('g_' + name + '_codes', struct.pack('<4H', *(0x8800 + symbol + i for i in range(4))))
    for rate in ('low', 'middle', 'high'):
        for channel in ('g_', 'g_difference_'):
            put(channel + 'levels_' + rate, struct.pack('<2H', 1, 1))
            put(channel + 'codes_' + rate, struct.pack('<4H', 0x8801, 0x8800, 0x8802, 0x8803))
    # Uniformly spaced line frequencies give a flat filter. The two sets of roots alternate.
    put('g_line_spectrum', floats([-2 * math.cos(math.pi * i / 11) for i in range(1, 11) for _ in range(16)]))
    put('g_exponents_down', floats([10 ** (-i / 16) * 2 ** (i // 4) for i in range(72)]))
    put('g_exponents_up', floats([10 ** (i / 16) / 2 ** (i // 4) for i in range(1, 51)]))
    put('g_gain_fractions', floats([10 ** (i / 20) / 2 ** (4 + i // 8) for i in range(18, 146)]))
    put('g_silence_after_seek', number(10))


def chat(put):
    # Gain, voicing and pitch take 20 bits. Six pairs get five bits each.
    # Four corrections take 4, 3, 2 and 1 bits. The last two pairs each have a spare bit. A zero and the check bit finish the frame.
    widths = (7, 5, 8, 5, 4, 5, 3, 5, 2, 5, 1, 5, 1, 5, 1, 1, 1)
    assert sum(widths) == 64 and max(widths) <= 8
    put('g_frame_code_bits', struct.pack('<17h', *widths))
    for book, corrections in zip(('g_voiced_code_book', 'g_unvoiced_code_book', 'g_code_book_2', 'g_code_book_3', 'g_code_book_4'),
                                 (32, 32, 16, 8, 4)):
        # The only pair within the range of two angles is zero. No rotation or correction.
        put(book, struct.pack('<I8xI', 32, corrections))
        put(book + '_turns', floats([1., 0.] * 32))
        put(book + '_pairs', floats([0., 0.] + [10.] * 62))
    for book in ('g_code_book_5', 'g_code_book_6'):
        put(book, number(32))
    # Gain zero is nearest throughout the input range. Negative gains let a decoder test select quieter frames.
    put('g_gains', floats([0.] + [-30. - i / 8 for i in range(63)]))
    pitches = [8 + i * 152 / 88 for i in range(89)]
    put('g_pitches', floats(pitches))
    put('g_pitches_times_64', struct.pack('<89h', *(round(p * 64) for p in pitches)))
    put('g_pitch_distances', struct.pack('<89I', *(round(512 * 4096 / p) for p in pitches)))
    put('g_pitch_window', floats([1.] * 146))
    put('g_compress_polynomials', floats([0., 0., 0., 0., 0., 1.] * 6))
    put('g_spline_weights', floats([0., 1., 0., 0.] * 64))


def mail(put, words):
    # The simulated mail codec packs twelve 20 ms frames into one block.
    # At 8 kHz and 625 bytes per second, that is 1920 samples and 150 bytes.
    put('g_speech_rates', struct.pack('<IHH', 8000, 1, 1))
    put('g_rates_8k', struct.pack('<IHH4xH2xIH', 5000, 150, 5, 6, 11, 5))
    put('g_layout_8k', struct.pack('<4HIH', 160, 3, 4, 1, 160, 2))
    words('g_speech_post_filters_8k', 5000, 1, 1, 1, 1)  # filter shape 1 for each frame part
    # Three codes of each even length from two to ten bits, then two of length twelve.
    words('g_speech_mode_trees_8k', 5000, 1, *(i | (i // 3) << 16 for i in range(17)))
    # Unity input filters leave the 200 Hz test tone intact.
    put('g_high_pass_zeros_8k', floats([1., 0., 0., 0., 0.] * 33))
    put('g_low_pass_8k', floats([0., 0., 0., 0., 1.]))
    put('g_analysis_8k', struct.pack('<H2xIf', 10, 240, 20.))
    # One rate target per class. Each list ends at -1. Five signed pulses need 25 bits per part.
    choices = [[0, 0, mode] + [0xffffffff] * 11 for mode in (0, 1, 4, 4)]
    words('g_speech_rate_modes', 8000, 5000, *sum(choices, []))
    put('g_encoder_mode_count', struct.pack('<H', 18))
    # Read two bits at a time. At each level 10, 11 and 00 name modes in that order.
    # From 01, advance three entries to the next row and read two more bits.
    codes, tree = [], []
    prefix = 0
    for first in range(0, 15, 3):
        codes.extend((prefix | 2, prefix | 3, prefix))
        leaf = 0x8000 | first
        tree.extend((leaf + 2, 0x2003, leaf, leaf + 1))
        prefix = (prefix | 1) << 2
    # The last row has only two modes. The other slots select an unassigned code.
    codes.extend((prefix | 2, prefix | 3))
    tree.extend((0x8011, 0x8011, 0x800f, 0x8010))
    put('g_mode_codes', struct.pack('<17H', *codes))
    put('g_mode_code_tree', struct.pack('<24H', *tree))
    silence = (0, 0, 0, 0, 8)
    noise = (0, 1, 1, 0, 28)
    pulses = (2, 2, 4, 5, 77)
    windows = (1, 2, 2, 0, 61)
    # A pair of signed pulses shares one sign bit. Seven pulses take two pairs and three singles.
    seven = (1, 2, 4, 7, 87)
    modes = [silence, noise, silence, windows, pulses, seven] + [silence] * 12
    put('g_encoder_modes', b''.join(struct.pack('<3H2x2HI8x2HIH2x', 2, pitch, kind, book, count, 1, 1, int(book == 2), bits, i if i < 17 else 0xffff)
                                    for i, (pitch, kind, book, count, bits) in enumerate(modes)))
    for kind in ('voiced', 'transition'):
        put('g_' + kind + '_mode_lists_625', struct.pack('<4H', 3, 3, 4, 5) * 18)
    put('g_unvoiced_gain_limits', floats([1e6] * 63))
    put('g_sine', floats([math.sin(math.tau * i / 1024) for i in range(769)]))
    put('g_cosines_10', floats([math.cos(math.pi * i * k / 200) for i in range(200) for k in range(5, 0, -1)]))
    for table in ('g_post_filter_divisors', 'g_post_filter_exponents'):
        put(table, floats([1.] * 48))
    put('g_silence_level_limits', floats(range(1, 256)))
    put('g_noise', floats([1., -1.] * 500))
    put('g_unvoiced_gains', floats([0., 64.]))
    # Silence shares one eight-bit gain between two parts. Noise starts at one of 256 positions.
    # The other modes use five pulses with one pitch, windows, five pulses with two lags, or seven pulses.
    rows = [(0, 0, 4, 0, 0, 0), (0, 8, 6, 1, 1, 0), (1, 25, 7, 2, 4, 5), (1, 20, 7, 2, 2, 0), (2, 25, 7, 2, 4, 5), (1, 33, 7, 2, 4, 7)]
    put('g_decoder_modes', b''.join(struct.pack('<8H', i, 2, *row) for i, row in enumerate(rows + [rows[-1]] * 11)))
    put('g_lsf_means', floats([i / 22 for i in range(1, 11)] + [0.] * 22 + [i / 34 for i in range(1, 17)]))
    # wmav_lib.h fixes the totals for single and joint coding. Order 10 uses four six-bit
    # indices. Joint coding adds the five-bit mixture and three indices for the first two frames.
    books = {'g_lsf_10': (6, 6, 6, 6), 'g_pair_10': (6, 6, 7)}
    # Order 16 uses 14 + 13 + 7 bits. Joint coding adds the mixture and three seven-bit indices.
    for part, first, length, widths in (('low', 0, 5, (6, 8)), ('middle', 5, 5, (6, 7)), ('high', 10, 6, (7,))):
        for kind, stride in (('lsf', 1), ('pair', 2)):
            name = f'g_{kind}_16_{part}'
            books[name] = widths if stride == 1 else (7,)
            if first:
                put(name + '_start', number(first * stride))
            put(name + '_length', number(length * stride))
    # Mark the last vector of each low and middle stage. Index zero still gives a flat spectrum.
    for name, marks in (('g_lsf_16_low', (1, 2)), ('g_lsf_16_middle', (3, 4))):
        vectors = b''.join(bytes([mark] * 5).rjust(5 << width, b'\0') for width, mark in zip(books[name], marks))
        put(name + '_vectors', vectors)
        put(name + '_float_vectors', floats(vectors))
        put(name + '_gains', floats([1 / 1024] * 2))
    for name, widths in books.items():
        put(name + '_stages', number(len(widths)))
        put(name + '_sizes', b''.join(number(1 << w) for w in widths))
        put(name + '_widths', struct.pack(f'<{len(widths)}H', *widths))
    put('g_lsf_mixture_count', number(32))
    put('g_lsf_mixture_width', struct.pack('<H', 5))
