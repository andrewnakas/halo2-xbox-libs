"""Pack chosen pixels and spectra into short Bink movies. Check the planes before checking the display."""
import math
import random
import struct

from beside import block, number
from film_stream import ALPHA, ONE_COLOR, RAW, SAME, TWO_COLORS, Bits, Film, Track
from own_media import Reply, equal

WIDTH, HEIGHT = 32, 16
HANDLE, IN_MEMORY, WIDE, COPY_ALL = 0x800000, 0x4000000, 0x30000000, 0x80000000
DECODE, COPY, NEXT, WAIT, COPY_WHOLE, PAUSE, SOUND, BINS, WORK, UNTIL_DUE = 0, 1, 2, 3, 4, 5, 6, 7, 14, 15
RGB, RGBA, RGBA4444, RGBA5551, YUY2 = 3, 5, 7, 8, 13


def plane(width, pixels, kind):
    """Put a whole plane's lists before its first row. The invented alphabet encodes n as 15 - n."""
    bits = Bits(None)
    bits.put(0, 23 * 4)  # All seven lists use alphabet zero, including the 16 high halves for colors.
    colors, patterns = [], []
    for y in range(0, len(pixels) // width, 8):
        for x in range(0, width, 8):
            tile = [pixels[(y + j) * width + x + i] for j in range(8) for i in range(8)]
            if kind == RAW:
                colors.extend(tile)
            elif kind == ONE_COLOR:
                colors.append(tile[0])
            elif kind == TWO_COLORS:
                low, high = sorted(set(tile))
                colors.extend((low, high))
                patterns.extend(sum((tile[j + i] == high) << i for i in range(8)) for j in range(0, 64, 8))
    bits.put(len(pixels) // 64, 10)
    bits.put(1, 1)
    bits.put(kind, 4)
    bits.put(0, 9 if width == 8 else 10)  # no doubled blocks
    bits.put(len(colors), 10)
    if colors:
        bits.put(0, 1)
        for color in colors:
            bits.put(15 - (color >> 4), 4)
            bits.put(15 - (color & 15), 4)
    bits.put(len(patterns), 10)
    for row in patterns:
        bits.put(255 - row, 8)
    bits.put(0, 5 * 10)  # motion, transform values and run lengths
    return bits.words()


class Movie(Film):
    """Use Film.packed for the container. Each frame supplies Y, V, U, alpha and a block type."""

    def __init__(self, frames, track=None):
        self.version, self.rate, self.flags = 'i', (25, 1), ALPHA
        self.width, self.height = WIDTH, HEIGHT
        self.tracks = [track] if track else []
        self.frames, self.keys = [], []
        for (y, v, u, alpha), kind in frames:
            data = track.frame(1) if track else b''
            for pixels in (alpha, y):
                packed = plane(WIDTH, pixels, kind)
                data += number(4 + len(packed)) + packed
            self.frames.append(data + plane(WIDTH // 2, v, kind) + plane(WIDTH // 2, u, kind))
            self.keys.append(kind != SAME)


def picture(kind):
    """A ramp, flat tiles or a two-color pattern with different chroma and alpha."""
    def draw(width, seed):
        def pixel(x, y):
            if kind == ONE_COLOR:
                return (seed + 48 * (x // 8) + 79 * (y // 8)) % 220 + 16
            if kind == TWO_COLORS:
                return seed + 63 * ((x + 3 * y) % 5 < 2)
            return (seed + 5 * x + 11 * y) % 220 + 16
        return bytes(pixel(x, y) for y in range(width // 2) for x in range(width))
    return draw(WIDTH, 16), draw(WIDTH // 2, 97), draw(WIDTH // 2, 75), draw(WIDTH, 138)


def play(program, film, steps, pitch=WIDTH * 4, flags=IN_MEMORY, room=32768, rows=HEIGHT, settings=(), opens=True, requests=None):
    """Open a movie and read the first sound and system reports. Each player step has the same two reports."""
    commands = b''.join(struct.pack('<8I', *step, *([0] * (8 - len(step)))) for step in steps)
    header = struct.pack('<6I', 1000, 17, room, pitch & 0xffffffff, rows, flags | ALPHA)
    message = header + block(struct.pack('<8I', *settings, *([0] * (8 - len(settings))))) + block(film.packed()) + block(commands)
    reply = Reply(program, message)
    equal('open movie', reply.word(), int(opens))
    reports(reply, requests)
    return reply


def reports(reply, requests=None):
    sound = reply.block()
    log = reply.block()
    if requests is not None:
        requests.extend(struct.iter_unpack('<4I', log))
    return sound


def decoded(reply, planes, same=False):
    equal('decode', reply.word(), 0)
    equal('unchanged tiles', reply.word(), 2 if same else 0)
    equal('Y, V and U', reply.block(), b''.join(planes[:3]))
    equal('alpha', reply.block(), planes[3])
    equal('change mask', reply.block(), bytes([0 if same else 1]) * 2)
    return reports(reply)


def close(reply):
    reports(reply)
    reply.done()


def pictures(program):
    """Raw, solid and two-color tiles reproduce every pixel. A repeat preserves all planes and clears the mask."""
    for kind in (RAW, ONE_COLOR, TWO_COLORS):
        pixels = picture(kind)
        film = Movie([(pixels, kind), (pixels, SAME)])
        reply = play(program, film, [(DECODE,), (NEXT,), (DECODE,), (NEXT,)])
        for frame in (1, 2):
            equal('silent movie', decoded(reply, pixels, frame == 2), b'')
            equal('next frame', reply.word(), 3 - frame)
            reports(reply)
        close(reply)


def colors(program):
    """BT.601 studio range maps Y, Cb and Cr to RGB. A 2 by 2 square shares its chroma."""
    pixels = picture(RAW)
    y, v, u, alpha = pixels
    film = Movie([(pixels, RAW)])
    expected = bytearray()
    for i, light in enumerate(y):
        j = i // WIDTH // 2 * (WIDTH // 2) + i % WIDTH // 2
        cb, cr = u[j] - 128, v[j] - 128
        level = (light - 16) * 255 / 219
        for color in (level + 2.017 * cb, level - 0.392 * cb - 0.813 * cr, level + 1.596 * cr):
            expected.append(min(255, max(0, round(color))))
    for surface, scale in ((RGBA, 1), (RGB, 2)):
        flags = IN_MEMORY | (WIDE if scale == 2 else 0)
        reply = play(program, film, [(DECODE,), (COPY_WHOLE, COPY_ALL | surface)], WIDTH * scale * 4, flags)
        decoded(reply, pixels)
        equal('copy', reply.word(), 0)
        data = reply.block()
        equal('alpha', data[3::4], alpha if surface == RGBA else bytes(len(y) * scale))
        # Integer converters round the luma and two chroma contributions separately.
        rgb = bytes(b for i, b in enumerate(data) if i % 4 != 3)
        equal('BGR', rgb, b''.join(expected[i:i+3] * scale for i in range(0, len(expected), 3)), 3)
        reports(reply)
        close(reply)


def timing(program):
    """Three successive frame deadlines at 25 frames per second are 40 milliseconds apart."""
    pixels = picture(ONE_COLOR)
    film = Movie([(pixels, ONE_COLOR)] * 3)
    reply = play(program, film, [(WORK, 50000), (DECODE,), (WAIT,), (NEXT,), (UNTIL_DUE,)] + [(DECODE,), (NEXT,), (UNTIL_DUE,)] * 2)
    reports(reply)
    times = []
    for frame in (2, 3, 1):
        decoded(reply, pixels)
        if frame == 2:
            equal('second frame still early', reply.word(), 1)
            reports(reply)
        equal('frame', reply.word(), frame)
        reports(reply)
        reply.word()  # polls
        times.append(reply.word())
        equal('audio interruptions', reply.word(), 0)
        reports(reply)
    equal('deadlines in ms', [t - times[0] for t in times], [0, 40, 80])
    close(reply)


def surfaces(program):
    """YUY2 interleaves Y0, U, Y1, V. A double-width copy repeats each pixel with its own chroma."""
    pixels = picture(RAW)
    film = Movie([(pixels, RAW)])
    y, v, u, _ = pixels
    for scale in (1, 2):
        pitch = WIDTH * scale * 2 + 16
        reply = play(program, film, [(DECODE,), (COPY_WHOLE, COPY_ALL | YUY2)], pitch, IN_MEMORY | (WIDE if scale == 2 else 0))
        decoded(reply, pixels)
        equal('copy', reply.word(), 0)
        expected = bytearray()
        for row in range(HEIGHT):
            for x in range(0, WIDTH, 2):
                i, j = row * WIDTH + x, (row // 2) * (WIDTH // 2) + x // 2
                if scale == 1:
                    expected.extend((y[i], u[j], y[i + 1], v[j]))
                else:
                    for value in y[i:i+2]:
                        expected.extend((value, u[j], value, v[j]))
            expected.extend(b'\xcd' * 16)
        equal('YUY2 with row padding', reply.block(), expected)
        reports(reply)
        close(reply)


def transparency(program):
    """A crop of black and white pixels retains the high four or one bits of alpha."""
    y = bytes([16, 235]) * (WIDTH * HEIGHT // 2)
    pixels = y, bytes([128]) * 128, bytes([128]) * 128, picture(RAW)[3]
    film = Movie([(pixels, RAW)])
    for surface, bits in ((RGBA4444, 4), (RGBA5551, 1)):
        reply = play(program, film, [(DECODE,), (COPY, COPY_ALL | surface, 4, 2, 4, 0, 24, 12)], WIDTH * 2)
        decoded(reply, pixels)
        equal('copy', reply.word(), 0)
        expected = bytearray(b'\xcd' * (WIDTH * HEIGHT * 2))
        for row in range(12):
            for col in range(24):
                i = row * WIDTH + 4 + col
                alpha = pixels[3][i] >> (8 - bits)
                white = (1 << (16 - bits)) - 1
                value = (alpha << (16 - bits)) | (white if y[i] == 235 else 0)
                struct.pack_into('<H', expected, 2 * ((2 + row) * WIDTH + 4 + col), value)
        equal('cropped surface', reply.block(), expected)
        reports(reply)
        close(reply)


def from_file(program):
    """The frame index locates each picture after a read ahead and after looping back to frame one."""
    frames = [(picture(kind), kind) for kind in (RAW, TWO_COLORS, RAW, ONE_COLOR)] * 20
    film = Movie(frames)
    reply = play(program, film, [(DECODE,), (NEXT,)] * len(frames) + [(DECODE,)], flags=HANDLE)
    for i, (pixels, _) in enumerate(frames):
        decoded(reply, pixels)
        equal('next frame', reply.word(), (i + 1) % len(frames) + 1)
        requests = []
        reports(reply, requests)
        if i == len(frames) - 1:
            # Looping seeks back to the first frame. Hold the reader lock across the seek.
            waits = [obj for call, obj, ms, _ in requests if call == 7 and ms == 0xffffffff]
            released = [obj for call, obj, _, _ in requests if call == 4]
            equal('reader lock and release', len(set(waits) & set(released)), 1)
    decoded(reply, frames[0][0])
    close(reply)


class Tone(Track):
    """A single signed coefficient in a 512-sample block. Level zero is silence."""

    def __init__(self, amplitude, cosine=False, bits=16, channels=1, rate=16000):
        super().__init__(random.Random(16), rate, channels, bits == 16, cosine, 32768, 0)
        self.amplitude = amplitude

    def frame(self, blocks):
        bits = Bits(None)
        if self.is_cosine:
            bits.put(0, 2)
        for i in range(self.spectra):
            self.spectrum(bits, self.amplitude if i == 0 else -self.amplitude)
        return block(number(self.block_bytes) + bits.words())

    def spectrum(self, bits, amplitude):
        bits.put(0, 58 + 8 * self.bands)  # first two lines and unit band multipliers
        bits.put(0, 5)  # eight zero lines
        bits.put(0, 1)
        bits.put(14, 4)
        for line in range(10, 18):
            value = amplitude if line == 10 else 0
            bits.put(abs(value), 14)
            if value:
                bits.put(value < 0, 1)
        for _ in range(self.lines // 512):
            bits.put(1, 1)
            bits.put(15, 4)  # a run of 64 groups of eight
            bits.put(0, 4)


def sound(program):
    """A 512-sample block plays 480 samples before the overlap. Fourier bin 5 at 16 kHz is 156.25 Hz."""
    pixels = picture(ONE_COLOR)
    for amplitude, cosine, bits in ((0, False, 16), (8192, False, 16), (-8192, False, 16), (4096, True, 16), (0, True, 8)):
        film = Movie([(pixels, ONE_COLOR)], Tone(amplitude, cosine, bits))
        reply = play(program, film, [(DECODE,)])
        pcm = decoded(reply, pixels)
        level = amplitude * 2 / math.sqrt(512)
        # DCT line 10 has the same frequency as Fourier bin 5, shifted by half a sample.
        expected = [round(level * math.cos(math.tau * 156.25 * (i + 0.5 * cosine) / 16000)) for i in range(480)]
        if bits == 16:
            equal('PCM', struct.unpack('<480h', pcm), expected, 1 if amplitude else 0)
        else:
            equal('unsigned silence', pcm, bytes([128]) * 480)
        close(reply)


def playback(program):
    """Pausing holds the picture. Turning sound back on starts with three quarters of a second of silence."""
    pixels = picture(RAW)
    film = Movie([(pixels, RAW)], Tone(8192))
    steps = [(DECODE,), (BINS, 0, 2), (PAUSE, 1), (WAIT,), (PAUSE, 0), (SOUND, 0), (SOUND, 1), (WAIT,)]
    reply = play(program, film, steps)
    equal('sound bytes', len(decoded(reply, pixels)), 960)
    equal('mix audio', reply.block(), b'')
    equal('front pair', reply.block(), struct.pack('<8I', 11, 2, 0, 0, 11, 2, 1, 1))
    for action, result in (('pause', 1), ('wait', 1), ('resume', 0), ('off', 0), ('on', 1)):
        equal(action, reply.word(), result)
        equal('no samples', reports(reply), b'')
    equal('new clock', reply.word(), 1)
    equal('restart silence', reports(reply), bytes(16000 * 2 * 3 // 4))
    close(reply)


def small_output(program):
    """A 640-byte output takes 320 of the 480 samples. The next step takes the rest in order."""
    pixels = picture(ONE_COLOR)
    film = Movie([(pixels, ONE_COLOR)], Tone(8192))
    reply = play(program, film, [(DECODE,), (PAUSE, 1)], room=640)
    first = decoded(reply, pixels)
    equal('first part', len(first), 640)
    equal('pause', reply.word(), 1)
    rest = reports(reply)
    equal('remaining bytes', len(rest), 320)
    level = 8192 * 2 / math.sqrt(512)
    equal('continuous tone', struct.unpack('<480h', first + rest), [round(level * math.cos(math.tau * 5 * i / 512)) for i in range(480)], 1)
    close(reply)


CHECKS = small_output, pictures, colors, timing, surfaces, transparency, from_file, sound, playback
