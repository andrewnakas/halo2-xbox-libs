"""Boundary cases for the single calls and the streaming interface in native/zlib/program.cpp."""
import struct
import zlib

from beside import block, number


def check(program, answer):
    # A fixed block (RFC 1951 section 3.2.6). The three bits 011 precede the code 01110001 for A and seven zeros for end.
    fixed = bytes.fromhex('78 9c 73 04 00 00 42 00 42')
    if answer(program, struct.pack('<4i', 1, 6, len(fixed), 1) + block(b'A')) != number(0) + number(len(fixed)) + block(fixed) + number(0):
        return 'wrong fixed block for the single literal A'

    # A final stored block (RFC 1951 section 3.2.4) inside an RFC 1950 header and Adler-32 trailer.
    plain = b'abc' * 17
    size = len(plain)
    # deflate.c caps the unsigned level hint at 3 for level zero. 0x78da is divisible by 31.
    stored = b'\x78\xda\x01' + struct.pack('<HH', size, size ^ 0xffff) + plain + struct.pack('>I', zlib.adler32(plain))
    dictionary = zlib.compressobj(zdict=plain)
    needs_dictionary = dictionary.compress(plain) + dictionary.flush()
    for pack, level, data, result in ((1, 0, plain, stored), (0, 0, stored, plain)):
        for room in (0, 1, len(result) - 1, len(result), len(result) + 1):
            got = answer(program, struct.pack('<4i', pack, level, room, 1) + block(data))
            # The wrapper leaves the capacity alone on failure. The caller owns all allocations.
            fits = room >= len(result)
            header = struct.pack('<iII', 0 if fits else -5, len(result) if fits else room, room)
            if got[:12] != header or len(got) != 16 + room or got[-4:] != number(0) or (fits and got[12:-4] != result.ljust(room, b'\xee')):
                return f'{"packing" if pack else "unpacking"} a stored block with room for {room} bytes'
    for pack, level, data, status in ((1, 10, plain, -2), (0, 0, needs_dictionary, 2), (0, 0, stored[:-1], -5),
                                      (0, 0, stored[:-1] + bytes([stored[-1] ^ 1]), -3)):
        got = answer(program, struct.pack('<4i', pack, level, size, 1) + block(data))
        if got[:12] != struct.pack('<iII', status, size, size) or len(got) != size + 16 or got[-4:] != number(0):
            return f'expected status {status} and no outstanding allocation'

    # Flush a prefix, then finish. The second step has room for all remaining bytes.
    for window in (-15, 15):
        for flush in ((1, 2) if window < 0 else (1, 2, 3)):
            steps = struct.pack('<3I', 15, flush, 256)
            message = struct.pack('<6i', 2, 6, window, 8, 0, 1) + block(plain) + block(steps) + block(b'')
            got = answer(program, message)
            init, first, left, room, last, rest, spare, kind, end, count = struct.unpack_from('<10I', got)
            if (init, first, left, last, rest, kind, end) != (0, 0, 0, 1, 0, 1, 0) or count + spare != 2 * size + 1020:
                return f'wrong stream status or counts for window {window}, flush {flush}'
            packed = got[40:40 + count]
            reader = zlib.decompressobj(window)
            prefix = reader.decompress(packed[:256 - room])
            if prefix != plain[:15] or reader.decompress(packed[256 - room:]) != plain[15:] or not reader.eof or reader.unused_data:
                return f'Python could not read both pieces for window {window}, flush {flush}'
            if got[40 + count:] != struct.pack('<4I', 0, 1, 0, 1) + block(plain) + number(0) * 2:
                return f'wrong unpacking result for window {window}, flush {flush}'
    return ''


def literals(program, answer):
    """At most one binary literal in five counts as text. Byte 6 is binary, 7 through 127 are text."""
    for plain, expected in ((b'abc\x7f\x06', 1), (b'ab\x07\x80', 0), (b'abc\x07\x80', 1)):
        got = answer(program, struct.pack('<6i', 2, 6, 15, 8, 0, 1) + block(plain) + block(b'') * 2)
        if struct.unpack_from('<I', got, 16)[0] != expected:
            return f'wrong data type for {plain!r}'
    return ''


def filtered(program, answer):
    """Filtered mode discards a five-byte match but keeps six. Both examples fit a fixed block."""
    # RFC 1951 section 3.2.6. After !abcdef, code 260 (0000100) gives length six.
    # Distance code 4 (00100) plus a one gives six. End with seven zeros.
    for plain, stream in ((b'!abcdeabcde', '78 9c 53 4c 4c 4a 4e 49 4d 4c 4a 4e 49 05 00 16 a7 04 00'),
                          (b'!abcdefabcdef', '78 9c 53 4c 4c 4a 4e 49 4d 83 90 00 1f e8 04 cc')):
        packed = bytes.fromhex(stream)
        got = answer(program, struct.pack('<6i', 2, 6, 15, 8, 1, 1) + block(plain) + block(b'') * 2)
        expected = struct.pack('<6I', 0, 1, 0, 2 * len(plain) + 1000 - len(packed), 1, 0) + block(packed)
        if got != expected + struct.pack('<4I', 0, 1, 0, 1) + block(plain) + number(0) * 2:
            return f'wrong filtered stream for {plain!r}'
    return ''


def across_window(program, answer):
    """A match can reach back into a stored block after the 32 KB window wraps."""
    # RFC 1951 sections 3.2.4 and 3.2.5. Length 257 means three bytes, distance code 3 means four back.
    # At the start of the second block this copies ABC from ABCD. Then come eight literal digits.
    first = bytes(32764) + b'ABCD'
    plain = first + b'ABC12345678'
    # The zeros add 32,764 to the second sum. ABCDABC12345678 brings the two sums to 885 and 40,191.
    packed = bytes.fromhex('78 01 00 00 80 ff 7f') + first + bytes.fromhex('03 62 43 23 63 13 53 33 73 0b 00 9c ff 03 75')
    got = answer(program, struct.pack('<4i', 0, 0, len(plain), 1) + block(packed))
    if got != number(0) + number(len(plain)) + block(plain) + number(0):
        return 'wrong match across the window'
    return ''


def restart(program, answer):
    """Resetting inflate clears both byte counts and restores the RFC 1950 Adler-32 initial value of one."""
    # One A from a two-byte stored block gives sums 1 + 65 and 0 + 66.
    data = bytes.fromhex('78 01 01 02 00 fd ff 41')
    if answer(program, number(3) + block(data)) != struct.pack('<11I', 0, 0, 8, 1, 0x00420042, 0, 0, 0, 1, 0, 0):
        return 'wrong counts or checksum across inflateReset'
    return ''


def invalid_headers(program, answer):
    """A format error returns Z_DATA_ERROR even when the decoder needs no output space for the data."""
    # RFC 1950 section 2.2 requires DEFLATE, a window up to 32 KB and a header divisible by 31.
    # RFC 1951 sections 3.2.3 to 3.2.7 reserve type 3 and require complementary lengths and prefix codes.
    for reason, stream in (('method', '79 18'), ('window', '88 1c'), ('header check', '78 9d'),
                           ('block type', '78 01 07'), ('stored length', '78 01 01 00 00 fe ff'),
                           # HLIT, HDIST and HCLEN are zero. Three one-bit codes cannot fit in two slots.
                           ('code lengths', '78 01 05 00 92 00')):
        got = answer(program, struct.pack('<4i', 0, 0, 1, 1) + block(bytes.fromhex(stream)))
        if got != struct.pack('<iII', -3, 1, 1) + b'\xee' + number(0):
            return f'wrong result for invalid {reason}'
    return ''


def split_output(program, answer):
    """A call that crosses the window boundary can deliver only as many bytes as the caller offered."""
    # The first 300 bytes free space in the window. The next call can take the remaining 32,468 and just one more.
    plain = bytes(range(256)) * 129
    steps = struct.pack('<6I', 40000, 300, 0, 40000, 32469, 0)
    got = answer(program, struct.pack('<6i', 2, 0, 15, 8, 0, 1) + block(plain) + block(b'') + block(steps))
    size = len(plain) + 16  # header, stored block, empty final block and checksum
    expected = struct.pack('<6I', 0, 1, 0, len(plain) + 984, 2, 0)
    if got[:28] != expected + number(size):
        return 'wrong stored block size'
    unpacked = got[28 + size:]
    if unpacked != struct.pack('<10I', 0, 0, 4, 0, 0, 4, 0, 1, 0, 1) + block(plain) + number(0) * 2:
        return 'wrong output across the window'
    return ''


def match_search(program, answer):
    """Level one tries four recent matches. Level two can reach a fifth, longer one."""
    # Four copies of abc hide the first abcdef. RFC 1951 fixed codes use 96 bits for 12 literals,
    # 13 + 3 * 12 for the first four matches and ten for the block header and end.
    # The suffix costs 12 + 15 bits for two triples or 15 for a single six-byte match at distance 23.
    plain = b'!abcdef?abc#abc$abc%abc&abcdef'
    prefix = '78 01 53 4c 4c 4a 4e 49 4d b3 07 52 ca 40 ac 02 c4 aa 40 ac 06 '
    for level, suffix in ((1, 'c4 40 61 00'), (2, '11 06 00')):
        packed = bytes.fromhex(prefix + suffix + ' 9b ae 0a 35')
        got = answer(program, struct.pack('<4i', 1, level, len(packed), 1) + block(plain))
        if got != number(0) + number(len(packed)) + block(packed) + number(0):
            return f'wrong match choice at level {level}'
    return ''


def literal_blocks(program, answer):
    """With matches disabled, a short alphabet fits fixed codes but a long run benefits from one-bit literals."""
    # RFC 1951 section 3.2.6. Sixteen distinct eight-bit literals, three header bits and seven end bits take 18 bytes.
    plain = b'ABCDEFGHIJKLMNOP'
    got = answer(program, struct.pack('<6i', 2, 6, 15, 8, 2, 1) + block(plain) + block(b'') * 2)
    if got[24:31] != number(24) + bytes.fromhex('78 9c 73'):
        return 'wrong fixed block for 16 literals'
    # Section 3.2.7. Only A and end have literal codes. Two unused distance codes also have length one.
    # Code 18 skips runs of 65, 138 and 52 zeros. Then 100 zero bits for A and a one for end.
    plain = b'A' * 100
    packed = bytes.fromhex('78 9c 05 c1 81 00 00 00 00 00 90 36 ff 53') + bytes(12) + bytes.fromhex('80 02 e9 19 65')
    got = answer(program, struct.pack('<6i', 2, 6, 15, 8, 2, 1) + block(plain) + block(b'') * 2)
    if got[24:28 + len(packed)] != block(packed):
        return 'wrong dynamic block for 100 literals'
    return ''
