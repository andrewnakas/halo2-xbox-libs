"""Check the player through frame, surface, sound and file requests with small hand-packed movies."""
import math
import struct

from beside import block, number
from film_stream import Bits, DOUBLED, GRAY, MOVED_CHANGED, MOVED_TRANSFORMED, ONE_COLOR, RAW, RUNS, SAME, TRANSFORMED, TWO_COLORS
from own_bink import (COPY, COPY_ALL, COPY_WHOLE, DECODE, HANDLE, HEIGHT, IN_MEMORY, NEXT, RGB, RGBA, RGBA4444, RGBA5551, WIDTH,
                      YUY2, Movie, Tone, close, decoded, picture, plane, play, reports)
from own_media import Reply, equal, floats


def solid(light=16):
    return bytes([light]) * 512, bytes([128]) * 128, bytes([128]) * 128, bytes(512)


def crops(program):
    """Black with zero opacity stays zero in RGB and retains studio black and neutral chroma in YUY2."""
    pixels = solid()
    film = Movie([(pixels, ONE_COLOR), (pixels, SAME)])
    for surface in (RGB, RGBA, RGBA4444, RGBA5551, 9, 10, 11, 12, YUY2):
        unit = 4 if surface in (RGB, RGBA) else 2
        black = b'\x10\x80' if surface == YUY2 else bytes(unit)
        for gray in (0, GRAY):
            for mode, wide, high in ((0, 1, 1), (1, 1, 2), (3, 2, 1), (4, 2, 2)):
                pitch, rows = unit * (WIDTH * wide + 4), HEIGHT * high
                # Odd starts and a short tail need the single-row and single-pixel converters.
                left = 2 if surface == YUY2 else 1
                part = (COPY, COPY_ALL | surface | gray, 0, 0, left * wide, high, 26 * wide, 13 * high)
                whole = (COPY_WHOLE, gray | surface)
                reply = play(program, film, [(DECODE,), part, whole, (NEXT,), (DECODE,), whole],
                             -pitch, IN_MEMORY | mode << 28, rows=rows)
                decoded(reply, pixels)
                for i in range(3):
                    if i == 2:
                        equal('next', reply.word(), 2)
                        reports(reply)
                        decoded(reply, pixels, True)
                    width, height = (26, 13) if i == 0 else (WIDTH, HEIGHT)
                    row = (black * (width * wide)).ljust(pitch, b'\xcd')
                    expected = (row * (height * high)).rjust(pitch * rows, b'\xcd')
                    equal('on time', reply.word(), 0)
                    equal(f'format {surface} gray {gray} scale {mode} copy {i}', reply.block(), expected)
                    reports(reply)
                close(reply)


def luma(kind, doubled):
    """Pack a plane of identical tiles. Motion is zero. The first transform term is the constant level."""
    bits = Bits(None)
    # Table one. Merge the eight pairs in order to groups of four, eight, then sixteen.
    bits.put(1, 4)
    bits.put(0, 1)
    bits.put(3, 2)
    bits.put(0, 8 * 4)
    bits.put(0, 22 * 4)
    count = 2 if doubled else 8

    def repeated(n, value):
        bits.put(n, 10)
        if n:
            bits.put(1, 1)
            bits.put(value, 4)

    repeated(4 if doubled else 8, DOUBLED if doubled else kind)
    repeated(count if doubled else 0, kind)
    colors = {RAW: list(range(64)), ONE_COLOR: [80], TWO_COLORS: [80, 96], RUNS: [20, 40, 60, 80]}.get(kind, [])
    bits.put(len(colors) * count, 10)
    if colors:
        bits.put(0, 1)
        for color in colors * count:
            bits.put(15 - (color >> 4), 4)
            bits.put(15 - (color & 15), 4)
    patterns = 8 * count if kind == TWO_COLORS else 0
    bits.put(patterns, 10)
    for _ in range(patterns):
        bits.put(0x55, 8)  # each odd column selects the second color
    for _ in range(2):
        repeated(count if kind in (MOVED_TRANSFORMED, MOVED_CHANGED) else 0, 0)
    for which in (TRANSFORMED, MOVED_TRANSFORMED):
        bits.put(count if kind == which else 0, 10)
        if kind == which:
            bits.put(80 if which == TRANSFORMED else 8, 11)  # positive difference includes a zero sign
            bits.put(0, 4)  # repeat DC
    repeated(4 * count if kind == RUNS else 0, 15)
    for _ in range(count):
        if kind == RUNS:
            bits.put(0, 4)
            bits.put(15, 4)  # four runs of sixteen
        if kind in (TRANSFORMED, MOVED_TRANSFORMED):
            # The fourth vertical cosine is number 28 in the scan. Open the second group,
            # set aside 24 through 27, split its tail into fours and put -2 in the first place.
            bits.put(3, 4)
            bits.put(0, 6)  # no term of magnitude four
            bits.put(0, 1)
            bits.put(127, 7)  # open, defer four, split and open
            bits.put(4, 3)  # present, low bit zero, negative
            bits.put(7, 3)  # defer 29 through 31
            bits.put(0, 7 + 15)  # remaining groups, then all remaining places
            bits.put(0, 4)  # our scale
        if kind == MOVED_CHANGED:
            bits.put(0, 7)  # one change
            bits.put(2, 3)  # +4
            bits.put(8, 4)  # first group of four, first pixel, positive
            bits.put(0, 2)
    if doubled:
        bits.put(0, 10)  # end of second types
        if colors or kind == TRANSFORMED:
            bits.put(0, 10)
        if patterns or kind == RUNS:
            bits.put(0, 10)
    return bits.words()


def tiles(program):
    """A doubled tile repeats each row and column. Motion changes the previous picture in place."""
    for kind in (RAW, ONE_COLOR, TWO_COLORS, RUNS, TRANSFORMED, MOVED_TRANSFORMED, MOVED_CHANGED):
        for doubled in ((False, True) if kind in (TRANSFORMED, RUNS) else (kind in (RAW, ONE_COLOR, TWO_COLORS),)):
            first = solid(32)
            film = Movie([(first, ONE_COLOR)] * 2)
            film.keys[1] = False
            alpha, y = plane(WIDTH, first[3], ONE_COLOR), luma(kind, doubled)
            film.frames[1] = number(len(alpha) + 4) + alpha + number(len(y) + 4) + y + plane(16, first[1], ONE_COLOR) * 2
            scale = 2 if doubled else 1
            tile = {RAW: range(64), ONE_COLOR: [80] * 64, TWO_COLORS: [80, 96] * 32, RUNS: [20 * (1 + i // 16) for i in range(64)],
                    TRANSFORMED: [80] * 64, MOVED_TRANSFORMED: [40] * 64, MOVED_CHANGED: [36] + [32] * 63}[kind]
            if kind in (TRANSFORMED, MOVED_TRANSFORMED):
                # sqrt(2) cos(4 pi (row + 1/2) / 8) gives 1, -1, -1, 1 twice.
                tile = [value - 2 * (1, -1, -1, 1)[i // 8 % 4] for i, value in enumerate(tile)]
            light = bytes(tile[(row // scale % 8) * 8 + col // scale % 8] for row in range(HEIGHT) for col in range(WIDTH))
            reply = play(program, film, [(DECODE,), (NEXT,), (DECODE,)])
            decoded(reply, first)
            equal('next', reply.word(), 2)
            reports(reply)
            decoded(reply, (light, *first[1:]))
            close(reply)


def stereo(program):
    """Opposite cosine coefficients give opposite samples in the left and right channels."""
    pixels = picture(RAW)
    for rate, size in ((16000, 512), (24000, 1024), (48000, 2048)):
        film = Movie([(pixels, RAW)], Tone(4096, True, channels=2, rate=rate))
        reply = play(program, film, [(DECODE,), (8, 0, 6), (8, 1, 6)])
        samples = size * 15 // 16
        pcm = struct.unpack(f'<{2 * samples}h', decoded(reply, pixels))
        expected = [round(8192 / math.sqrt(size) * math.cos(math.pi * 10 * (i + .5) / size)) for i in range(samples)]
        equal('left', pcm[::2], expected, 1)
        equal('right', pcm[1::2], [-x for x in expected], 1)
        log = []
        reports(reply, log)
        bins = (0, 1, 4, 5, 10, 11)
        volumes = (32768, 32768, 12288, 12288, 4096, 0)
        equal('track zero', log, [(12, 6, b, v) for b, v in zip(bins, volumes)])
        log.clear()
        reports(reply, log)
        equal('no track one', log, [])
        close(reply)


def signed_colors(program):
    """Version h gives a signed distance from 128. Brightness has no size prefix."""
    film = Movie([(solid(), ONE_COLOR)])
    film.version = 'h'
    alpha = plane(WIDTH, bytes([127]) * 512, ONE_COLOR)
    y = plane(WIDTH, bytes([128 + 112]) * 512, ONE_COLOR)
    film.frames[0] = number(4 + len(alpha)) + alpha + y + plane(16, bytes(128), ONE_COLOR) * 2
    reply = play(program, film, [(DECODE,), (COPY_WHOLE, COPY_ALL | RGBA)], flags=IN_MEMORY | 0x10000)
    decoded(reply, (*solid()[:3], bytes([255]) * 512))
    equal('copy', reply.word(), 0)
    equal('opaque black', reply.block(), b'\0\0\0\xff' * 512)
    reports(reply)
    close(reply)


def helpers(program):
    """The reader fills one second rounded to 16 KiB. Only the sound feeder runs below normal priority."""
    film = Movie([(picture(RAW), RAW)] * 80, Tone(0))
    ring = math.ceil(25 * len(film.frames[0]) / 16384) * 16384
    log = []
    steps = [(18,), (10, 0, 1), (10, 1, 4), (NEXT,), (18,), (13, 0), (19,)]
    reply = play(program, film, steps, flags=0x200000, settings=(0, 1, 0, 1, 1), requests=log)
    equal('retry with write sharing', [share for call, _, share, _ in log if call == 15], [1, 3])
    threads = [thread for call, thread, _, _ in log if call == 0]
    equal('two workers', len(threads), 2)
    equal('priority', [(thread, level) for call, thread, level, _ in log if call == 1], [(threads[0], 0xffffffff)])
    equal('read ahead capacity', reply.word(), ring)
    start = reply.word()
    reports(reply)
    for rate, rounds, used in ((13, 1, 0), (5, 4, ring)):
        equal('bytes and high water mark', [reply.word(), reply.word()], [used, used])
        log.clear()
        reports(reply, log)
        waits = [ms for call, _, ms, _ in log if call == 7 and 0 < ms < 0xffffffff]
        equal('period through final wait', waits, [1000 // rate] * (rounds + 1))
    equal('next', reply.word(), 2)
    reports(reply)
    equal('same capacity', reply.word(), ring)
    equal('buffered read, one clock tick', reply.word() - start, 1)
    reports(reply)
    log.clear()
    reports(reply, log)
    equal('stop both helpers', sum(call == 6 for call, *_ in log), 2)
    equal('allocations after close', reply.word(), 0)
    reports(reply)
    close(reply)
    close(play(program, film, [], settings=(0, 0, 2), opens=False))

    # Seed one makes the reader busy on the first try. Yield, retry and show the first frame.
    log.clear()
    reply = play(program, film, [(DECODE,)], flags=HANDLE, settings=(0, 0, 0, 0, 0, 1), requests=log)
    equal('yield to reader', (9, 0, 0, 0) in log, True)
    decoded(reply, picture(RAW))
    close(reply)


def shared_workers(program):
    """Two movies use the same two workers. Losing one track's supply restarts sound. Closing one keeps both workers."""
    pixels = picture(RAW)
    film = Movie([(pixels, RAW)] * 80, Tone(0))
    steps = [(11, 0, 0), (NEXT,), (9,), (NEXT,), (13, 1), (DECODE,)]
    reply = play(program, film, steps, flags=0x200000, settings=(0, 0, 0, 0, 1))
    equal('second movie', reply.word(), 1)
    log = []
    reports(reply, log)
    equal('reuse threads', sum(row[0] == 0 for row in log), 0)
    equal('next', reply.word(), 2)
    reports(reply)
    reports(reply)
    equal('recover', reply.word(), 3)
    log.clear()
    reports(reply, log)
    equal('restart sound', [row[1] for row in log if row[0] == 14], [0, 1])
    reports(reply)
    decoded(reply, pixels)
    close(reply)


def real_transform(program):
    """In the public real FFT, an impulse at zero has unit real terms, including DC and Nyquist."""
    for length in (4, 8, 16, 32, 64):
        impulse = [1] + [0] * (length - 1)
        spectrum = [1, 1] + [1, 0] * (length // 2 - 1)
        for sign, data, expected in ((1, impulse, spectrum), (-1, spectrum, [length // 2] + impulse[1:])):
            reply = Reply(program, number(0) + number(sign & 0xffffffff) + block(floats(data)))
            equal('real transform', struct.unpack(f'<{length}f', reply.block()), expected)
            reply.done()


CHECKS = tiles, crops, stereo, signed_colors, helpers, shared_workers, real_transform
