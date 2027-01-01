"""Check the voice codec calls with invented tables and hand-packed frames."""
import math
import struct

from chat_stream import mail_packets, quiet_chat, recording, robots
from beside import block, number
from own_answers import answer
from own_media import Reply, equal, floats, single

CALL = 5
BAD_ARGUMENT = 0x80070057


def formats(program):
    """At 8 kHz a 20 ms frame holds 160 samples. Mail packs twelve frames at 625 bytes per second."""
    for packets, samples in enumerate((0, 1, 159, 160, 161, 1920, 1921)):
        reply = Reply(program, struct.pack('<3I', 9, packets, samples))
        valid = 1 <= packets <= 5
        equal(f'{packets} packets', reply.word(), 0 if valid else BAD_ARGUMENT)
        if valid:
            packet_samples = 12 * 160
            equal('mail format', [reply.word() for _ in range(6)], [160, 3, 4, 625 * packet_samples // 8000, packets, 5 * packet_samples])
            # The two music option flags, a four-bit packet count and filter shape 1 for each part.
            equal('filter by part and buffer size', reply.word(), 0x180000 | packets << 15 | 1 << 2 | 3)
            equal('check format', reply.word(), 0)
            equal('bits rounded up', reply.word(), math.ceil(samples * 5000 / 8000))
        reply.done()


def packet_bits(program):
    """Speech fields start at the high bit and can cross byte boundaries."""
    data = bytes.fromhex('b6 39 5a 81 f3 7e')
    bits = ''.join(f'{byte:08b}' for byte in data)
    for offset in range(8):
        for width in (1, 7, 8, 9, 16, 23, 30):
            value = int(bits[offset:offset + width], 2)
            read = single(CALL, 'bits_get', data, offset, width)
            write = single(CALL, 'bits_put', b'\xff' * len(data), offset, value, width)
            field = '1' * offset + bits[offset:offset + width]
            size = math.ceil(len(field) / 8)
            expected = int(field.ljust(size * 8, '0'), 2).to_bytes(size, 'big')
            equal(f'{width} bits at {offset}', answer(program, read + write),
                  number(value) + block(data) + block(expected.ljust(len(data), b'\xff')))


def chat_frames(program):
    """A chat frame ends after eight bytes, including when the packet wraps around the ring."""
    data = bytes(range(24))
    for start in (0, 4, 16, 19, 23):
        for available in (0, 7, 8, 9):
            end = (start + available) % len(data)
            message = single(CALL, 'ring_find_frame_end', data, start, end, len(data), 1, 0)
            expected = 0xffff if available < 8 else (start + 8) % len(data)
            equal(f'{available} bytes from {start}', answer(program, message), number(expected) + block(data))


def chat_fields(program):
    """Check both directions against a frame with nonzero angle codes. The next byte stays free."""
    values = (53, 11, 215, 25, 13, 22, 5, 17, 3, 14, 1, 23, 0, 19, 0, 0, 1)
    starts = (0, 7, 12, 20, 25, 29, 34, 37, 42, 44, 49, 50, 55, 56, 61, 62, 63)
    packet = sum(v << start for v, start in zip(values, starts)).to_bytes(9, 'little')
    codes = struct.pack('<17I', *values)
    end = block(b'\x08\0') + block(b'\0')
    write = single(CALL, 'frame_codes_pack', codes, bytes(9), bytes(2), bytes(1), 9, 1)
    read = single(CALL, 'frame_codes_unpack', bytes(68), packet, bytes(2), bytes(1), 9, bytes(2))
    equal('packed fields', answer(program, write), block(codes) + block(packet) + end)
    equal('unpacked fields', answer(program, read), block(codes) + block(packet) + end + block(b'\x01\0'))


def mode_codes(program):
    """Each group of three modes adds 01 to the front of the codes."""
    lengths = b''.join(struct.pack('<HH', i, i // 3) for i in range(17))
    reply = Reply(program, single(CALL, 'encoder_make_mode_codes', bytes(18 * 8), lengths, 8000))
    equal('mode setup', reply.word(), 0)
    rows = reply.block()
    for i in range(17):
        code = '01' * (i // 3) + ('10', '11', '00')[i % 3]
        equal(f'mode {i} width and code', struct.unpack_from('<HH', rows, i * 8 + 4), (len(code), int(code, 2)))
    equal('lengths', reply.block(), lengths)
    reply.done()


def spectral_stages(program):
    """The last entries add 3/1024 to the low frequencies and 7/1024 to the middle ones."""
    delta = [3] * 5 + [7] * 5 + [0] * 6
    target = floats([i / 34 + change / 1024 for i, change in enumerate(delta, 1)])
    reply = Reply(program, single(CALL, 'quantize_one_spectrum', target, bytes(20), bytes(20)))
    equal('quantize', reply.word(), 0)
    equal('input frequencies', reply.block(), target)
    equal('index widths', struct.unpack('<10H', reply.block()), (6, 8, 6, 7, 7, 0, 0, 0, 0, 0))
    equal('indices', struct.unpack('<10H', reply.block()), (63, 255, 63, 127, 0, 0, 0, 0, 0, 0))
    reply.done()

    # Select the last vector in stage one, then in stage two. The high frequencies stay at their mean.
    for low, middle, bits in ((1, 3, '111111 00000000 111111 0000000'), (2, 4, '000000 11111111 000000 1111111')):
        data = int(bits.replace(' ', '').ljust(40, '0'), 2).to_bytes(5, 'big')
        read = single(CALL, 'lsf_read_16', data, number(0), bytes(64))
        offsets = floats([low / 1024] * 5 + [middle / 1024] * 5 + [0] * 6)
        equal('spectral position and offsets', answer(program, read), number(0) + block(data) + block(number(34)) + block(offsets))


def samples(program):
    """PCM conversion clips to signed 16 bits and truncates fractional samples toward zero."""
    source = [-40000., -32768., -32767.75, -1.5, -0.5, 0., 0.5, 1.5, 32766.75, 32767., 40000.]
    pcm = [min(32767, max(-32768, int(x))) for x in source]
    message = single(CALL, 'samples_to_short', floats(source), b'\xcd\xcd' * len(source), len(source))
    equal('PCM', answer(program, message), block(floats(source)) + block(struct.pack(f'<{len(pcm)}h', *pcm)))


def tones(program):
    """A real sine has one imaginary peak in its lower half spectrum. Its inverse has the original level."""
    for order, k, level in ((6, 3, 0.5), (7, 11, 0.75), (7, 32, 0.25), (8, 79, 1.), (9, 15, 0.), (9, 153, 0.5)):
        n = 1 << order
        wave = [level * math.sin(math.tau * k * i / n) for i in range(n)]
        bins = [0.] * (n + 2)
        bins[2 * k + 1] = -level * n / 2
        for name in ('fft_forward', 'fourier_transform_real'):
            reply = Reply(program, single(CALL, name, floats(wave + [0., 0.]), order))
            if name == 'fourier_transform_real':
                equal(name, reply.word(), 0)
            equal(f'{name} bin {k}', struct.unpack(f'<{n+2}f', reply.block()), bins, n * 1e-6)
            reply.done()
        if n == 128:
            reply = Reply(program, single(CALL, 'fourier_inverse_real', floats(bins), order))
            equal('inverse', reply.word(), 0)
            equal('wave', struct.unpack(f'<{n+2}f', reply.block())[:n], wave, 1e-6)
            reply.done()


def bit_copies(program):
    """Moving a field preserves its bits and the prefix already in the destination."""
    data = bytes.fromhex('cd 56 89 b4 23 1f')
    for source in (0, 1, 5, 7):
        for target in (0, 3, 6):
            count = 24 - target
            message = single(CALL, 'bits_move', data, source, b'\xff' * 3, target, count)
            bits = f'{int.from_bytes(data, "big"):048b}'
            expected = int('1' * target + bits[source:source + count], 2).to_bytes(3, 'big')
            equal(f'copy bit {source} to {target}', answer(program, message), block(data) + block(expected))


def centered(program):
    """A unit impulse at time zero gives 1 at every frequency, even when the input is shorter than the transform."""
    for count in (31, 64):
        impulse = [0.] * count
        impulse[count // 2] = 1.
        message = single(CALL, 'fft_centered', floats(impulse), count, bytes(66 * 4), 6)
        reply = Reply(program, message)
        equal('input', reply.block(), floats(impulse))
        equal('impulse spectrum', struct.unpack('<66f', reply.block()), [1., 0.] * 33, 1e-6)
        reply.done()


def harmonics(program):
    """Voiced harmonics keep their own frequency. Unvoiced energy spreads across the neighboring bins."""
    for voiced in (0, 2, 4):
        def split(values):
            return floats([x for i, value in enumerate(values) for x in ([0, 0, value] if i < voiced else [value] * 3)])
        levels, phases = [1, 3, 5, 7], [2, 4, 6, 8]
        message = single(CALL, 'harmonics_split', floats(levels + [9] * 8), floats(phases + [9] * 8), 4, 12, 3, voiced)
        equal('three bins per harmonic', answer(program, message), block(split(levels)) + block(split(phases)))


def fades(program):
    """A linear fade between constant signals advances by the same amount at each sample."""
    for size in (8, 9, 12):
        a, b = floats([2] * size), floats([10] * size)
        message = single(CALL, 'overlap_add', a, b, 4, size, floats([1] * size))
        expected = [3] * ((size - 3) // 2) + [3, 5, 7, 9] + [11] * ((size - 4) // 2)
        equal('overlap', answer(program, message), block(a) + block(b) + block(floats(expected)))
    old = [i / 32 for i in range(1, 11)]
    new = [x + 1 / 64 for x in old]
    for weight in (0., 0.25, 0.5, 1.):
        message = single(CALL, 'lsf_interpolate', bytes(40), floats(old), floats(new), weight, 10)
        expected = floats([x + weight / 64 for x in old])
        equal('filter interpolation', answer(program, message), block(expected) + block(floats(old)) + block(floats(new)))


def pitch_shift(program):
    """Silence cancels a pitch shift. Correction stops when the shift falls to the chosen limit."""
    limits = struct.pack('<16x3H6x', 12, 2, 6)  # maximum shift, stop and start thresholds in samples
    for kind, shift, direction, after in ((0, 8, -1, 0), (1, -8, 1, 0), (2, -2, 1, 0), (2, -3, 1, 1),
                                          (2, 2, -1, 0), (2, 3, -1, -1), (2, 7, 0, -1), (2, -7, 0, 1)):
        args = [floats([40]), floats([shift]), struct.pack('<h', direction), struct.pack('<h', 3)]
        message = single(CALL, 'warp_update_shift', kind, 0.75, *args, 20, 90, limits)
        expected = [floats([40]), floats([shift if kind == 2 else 0]), struct.pack('<h', after), struct.pack('<h', 3 if kind == 2 else 0)]
        equal('pitch correction', answer(program, message), b''.join(map(block, [*expected, limits])))


def short_chat(program):
    """A decoder waits for all eight bytes. Neither the read position nor the write position moves."""
    for available in range(8):
        message = struct.pack('<11I', 7, 2, 0, 0, 1, 1, 9, 6, 0, (6 + available) % 9, 0)
        equal('short frame', answer(program, message), struct.pack('<4I', 6155, 6 << 16 | (6 + available) % 9, 0, 0))


def pitch(program):
    """With a unit impulse response, a delayed pulse matches at its exact lag and accounts for all its energy."""
    count, low, high = 80, 24, 48
    for lag in (low, 35, high):
        source = [0.] * (count + high)
        source[high - lag + 16] = 1.
        target = [0.] * count
        target[16] = 3.
        message = struct.pack('<9I', 4, 160, 8000, 3200, 0, count, low, high, 1)
        message += block(floats(target)) + block(floats(source)) + block(floats([1] + [0] * (count - 1)))
        reply = Reply(program, message + block(number(0) + number(513)))
        equal('chat info', reply.word(), 0)
        info = reply.block()
        equal('Hz, bits, samples per frame', struct.unpack_from('<3H', info, 44), (8000, 16, 160))
        equal('bits per second and frame', struct.unpack_from('<2I', info, 56), (3200, 64))
        equal('20 ms of chat', reply.word(), 64)
        equal('lag', reply.block(), floats([lag]))
        equal('energy', reply.block(), floats([9]))
        equal('correlation', reply.block(), floats(target))
        # Codes 0 and 513 put pulses at the same two places and differ in the first sign.
        for first in (1, -1):
            equal('pulse pair', reply.block(), floats([first, 1] + [0] * (count - 2)))
        reply.done()


def levels(program):
    """Flat spectra interpolate uniformly. Only the unvoiced harmonics get the added gain."""
    now, old = floats([8] * 65), floats([4] * 65)
    message = single(CALL, 'harmonics_get_levels', 2., 7., bytes(16), bytes(16), 4, 2, now, old, now, old, 0.25)
    expected = [floats([5, 5, 7, 7]), floats([5] * 4), now, old, now, old]
    equal('harmonic levels', answer(program, message), b''.join(map(block, expected)))


def pulses(program):
    """A pair of speech pulses shares one sign bit. Ascending positions mean opposite signs."""
    for size in (4, 8, 16):
        for sign in (-1, 1):
            for same in (False, True):
                # Write a positive sign as 1 above two base-size digits. Choose positions 1 and 3.
                high, low = (3, 1) if same else (1, 3)
                code = (sign > 0) * size ** 2 + high * size + low
                positions = struct.pack('<2h', 1, 3)
                signs = struct.pack('<2h', sign, sign if same else -sign)
                write = single(CALL, 'pulse_to_code', positions, signs, size, 2, bytes(2))
                equal('pulse code', answer(program, write), number(0) + block(positions) + block(signs) + block(struct.pack('<h', code)))
                read = single(CALL, 'pulse_from_code', code, size, 2, bytes(4), bytes(4))
                equal('positions and signs', answer(program, read), block(struct.pack('<2h', high, low)) + block(signs))


def peaks(program):
    """The largest signed sample wins. A tie goes to its last occurrence."""
    for values in ((-4, -2, -3), (5, 0, 4, 5, 1), (0, 0, 0)):
        at = max(range(len(values)), key=lambda i: (values[i], i))
        data = floats(values)
        read = single(CALL, 'float_max_allow_empty', data, len(values), bytes(2))
        equal('peak and index', answer(program, read), block(floats([values[at]])) + block(data) + block(struct.pack('<h', at)))


def mail_buffers(program):
    """One packet and five packets of lookahead need 11,520 samples. No earlier call can output a packet."""
    for count in (1, 159, 160, 1919, 1920, 11519):
        reply = Reply(program, number(10) + number(count))
        for step in ('format', 'encoder', 'setup', 'collect'):
            equal(step, reply.word(), 0)
        equal('bytes used', reply.word(), count * 2)
        equal('packet bytes', reply.word(), 0)
        equal('decoder', reply.word(), 0)
        equal('init', reply.word(), 0)
        for _ in range(2):
            equal('no superframes', reply.word(), 4)
            equal('packet consumed', reply.word(), 150)
            equal('no samples', reply.word(), 0)
        equal('nothing to flush', reply.word(), 4)
        for field in ('reset', 'blocks kept', 'unmatched frees'):
            equal(field, reply.word(), 0)
        equal('chat decoder', reply.word(), 0)
        equal('twelve noise coefficients', reply.word(), 12 * 4)
        reply.done()


def no_memory(program):
    """Refuse the first allocation for each codec. There is no object to release."""
    for codec, error in enumerate((6000, 6000, 0x8007000e, 0x8007000e)):
        equal('no codec', answer(program, struct.pack('<3I', 6, codec, 1)), number(error) + bytes(16))


def chat_arguments(program):
    """A codec rejects invalid ring positions without moving either cursor."""
    for operation in range(3):
        for size, read, bit, write, end, error in ((9, 9, 0, 0, 0, 6145), (9, 0, 0, 9, 0, 6150),
                                                   (9, 8, 8, 1, 7, 6135), (9, 1, 7, 8, 8, 6140)):
            message = struct.pack('<11I', 7, operation, 0, 0, 1, 1, size, read, bit, write, end)
            equal('ring position', answer(program, message), struct.pack('<4I', error, read << 16 | write, 0, 0))
        # Both deletion calls report "not a decoder" for a handle of the other kind. See SLIPS_OF_THE_ORIGINAL.
        message = struct.pack('<11I', 7, operation, 1, 0, 1, 1, 9, 0, 0, 0, 0)
        error = 6115 if operation == 2 else 6110
        equal('other codec', answer(program, message), struct.pack('<4I', error, 0, 6115, 6115))
        if operation != 2:
            message = struct.pack('<11I', 7, operation, 0, 2, 1, 1, 9, 0, 0, 0, 0)
            equal('invalid effect', answer(program, message), number(6602) + bytes(12))


CHECKS = (recording, mail_packets, no_memory, mail_buffers, chat_arguments, robots, quiet_chat, formats, packet_bits, bit_copies, chat_frames, short_chat,
          chat_fields, mode_codes, spectral_stages, samples, tones, centered, harmonics, levels, fades, pitch_shift, pitch, pulses, peaks)
