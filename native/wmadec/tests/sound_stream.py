"""Build ASF files for test_wmadec.py. Use file_header for the stream description and packets for the encoded superframes.
Trees reads the code tables from the game. Shape reads the decoder settings after the original opens a file with one zero-filled packet.
The field names follow include/wmadec_lib.h."""
import functools
import math
import struct

from beside import VARIABLES
from compare_values import in_the_executable


@functools.cache
def game_guids():
    """Only the comparison with the game needs the identifiers from its file."""
    ids = {name: in_the_executable(variable) for name, variable in {
        'header': 'g_asf_header', 'file properties': 'g_asf_file_properties', 'stream properties': 'g_asf_stream_properties',
        'content description': 'g_asf_content_description', 'content encryption': 'g_asf_content_encryption', 'extended description': 'g_asf_extended_description',
        'audio': 'g_asf_audio_media', 'audio spread': 'g_asf_audio_spread', 'other stream properties': 'g_asf_other_stream_properties',
        'extra': 'g_asf_extra'}.items()}                         # the last one is in no public description
    ids['data'] = bytes([ids['header'][0] + 6]) + ids['header'][1:]          # it has the number of the header but for the first byte
    return ids


EXPONENTS, HEADERS, BLOCK_SIZES, DOUBLINGS_SHIFT, WEIGHTS_BY_BLOCK = 1, 2, 4, 3, 0x20     # k_option_
CODE_IN_FULL, CODE_END, CODE_PAIRS = 0, 1, 2
FIXED_HEADER_BITS = 11
STREAM, DECODER_OF_STREAM = 0x34, 0x158  # c_audio_file::stream and s_stream::decoder in the original
OTHER_STREAM = 2                    # the number of a stream that the decoder passes over


class Format:
    """What the header of the file says about the sound."""

    def __init__(self, version, channels, rate, byte_rate, options, superframe_size):
        self.version, self.channels, self.rate, self.byte_rate = version, channels, rate, byte_rate
        self.options, self.superframe_size = options, superframe_size

    def __str__(self):
        words = [f'version {self.version}', 'mono' if self.channels == 1 else 'stereo', f'{self.rate} samples and {self.byte_rate} bytes a second',
                 'exponents' if self.options & EXPONENTS else 'filters']
        return ', '.join(words + (['superframe headers'] if self.options & HEADERS else []) + (['block sizes'] if self.options & BLOCK_SIZES else []))


# ---- the header of the file

def asf_object(name, data, ids=None):
    return (ids or game_guids())[name] + struct.pack('<Q', 24 + len(data)) + data


def file_header(form, packet_size, packets, duration, preroll, texts=(), names=(), more=(), stream='stream properties', ids=None):
    """All that comes before the first packet. duration and preroll in ms; texts: up to five; names: pairs of a text and bytes; more: further objects;
    stream: which of the two objects tells about the stream."""
    ids = ids or game_guids()

    def part(name, data):
        return asf_object(name, data, ids)

    samples = 0                                                      # of a superframe: the decoder has no use for them
    wave = struct.pack('<HHIIHH', 0x15f + form.version, form.channels, form.rate, form.byte_rate, form.superframe_size, 16)
    wave += struct.pack('<HHH', 4, samples, form.options) if form.version == 1 else struct.pack('<HIHI', 10, samples, form.options, 0)
    spread = struct.pack('<BHHBH', 1, form.superframe_size, form.superframe_size, 0, 0)[:8]
    parts = [
        part('file properties', bytes(32) + struct.pack('<QQQQIIII', packets, (duration + preroll) * 10000, duration * 10000, preroll, 2,
                                                              packet_size, packet_size, form.byte_rate * 8)),
        part(stream, ids['audio'] + ids['audio spread'] + struct.pack('<QIIHI', 0, len(wave), len(spread), 1, 0) + wave + spread)]
    if texts:
        coded = [text.encode('utf-16-le') + b'\0\0' for text in texts] + [b''] * (5 - len(texts))
        parts.append(part('content description', struct.pack('<5H', *map(len, coded)) + b''.join(coded)))
    if names:
        coded = b''
        for name, value in names:
            name = name.encode('utf-16-le') + b'\0\0'
            coded += struct.pack('<H', len(name)) + name + struct.pack('<HH', 1, len(value)) + value
        parts.append(part('extended description', struct.pack('<H', len(names)) + coded))
    parts += more
    inside = b''.join(parts)
    return (ids['header'] + struct.pack('<QIBB', 30 + len(inside), len(parts), 1, 2) + inside
            + ids['data'] + struct.pack('<Q', 50 + packets * packet_size) + bytes(16) + struct.pack('<QH', packets, 0x101))


# ---- what the original knows

def tree_codes(o, name):
    """A code tree as a dictionary: the value -> its code, a text of 0 and 1 (tree_read_code)."""
    start, codes = VARIABLES[name], {}

    def entry(place):
        return struct.unpack('<H', o.read(place, 2))[0]

    def follow(place, step, bits):
        n = 2 if step < 8 else 1
        for i in range(1 << n):
            at, way = place + 2 * i, bits + format(i, f'0{n}b')
            found = entry(at)
            if not found & 0x8000:
                follow(at + 2 * found, step + 1, way)
                continue
            value = found & 0x3ff
            if value >= 0x3fc:
                value = entry(at + 2 * ((value & 3) + 1))
            codes[value] = way[:found >> 10 & 0x1f]
    follow(start, 0, '')
    return codes


class Trees:
    """The code trees of the original. pairs: for each of the six trees of values {(run, level): its code}."""

    def __init__(self, o):
        self.exponents, self.noise_gains = tree_codes(o, 'g_exponent_codes'), tree_codes(o, 'g_noise_gain_codes')
        self.values, self.pairs = {}, {}
        for prefix in ('g_', 'g_difference_'):
            for number, bits in enumerate(('low', 'middle', 'high'), 1):
                codes = tree_codes(o, f'{prefix}codes_{bits}')
                count = max(codes) + 1 - CODE_PAIRS
                runs, levels = (struct.unpack(f'<{count}H', o.read(VARIABLES[f'{prefix}{what}_{bits}'], 2 * count)) for what in ('runs', 'levels'))
                self.values[prefix, number] = codes
                self.pairs[prefix, number] = {(runs[v - CODE_PAIRS], levels[v - CODE_PAIRS]): code for v, code in codes.items() if v >= CODE_PAIRS}


def words(o, address, count=1):
    """Read unsigned 32-bit words from the emulator."""
    return struct.unpack(f'<{count}I', o.read(address, 4 * count))


def codec_of(o, file):
    """Follow c_audio_file::stream, s_stream::decoder and the two leading pointers to the decoder and codec."""
    stream, = words(o, file + STREAM)
    wrapper, = words(o, stream + DECODER_OF_STREAM)
    decoder, = words(o, wrapper)
    return decoder, words(o, decoder)[0]


class Shape:
    """What the original's decoder calculates from the format when it opens a file: the fields of s_codec, by their names there."""
    FIELDS = {'carry_bits': 0x8, 'has_noise': 0x30, 'max_blocks': 0x80, 'smallest_block': 0x88, 'size_count': 0x90, 'frame_bits': 0x314,
              'frame_samples': 0x31c, 'frame_first_line': 0x32c, 'frame_last_line': 0x330, 'tree_index': 0x33c}

    def __init__(self, o, file):
        """file: a c_audio_file of the original."""
        def number(address):
            return words(o, address)[0]
        _, codec = codec_of(o, file)
        for name, offset in self.FIELDS.items():
            setattr(self, name, number(codec + offset))
        self.noise_frequency, self.sample_rate = struct.unpack('<f', o.read(codec + 0x3bc, 4))[0], number(codec + 0x54)
        counts, edges, noise = (number(codec + offset) for offset in (0x3ac, 0x3b0, 0x3cc))
        self.band_counts = [number(counts + 4 * i) for i in range(self.size_count)]
        self.band_edges = [struct.unpack('<26i', o.read(edges + 104 * i, 104)) for i in range(self.size_count)]
        self.noise_bands = [number(noise + 4 * i) for i in range(self.size_count)] if self.has_noise else []


# ---- the sound

class Bits:
    """Write numbers high bit first. Count from the starting bit offset when padding to the next byte."""

    def __init__(self, start):
        self.parts, self.size, self.start = [], 0, start

    def put(self, value, count):
        self.code(format(value, f'0{count}b') if count else '')

    def code(self, bits):
        self.parts.append(bits)
        self.size += len(bits)

    def fill_the_byte(self):
        self.code('0' * (-(self.start + self.size) % 8))

    def __str__(self):
        return ''.join(self.parts)


class Sound:
    """The frames of a sound, one after the other. most_blocks: of a frame; the header of a block alone can take some hundred bits."""

    def __init__(self, r, form, shape, trees, most_blocks):
        self.r, self.form, self.shape, self.trees = r, form, shape, trees
        self.most_blocks = most_blocks
        self.has_exponents = False                                  # a block with values has brought some
        self.last_size = shape.frame_samples                        # of the block before
        self.sizes = self.new_sizes()
        self.volume = r.uniform(35, 75)
        self.width = r.choice((0.05, 0.2, 0.5, 1.0))                # how far up the lines have values

    def new_sizes(self):
        """Keep the frame whole unless block sizes can vary. Then choose a chance of splitting it, which can be zero."""
        if not self.form.options & BLOCK_SIZES:
            return [self.shape.frame_samples]
        sizes = [self.shape.frame_samples]
        smallest = max(self.shape.smallest_block, 64)
        chance = self.r.choice((0.0, 0.0, 0.6, 0.85))
        while len(sizes) < self.most_blocks:
            large = [i for i, size in enumerate(sizes) if size > smallest]
            if not large or self.r.random() >= chance:
                break
            i = self.r.choice(large)
            sizes[i:i + 1] = [sizes[i] // 2] * 2
        return sizes

    def next_frame(self, start, budget, is_first):
        """The bits of the next frame, a text. start: how many bits of its byte are gone where it begins. budget: about how many bits it may have.
        is_first: it is the first one that begins in its superframe."""
        bits, sizes, frame = Bits(start), self.sizes, self.shape.frame_samples
        self.sizes = self.new_sizes()
        self.volume = min(100, max(20, self.volume + self.r.gauss(0, 4)))
        for i, size in enumerate(sizes):
            after = sizes[i + 1] if i + 1 < len(sizes) else self.sizes[0]
            if self.form.options & BLOCK_SIZES:
                count = int(math.log2(max(1, int(math.log2(self.shape.max_blocks))))) + 1
                for neighbor in ([self.last_size, size] if is_first and i == 0 else []) + [after]:
                    bits.put(int(math.log2(frame // neighbor)), count)
            self.last_size = size
            self.block(bits, size, len(sizes) > 1, budget * size // frame)
        return str(bits)

    def block(self, bits, size, is_part, budget):
        r, form, shape = self.r, self.form, self.shape
        index, begin = int(math.log2(shape.frame_samples // size)) if is_part else 0, bits.size
        difference = r.random() < 0.5
        coded = [r.random() < 0.93 for _ in range(form.channels)]
        if form.channels == 2:
            bits.put(difference, 1)
        for is_coded in coded:
            bits.put(is_coded, 1)
        if not any(coded):
            return
        # the gain, in pieces of 7 bits
        gain = left = max(1, int(self.volume + r.gauss(0, 3)))
        left -= 1
        while left >= 0x7f:
            bits.put(0x7f, 7)
            left -= 0x7f
        bits.put(left, 7)
        # the lines that have values: all, or those that are not in a noise band
        first, last = (line * size // shape.frame_samples for line in (shape.frame_first_line, shape.frame_last_line))
        edges, counts = shape.band_edges[index], [last - first] * form.channels
        if shape.has_noise:
            noise_line = min(int(2 * size * shape.noise_frequency / shape.sample_rate + 0.5), size)
            noisy = []
            for channel, is_coded in enumerate(coded):
                noisy.append(0)
                counts[channel] = noise_line - first
                band = shape.noise_bands[index]
                while is_coded and max(noise_line, edges[band]) < last:
                    is_noise = r.random() < 0.6
                    bits.put(is_noise, 1)
                    noisy[-1] += is_noise
                    if not is_noise:
                        counts[channel] += min(last, edges[band + 1]) - max(noise_line, edges[band])
                    band += 1
            for count in noisy:
                if count:
                    bits.put(min(127, max(0, int(self.volume / 2 + 19 + r.gauss(0, 4)))), 7)
                for _ in range(count - 1):
                    bits.code(self.trees.noise_gains[min(max(self.trees.noise_gains), max(0, int(r.gauss(18, 2.5))))])
        # the weights: of this block, or those of the block before
        has_own = True
        if form.options & BLOCK_SIZES and is_part:
            has_own = not self.has_exponents or r.random() < 0.5
            bits.put(has_own, 1)
        if has_own:
            self.has_exponents = True
            for channel in range(form.channels):
                if coded[channel]:
                    self.weights(bits, shape.band_counts[index])
        # the values
        for channel in range(form.channels):
            if coded[channel]:
                tree = ('g_difference_' if channel and difference else 'g_', shape.tree_index)
                self.values(bits, tree, counts[channel], first, gain, (budget - (bits.size - begin)) // (form.channels - channel))
            if form.version == 1 and (form.channels == 2 or self.is_direct()):
                bits.fill_the_byte()

    def is_direct(self):
        """Whether block_decode_directly reads the blocks."""
        return self.form.options & EXPONENTS and not self.shape.has_noise

    def weights(self, bits, bands):
        if not self.form.options & EXPONENTS:
            for i in range(10):
                bits.put(self.r.getrandbits(3 if i in (0, 8, 9) else 4), 3 if i in (0, 8, 9) else 4)
            return
        value, codes = 36, self.trees.exponents
        if self.form.version == 1:
            value = self.r.randrange(15, 32)
            bits.put(value - 10, 5)
            bands -= 1
        for _ in range(bands):
            step = max(-value, min(70 - value, int(self.r.gauss(0, 3))))
            bits.code(codes[step + 60])
            value += step

    def values(self, bits, tree, count, first, gain, budget):
        """The values of a channel. They get smaller toward the upper lines, and only the lower part of the lines has some."""
        level_bits = next((n for limit, n in ((15, 13), (32, 12), (40, 11), (45, 10)) if gain < limit), 9)
        codes, pairs = self.trees.values[tree], self.trees.pairs[tree]
        place, run, last = 0, 0, count - 1
        if self.is_direct():
            last -= first                                            # see channel_read_spectrum: it leaves out as many lines at the end
        peak, end, used = self.r.uniform(0.6, 1) * self.r.choice((3, 12, 60)), max(2, int(count * self.width * self.r.uniform(0.5, 1.2))), bits.size
        while place <= last and place < end and bits.size - used < budget - 60:
            level = int(self.r.gauss(0, peak * math.exp(-4 * place / end)))
            if self.r.random() < 0.002:
                level = self.r.randrange(-200, 200)
            size = min(abs(level), (1 << level_bits) - 1)
            place += 1
            if size == 0:
                run += 1
                continue
            if (run, size) in pairs and self.r.random() < 0.995:
                bits.code(pairs[run, size])
            else:
                bits.code(codes[CODE_IN_FULL])
                bits.put(size, level_bits)
                bits.put(run, self.shape.frame_bits)
            bits.put(level > 0, 1)
            run = 0
        if place <= last or run:
            bits.code(codes[CODE_END])


def superframes(r, form, shape, trees, frames, is_tight=False):
    """A sound of so many frames, as superframes of the size in the format. is_tight: without headers, that size becomes as small as the longest frame allows;
    so the decoder comes to the next superframe while it still reads that one."""
    room = form.superframe_size * 8
    if not form.options & HEADERS:
        sound = Sound(r, form, shape, trees, 1)
        made = [sound.next_frame(0, room - 40, True) for _ in range(frames)]
        if is_tight:
            form.superframe_size = max(map(len, made)) + 7 >> 3
        return [to_bytes(frame, form.superframe_size * 8) for frame in made]
    header, longest = shape.carry_bits + FIXED_HEADER_BITS, 1 << shape.carry_bits + 3      # bits that the header has, and that can go on
    usual = int(min(room - header, longest) * r.uniform(0.2, 0.7))                         # bits of a frame
    sound = Sound(r, form, shape, trees, max(1, min(15, usual // (300 * form.channels))))
    # in version 1 each channel ends with a whole byte, and that is clear only if the frame does not go on in the next superframe
    goes_on = form.version == 2
    found, carried, left_out = [], '', frames
    while left_out or carried:
        bits, begun, carry, carried = carried, 0, len(carried), ''
        while left_out and begun < 15 and not carried:
            left = room - header - len(bits)
            if left <= 0 or not goes_on and left < usual * 1.5 + 200 and begun or begun and r.random() < 0.03:
                break                                                                      # the rest of the superframe stays empty
            frame = sound.next_frame(header + len(bits), usual, begun == 0)
            begun, left_out = begun + 1, left_out - 1
            bits, carried = bits + frame[:left], frame[left:]
        if len(carried) >= min(room - header, longest) or carried and not goes_on:
            raise ValueError('a frame is too long')
        found.append(to_bytes(format(len(found) % 16, '04b') + format(begun, '04b') + format(carry, f'0{shape.carry_bits + 3}b') + bits, room))
    return found


def to_bytes(bits, room):
    if len(bits) > room:
        raise ValueError(f'{len(bits)} bits do not fit into a superframe of {room}')
    return int(bits.ljust(room, '0'), 2).to_bytes(room // 8, 'big')


# ---- the packets

class Fields:
    """How many bytes the fields of a packet have that need not have the same number in each file: 1, 2 or 4, or 0 for a field that is not there. The usual ones
    are those of most encoders. A packet says in its flags what it has: 0, 1, 2 and 3 stand for 0, 1, 2 and 4 bytes. correction: whether three bytes for the
    correction of errors stand in front; padding: 0 = the field is not there, None = one or two bytes, whatever is needed."""

    def __init__(self, correction=True, length=0, sequence=0, padding=None, offset=4, payload_length=2):
        self.correction, self.length, self.sequence, self.padding, self.offset, self.payload_length = (
            correction, length, sequence, padding, offset, payload_length)

    def __str__(self):
        return 'fields ' + ' '.join(str(value) for value in vars(self).values())


def packets(r, form, pieces, preroll, frame_time, fields=Fields()):
    """Puts the superframes into packets, which all have one size. Returns the payload kind, packet size and packets. Each stream has one of
    three forms: one payload in each packet, several, or compressed ones. Where a packet says nothing of its padding, or has only one byte for
    the length of a payload, use the multiple-payload format with one superframe per audio payload."""
    kind = r.choice(('one payload', 'several payloads', 'compressed payloads'))
    if kind == 'compressed payloads' and form.superframe_size > 255:
        kind = 'several payloads'
    in_payload = [1] * 40 if kind == 'compressed payloads' else [r.randrange(1, 4) for _ in range(40)]
    if fields.padding == 0 or fields.payload_length == 1:
        kind, in_payload = 'several payloads', [1] * 40
    in_packet = r.randrange(1, 5) if kind != 'one payload' else 1
    has_other = kind == 'several payloads' and r.random() < 0.5
    made, at = [], 0
    while at < len(pieces):
        payloads = []
        for i in range(in_packet):
            now = pieces[at:at + in_payload[(len(made) + i) % 40]]
            if not now:
                break
            time = preroll + int(at * frame_time)
            if kind == 'compressed payloads':
                together = min(len(pieces) - at, r.randrange(1, 4))
                data = b''.join(bytes([len(piece)]) + piece for piece in pieces[at:at + together])
                # the first byte is the time from one to the next; with 0 the length of the payload counts, which has two bytes here
                payloads.append((1, bytes([at & 0xff]) + struct.pack('<IB', time, 1) + bytes([int(frame_time) & 0xff]), data))
                at += together
                continue
            data = b''.join(now)
            payloads.append((1, bytes([at & 0xff]) + struct.pack('<IB', 0, 8) + struct.pack('<II', len(data), time), data))
            at += len(now)
            if has_other and r.random() < 0.4:
                data = r.randbytes(r.randrange(1, 50))
                payloads.append((OTHER_STREAM, b'\0' + struct.pack('<IB', 0, 8) + struct.pack('<II', len(data), time), data))
        made.append((time, payloads))

    def field(value, size):
        return value.to_bytes(size, 'little') if size else b''

    def packet(time, payloads, size):
        code = {0: 0, 1: 1, 2: 2, 4: 3}                                       # how the flags tell the length of a field
        body = b''
        if kind == 'one payload':
            number, head, data = payloads[0]
            body = bytes([number]) + with_offset(head) + data
        else:
            body = bytes([len(payloads) | code[fields.payload_length] << 6])
            for number, head, data in payloads:
                body += bytes([number]) + with_offset(head) + field(len(data), fields.payload_length) + data
        ends = struct.pack('<IH', time, int(frame_time) & 0xffff)
        bare = 3 * fields.correction + 2 + fields.length + fields.sequence + len(ends) + len(body)
        if size is None:
            return bare + 2                                                    # with the largest field for the padding
        # omit the padding field only when fields.padding is zero
        padding = size - bare - 1
        bytes_of_it = 0 if fields.padding == 0 else 1 if padding < 0x100 else 2
        padding = field(padding + 1 - bytes_of_it, bytes_of_it)
        flags = code[fields.length] << 5 | bytes_of_it << 3 | code[fields.sequence] << 1 | (kind != 'one payload')
        # the second flag byte sets the offset width and one byte each for the stream number, object number and replicated data length
        return (b'\x82\0\0' * fields.correction + bytes([flags, 0x51 | code[fields.offset] << 2]) + field(size, fields.length) + bytes(fields.sequence)
                + padding + ends + body)

    def with_offset(head):
        """The head of a payload behind the number of its stream, with as many bytes for the offset as these packets have."""
        return head[:1] + field(int.from_bytes(head[1:5], 'little'), fields.offset) + head[5:]

    size = max(packet(*p, None) for p in made) + r.choice((0, 0, 5, 300))
    return kind, size, [packet(*p, size).ljust(size, b'\0') for p in made]
