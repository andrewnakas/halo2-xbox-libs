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
