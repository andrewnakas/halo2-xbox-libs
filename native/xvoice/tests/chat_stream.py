"""An invented chat alphabet. Flat spectra have only a gain. No trained tables are needed."""
import math
import random
import struct

from beside import block, number
from own_media import Reply, equal, floats

# Seven gain bits and five voicing bits precede the pitch, low bit first.
PITCH_SHIFT = 12


def robots(program):
    """A robot has a fixed fundamental. Its pitch code spans 255 logarithmic steps from 50 to 1000 Hz."""
    for rate in (8000, 16000):
        samples = [int(5000 * math.sin(math.tau * 200 * i / rate)) for i in range(rate // 10)]
        for mask, frequency in ((0., 50), (0.5, 275), (1., 500)):
            message = struct.pack('<3I', 0, 1, rate == 8000) + block(floats([-1, -1, -1, mask]))
            reply = Reply(program, message + block(struct.pack(f'<{len(samples)}h', *samples)))
            equal('mask', reply.word(), 0)
            equal('robot', reply.block(), floats([1, 1, frequency, 0, 0]))
            equal('open', reply.word(), 0)
            equal('encode', reply.word(), 0)
            pitch = round(255 * math.log(frequency / 50, 20))
            equal('five 20 ms packets', reply.block(), (pitch << PITCH_SHIFT).to_bytes(8, 'little') * 5)
            reply.done()


def quiet_chat(program):
    """An all-zero angle vector gives the identity filter. Gains below -29 in log base two give sub-sample levels."""
    packets = ((1, 0), (32, 128), (63, 255))
    data = b''.join((gain | pitch << PITCH_SHIFT).to_bytes(8, 'little') for gain, pitch in packets)
    reply = Reply(program, number(1) + number(1) + block(data))
    equal('open', reply.word(), 0)
    equal('decode', reply.word(), 0)
    equal('PCM', reply.block(), bytes(320 * len(packets)))
    expected = [[-30 - (gain - 1) / 8, 1] + [0] * 23 for gain, _ in packets]
    equal('gain, filter and reflections', struct.unpack('<75f', reply.block()), sum(expected, []))
    reply.done()


def mail_packets(program):
    """Read a short recording, a full superframe and two consecutive superframes."""
    # Mode, then excitation. Seven pitch bits for a frame, or an eight-bit lag and five-bit change.
    # The window code uses a six-bit epoch and two 12-bit pulse codes. Extra pulses take six and four bits.
    noise = ('0' * 8 + '000001') * 2
    modes = ((0, '10', '0' * 8), (1, '10', '0' * 8), (1, '11', noise), (1, '00', '0' * 71),
             (1, '0110', '0' * 61), (1, '0111', '0' * 40 + '10000' + '0' * 32), (1, '0100', '0' * 87))
    for joint, code, excitation in modes:
        scales = (1, 2) if code == '10' else (1,)
        for scale in scales:
            frame_samples = 160
            flags = (5 << 15) | (5 if code.startswith('0') else 0) | (0x1000 if scale == 2 else 0)
            lengths = ''.join(f'{i // 3:03b}' for i in range(17))
            form = struct.pack('<II8H4xIH6xIIH2xI', 8000 * scale, 625 * scale, 1, 150, 10, 2, frame_samples, 3, 4, 1,
                               9600, 5, 1, 8400, 16, flags)
            form += int(lengths.ljust(64, '0'), 2).to_bytes(8, 'big')
            joint_width, single_width = (48, 24) if scale == 1 else (60, 34)
            body = '0' * joint_width if joint else ''
            frame = ('' if joint else '0' * single_width) + code + excitation
            full = 3 * frame_samples
            for count in (1, frame_samples - 1, frame_samples, frame_samples + 1, full - 1, full, 2 * full):
                # The next speech bit checks where the decoder puts the end of the first superframe.
                total = math.ceil(count / full)
                head = f'0000{joint}{total:06b}' + '0' * 11
                length = '0' if count >= full else f'1{count:012b}'
                speech = '1' + length + body + frame * 3 + '0'  # no padding
                data = int((head + speech * total).ljust(1200, '0'), 2).to_bytes(150, 'big')
                reply = Reply(program, number(3) + block(form) + number(count) + number(0) + block(data))
                equal('create', reply.word(), 0)
                equal('set up', reply.word(), 0)
                equal('speech', reply.word(), 0)
                equal('superframes', reply.word(), total)
                # Equally spaced spectral roots give the identity filter. Noise index zero begins at +1.
                level = 64 if code == '11' else 0
                expected = [level * (-1) ** i for i in range(count)]
                equal('mail samples', struct.unpack(f'<{count}h', reply.block()), expected, 1 if level else 0)
                reply.done()


def recording(program):
    """A full packet holds 240 ms. The packet number wraps after 16. A short last superframe carries its length."""
    for count, chunk, pitch in ((159, 40, 0), (480, 480, 0), (1920, 159, 0), (1920 * 17, 1920, 0), (1440, 160, 200),
                                (1440, 480, None), (1440, 480, 350), (1440, 480, 65), (1440, 480, 55)):
        # At 8 kHz the 200 Hz input repeats every 40 samples. The encoder has only zero gains in its input range.
        rng = random.Random(49)
        samples = [rng.randrange(-5000, 5001) if pitch is None else round(4000 * math.sin(math.tau * pitch * i / 8000)) for i in range(count)]
        data = struct.pack(f'<{count}h', *samples)
        reply = Reply(program, struct.pack('<6I', 2, 8000, 625, 5, chunk, 1) + block(data))
        equal('format', reply.word(), 0)
        equal('format size', len(reply.block()), 64)
        for step in ('create', 'setup', 'flush'):
            equal(step, reply.word(), 0)
        equal('bytes consumed', reply.word(), count * 2)
        packets = reply.block()
        number_of_packets = math.ceil(count / 1920)
        equal('packet bytes', len(packets), number_of_packets * 150)
        for i in range(number_of_packets):
            remaining = min(count - i * 1920, 1920)
            head = f'{i % 16:04b}1{math.ceil(remaining / 480):06b}' + '0' * 11 + '1'
            head += f'1{remaining:012b}' if remaining < 480 else '0'
            if pitch == 0:
                head += '0' * 48 + '10'  # joint spectrum and the first silence code
            size = math.ceil(len(head) / 8)
            bits = int.from_bytes(packets[150 * i:150 * i + size], 'big')
            equal('first speech bits', bits >> (8 * size - len(head)), int(head, 2))
        equal('reconstructed silence', reply.block(), bytes(count * 2))
        reply.done()
