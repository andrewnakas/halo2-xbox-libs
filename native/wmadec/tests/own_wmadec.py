"""Read WMA frames in ASF packets. Check Fourier and cosine transforms on single tones."""
import math
import random
import struct

import sound_stream
from packet_stream import boundary, coded, compressed_seek, disk, overlap, ring, storage
from beside import block, number
from own_media import Reply, equal, floats, single
from sample_values import ASF

SPECTRUM, CALL, CONTINUE = 0xfffffffc, 0xfffffffe, 0xffffffff
SILENT_FRAMES = 5


def silence(program):
    """An uncoded WMA frame gives silent 16-bit PCM after the first frame primes the overlap."""
    # One, several and compressed payloads. Vary field widths and the correction prefix too.
    for seed, channels, rate, samples, request in ((5, 1, 8000, 512, 1488), (0, 2, 16000, 512, 1488), (3, 1, 22050, 1024, 1488),
                                                   (0, 2, 48000, 2048, 1488), (0, 2, 16000, 512, 511)):
        fields = sound_stream.Fields(correction=False, length=2, sequence=1, offset=2) if not seed else sound_stream.Fields()
        form = sound_stream.Format(2, channels, rate, rate // 4 * channels, sound_stream.EXPONENTS, samples // 4 * channels)
        count, preroll = 9, 319
        # With no superframe header each piece is one frame. All channel flags are zero.
        pieces = [bytes(form.superframe_size)] * count
        _, size, packets = sound_stream.packets(random.Random(seed), form, pieces, preroll, samples * 1000 / rate, fields)
        texts = ('Étude', 'A. Reed', '', 'A quiet room' * 4, 'G') if seed else ()
        duration = samples * count * 1000 // rate
        header = sound_stream.file_header(form, size, len(packets), duration, preroll, texts, ids=ASF)
        # Straddle frame boundaries. A stereo request one sample short of a frame needs the general writer.
        capacity = request * channels * 2
        remaining = (count - 1) * samples * channels * 2
        steps = remaining // capacity + 1
        message = block(header + b''.join(packets)) + struct.pack('<5I', SILENT_FRAMES, capacity, 0, 0, 0) + block(number(CONTINUE) * steps)
        reply = Reply(program, message)
        equal('open', reply.word(), 0)
        equal('PCM format', reply.block(), struct.pack('<HHIIHHH2x', 1, channels, rate, rate * channels * 2, channels * 2, 16, 0))
        equal('packet sizes', reply.block(), struct.pack('<4I', 3, 0, channels * 4096, 0))
        equal('stream description', reply.block(), struct.pack('<5I', 2, rate, channels, duration, form.byte_rate * 8))
        equal('get texts', reply.word(), 0)
        encoded = [(text + '\0').encode('utf-16-le') for text in texts] or [b''] * 5
        equal('text sizes', reply.block(), struct.pack('<5H', *map(len, encoded)))
        equal('UTF-16 text', reply.block(), b''.join(text[:64].ljust(64, b'\0') for text in encoded))
        for i in range(steps):
            equal('submit', reply.word(), 0)
            equal('time', reply.word(), 0)
        equal('packet count', reply.word(), len(packets))
        equal('packet size', reply.word(), size)
        equal('first packet', reply.word(), len(header))
        equal('last packet', reply.word(), len(header) + size * (len(packets) - 1))
        equal('samples per channel', reply.word(), (count - 1) * samples)
        for i in range(steps):
            written = min(capacity, remaining)
            equal(f'{rate} Hz packet {i} bytes', reply.word(), written)
            equal('status', reply.word(), 0)
            equal('silence', reply.block(), bytes(written).ljust(capacity, b'\xcd'))
            remaining -= written
        for field in ('references', 'files closed', 'signals'):
            equal(field, reply.word(), 0)
        reply.done()


def seeking(program):
    """Seeking returns the first timestamp of the containing packet, less preroll."""
    form = sound_stream.Format(2, 1, 8000, 2000, sound_stream.EXPONENTS, 128)
    # One 512-sample frame per packet gives 64 ms at 8 kHz.
    preroll, count = 723, 9
    _, size, packets = sound_stream.packets(random.Random(7), form, [bytes(128)] * count, preroll, 64, sound_stream.Fields(payload_length=1))
    equal('one frame per packet', len(packets), count)
    header = sound_stream.file_header(form, size, count, count * 64, preroll, ids=ASF)
    # Ask only for positions, leaving the output buffer empty.
    times = (0, 63, 64, 65, 320, 575, 576)
    reply = Reply(program, block(header + b''.join(packets)) + bytes(20) + block(b''.join(map(number, times))))
    equal('open', reply.word(), 0)
    for _ in range(3):
        reply.block()  # format, buffer sizes and description
    equal('texts', reply.word(), 0)
    reply.block()
    reply.block()
    for ms in times:
        equal('seek', reply.word(), 0)
        equal('submit', reply.word(), 0)
        equal(f'seek to {ms} ms', reply.word(), ms // 64 * 64)
    for _ in times:
        equal('bytes', reply.word(), 0)
        equal('status', reply.word(), 0)
        equal('buffer', reply.block(), b'')
    for field in ('references', 'files closed', 'signals'):
        equal(field, reply.word(), 0)
    reply.done()


def tones(program):
    """A complex sinusoid at bin k gives only bin k, with its amplitude multiplied by the sample count."""
    for name in ('fourier_transform', 'fourier_transform_sse'):
        for order, k, amplitude in ((6, 5, 0.25), (8, 173, 0.75), (10, 31, 0.5)):
            n = 1 << order
            data = [amplitude * f(math.tau * k * i / n) for i in range(n) for f in (math.cos, math.sin)]
            spectrum = [0.] * (2 * n)
            spectrum[2 * k] = amplitude * n
            reply = Reply(program, single(CALL, name, floats(data), order))
            equal(f'{name} bin {k}', struct.unpack(f'<{2*n}f', reply.block()), spectrum, n * 1e-6)
            reply.done()


def cosine(program):
    """One frequency line gives the corresponding cosine of the type IV discrete cosine transform."""
    for size in (64, 128, 256, 512, 1024, 2048):
        for line in (0, 17, size // 2, size - 2, size - 1):
            data = [0.] * size
            data[line] = 0.75
            reply = Reply(program, number(SPECTRUM) + block(floats(data)))
            equal('inverse transform', reply.word(), 0)
            equal('status', reply.word(), 0)
            expected = [0.75 * math.cos(math.pi / size * (i + 0.5) * (line + 0.5)) for i in range(size)]
            equal(f'{size} samples, line {line}', struct.unpack(f'<{size}f', reply.block()), expected, 1e-5)
            reply.done()


def timestamps(program):
    """ASF sends time in 100 ns ticks. Only whole milliseconds count."""
    for ticks in (0, 9999, 10000, 10001, 123456789, 1 << 32, (2 << 32) + 50000):
        message = number(CALL) + block(b'asf_time_to_ms\0') + number(ord('q')) + struct.pack('<Q', ticks) + number(0)
        reply = Reply(program, message)
        equal('milliseconds', reply.word(), ticks // 10000)
        reply.done()


CHECKS = boundary, coded, compressed_seek, disk, overlap, ring, storage, silence, seeking, tones, cosine, timestamps
