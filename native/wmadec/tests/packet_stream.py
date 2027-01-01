"""Use WmaCreateInMemoryDecoderEx with invented bands and a two-bit alphabet."""
import math
import random
import struct

from beside import block, number
from own_media import Reply, equal
from sample_values import ASF
import sound_stream as asf


CONTINUE, RESTART, WORK = 0xffffffff, 0xfffffffe, 0xfffffffd
DISK, QUEUE, COUNT = 1, 2, 5


def recording(version=2, options=asf.EXPONENTS, rate=2000, seed=7, tone=False):
    short = options == asf.HEADERS
    form = asf.Format(version, 1, 8000, rate, options, 11 if short else 128)
    # The first bit marks a coded channel. Seven bits set gain. Zero padding selects the flat filter
    # or unchanged exponents, followed by the end symbol.
    gains = (14, 15, 31, 32, 39, 40, 44, 45, 60)
    pieces = []
    for i, gain in enumerate(gains):
        if options & asf.HEADERS:
            first = i << 4 | 2
        else:
            first = 0x80 | (gain - 1 if rate == 2000 else 0)  # keep low-rate dither below half a sample
        if options == (asf.HEADERS | asf.BLOCK_SIZES):
            # Two frames with two half-blocks each. One bit per size. The first block supplies the
            # filter, then each following half reuses it. Twelve carry bits for a 128-byte frame.
            header = f'{first:08b}' + '0' * 12
            coded = '1' + '10000000'
            own = coded + '1' + '0' * 37 + '00'
            reuse = coded + '0' + '00'
            pieces.append(asf.to_bytes(header + '11' + (own + reuse) * 2, 1024))
        elif short:
            # A 20-bit header and two frames with a 37-bit filter need 114 bits.
            # Use just one frame per 11-byte superframe, with 21 padding bits.
            pieces.append(asf.to_bytes(f'{i:04b}0001' + '0' * 12 + '10000000' + '0' * 39, 88))
        elif tone:
            # Gain 80 dB, four unchanged exponents, unit line (10), alternating sign and end (00).
            pieces.append(bytes([0x80 | 79, 0, 0x80 | ((i % 2) << 5)]) + bytes(125))
        elif rate == 500:
            # At half a bit per sample the upper two bands can carry noise. Give both a gain of 0 dB.
            pieces.append(asf.to_bytes('10000000' + '11' + '0010011' + '00', 1024))
        else:
            pieces.append(bytes([first]) + bytes(127))
    duration = len(pieces) * (128 if options & asf.HEADERS and not short else 64)
    _, size, packets = asf.packets(random.Random(seed), form, pieces, 723, duration // len(pieces))
    names = [('Artist', b'A'), ('Take', b'B')]
    header = asf.file_header(form, size, len(packets), duration, 723, names=names, ids=ASF)
    return header + b''.join(packets), size, len(packets), duration, version, rate


def start(program, file, way, capacity, steps, keep=0):
    data, size, count, duration, version, rate = file
    params = struct.pack('<5I', way, capacity, 8192, 0, keep)
    reply = Reply(program, block(data) + params + block(b''.join(map(number, steps))))
    equal('open recording', reply.word(), 0)
    equal('mono PCM', reply.block(), struct.pack('<HHIIHHH2x', 1, 1, 8000, 16000, 2, 16, 0))
    if way in (DISK, QUEUE):
        equal('restart on disk', reply.word(), 0)
    equal('input and output', reply.block(), struct.pack('<4I', 3, 0, 4096, 0))
    equal('description', struct.unpack('<5I', reply.block()), (version, 8000, 1, duration, rate * 8))
    equal('read texts', reply.word(), 0)
    equal('no standard texts', reply.block(), bytes(10))
    equal('empty fields', reply.block(), bytes(320))
    return reply


def finish(reply, closed=0, signals=0):
    equal('last reference', reply.word(), 0)
    equal('handles closed', reply.word(), closed)
    equal('events signaled', reply.word(), signals)
    reply.done()


def coded(program):
    """Only a first coded block with weights and no values trims two frames. Other starts trim one block."""
    cases = ((1, 1, 2000, 7), (2, 1, 2000, 5), (2, 0, 2000, 7),
             (2, 1, 500, 7), (2, 0, 500, 7), (2, asf.HEADERS, 2000, 7), (2, 1 | asf.HEADERS, 2000, 7),
             (2, asf.HEADERS | asf.BLOCK_SIZES, 2000, 7))
    for version, options, rate, seed in cases:
        file = recording(version, options, rate, seed)
        data, size, count, duration, _, _ = file
        capacity = 2 * 496
        samples = duration * 8 - (512 if options == (1 | asf.HEADERS) else 1024)
        remaining = samples * 2
        steps = [CONTINUE] * (1 + remaining // capacity)
        reply = start(program, file, COUNT, capacity, steps)
        for _ in steps:
            equal('submit', reply.word(), 0)
            equal('no seek', reply.word(), 0)
        equal('packet index', [reply.word() for _ in range(4)], [count, size, len(data) - count * size, len(data) - size])
        equal(f'v{version} flags {options} rate {rate} samples', reply.word(), samples)
        for _ in steps:
            written = min(capacity, remaining)
            equal('completed', reply.word(), written)
            equal('packet', reply.word(), 0)
            equal('silent PCM and unused space', reply.block(), bytes(written).ljust(capacity, b'\xcd'))
            remaining -= written
        finish(reply)


def storage(program):
    """Opening and releasing a file returns all the memory. Refusing object storage leaves no object."""
    for refusal in (0, 1):
        data = recording(rate=500)[0] + bytes(64)
        reply = Reply(program, number(0xfffffffd) + number(refusal) + block(data))
        equal('open', reply.word(), 0x8007000e if refusal else 0)
        equal('file object', reply.word(), 1 - refusal)
        if not refusal:
            equal('release', reply.word(), 0)
        equal('application blocks', reply.word(), 0)
        equal('heap blocks', reply.word(), 0)
        reply.done()


def disk(program):
    """A file reports its byte size. Two records fit in the queue. Draining it makes both available again."""
    for way, steps in ((DISK, [0, CONTINUE, RESTART]), (QUEUE, [CONTINUE] * 3), (QUEUE, [CONTINUE, CONTINUE, WORK, CONTINUE]),
                       (QUEUE, [WORK, CONTINUE, 0, CONTINUE])):
        for keep in (0, 1):
            file = recording()
            data, size, count, duration, _, _ = file
            reply = start(program, file, way, 256, steps, keep)
            for i, step in enumerate(steps):
                if step in (0, RESTART):
                    equal('seek or restart', reply.word(), 0)
                full = way == QUEUE and i == 2 and step == CONTINUE
                equal('submit', reply.word(), 0x8007000e if full else 0)
                equal('time', reply.word(), 0)
            status = 0 if way == QUEUE else 2
            equal('references and room', [reply.word() for _ in range(6)], [2, 1, 0, status, 0, 0])
            position = reply.word()
            equal('position inside file', int(0 <= position < len(data)), 1)
            equal('file size', [reply.word() for _ in range(4)], [0, 0, len(data), 0])
            for i in range(len(steps)):
                completed = way == DISK or WORK in steps and i < steps.index(WORK)
                equal('completed', reply.word(), 256 if completed else 0)
                # Only a request behind another one gets E_PENDING in this implementation.
                equal('status', reply.word(), 0x8000000a if not completed and i % 2 else 0)
                equal('samples', reply.block(), bytes(256))
            events = 0 if way == DISK else 4 if WORK in steps else 2
            finish(reply, events + 1 - keep, int(way == QUEUE) + 2 * (way == QUEUE and 0 in steps))


def compressed_seek(program):
    """A compressed first payload has no ordinary presentation timestamp. Seeking reports duration."""
    file = recording(seed=5)
    reply = start(program, file, COUNT, 0, [0])
    equal('seek', reply.word(), 0)
    equal('submit', reply.word(), 0)
    equal('duration', reply.word(), file[3])
    data, size, count = file[:3]
    equal('packet index', [reply.word() for _ in range(5)], [count, size, len(data) - count * size, len(data) - size, 0])
    equal('completed', reply.word(), 0)
    equal('status', reply.word(), 0)
    equal('buffer', reply.block(), b'')
    finish(reply)


def boundary(program):
    """At an overlap the original hands back only complete groups of 16. See SLIPS_OF_THE_ORIGINAL."""
    for samples in (495, 496, 511, 512, 513, 528):
        file = recording()
        capacity = 2 * samples
        reply = start(program, file, COUNT, capacity, [CONTINUE])
        equal('submit', reply.word(), 0)
        equal('time', reply.word(), 0)
        data, size, count = file[:3]
        written = samples // 16 * 16
        equal('packet index', [reply.word() for _ in range(4)], [count, size, len(data) - count * size, len(data) - size])
        equal('samples', reply.word(), written)
        equal('bytes used', reply.word(), written * 2)
        equal('status', reply.word(), 0)
        equal('untouched tail', reply.block(), bytes(written * 2).ljust(capacity, b'\xcd'))
        finish(reply)


def ring(program):
    """The spare copy of the first 32 bytes can keep a read contiguous across a turn."""
    data = bytes(range(64))
    reads = [(63, 1), (63, 2), (63, 33), (63, 34), (64, 64), (96, 32), (97, 32)]
    for spare in (0, 32):
        message = block(data) + struct.pack('<3I', 6, not spare, len(reads))
        reply = Reply(program, message + b''.join(struct.pack('<2I', *read) for read in reads))
        last = 0
        for at, size in reads:
            offset = at % 64
            if at + size > 128:
                expected = b''
            else:
                last = at
                end = offset + size
                expected = (data * 2)[offset:end if end <= 64 + spare else 64]
            equal('position', reply.word(), last)
            equal('contiguous data', reply.block(), expected)
        reply.done()


def overlap(program):
    """A unit line at 80 dB has amplitude 10,000. Add two sine-windowed inverse MDCT blocks with opposite signs."""
    file = recording(tone=True)
    data, size, count = file[:3]
    length = 512
    samples = length * 8
    reply = start(program, file, COUNT, samples * 2, [CONTINUE])
    equal('submit', reply.word(), 0)
    equal('time', reply.word(), 0)
    equal('packet index', [reply.word() for _ in range(4)], [count, size, len(data) - count * size, len(data) - size])
    equal('samples', reply.word(), samples)
    equal('bytes', reply.word(), samples * 2)
    equal('status', reply.word(), 0)
    wave = []
    for i in range(2 * length):
        phase = math.pi * (i + .5) / (2 * length)
        wave.append(-20000 / length * math.cos(phase + math.pi / 4) * math.sin(phase))
    one = [a - b for a, b in zip(wave, wave[length:])]
    expected = [round(sample * sign) for sign in (1, -1) * 4 for sample in one]
    # The decoder rounds the saved overlap to an integer before adding the next block.
    equal('line zero', struct.unpack(f'<{samples}h', reply.block()), expected, 1)
    finish(reply)
