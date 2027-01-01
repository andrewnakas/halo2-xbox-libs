"""The audio decoder's transform and its output in stereo."""
import ctypes
import struct
from ctypes import Structure, c_int, c_int16, c_void_p

from compare import KINDS, Different, floats, generator, memory_at, memory_of, same, same_floats, unpack
from original import image

LIBRARY = 'wmadec'


class Channel(Structure):
    _fields_ = [('output_next', c_void_p), ('overlap', c_void_p), ('overlap_signs', c_void_p), ('overlap_next', c_void_p), ('position', c_int)]


class Codec(Structure):
    _fields_ = [('half_block', c_int), ('rise_end', c_int), ('fall_begin', c_int), ('rising_window', c_void_p), ('channels', Channel * 2)]


# Sizes of the original records in bytes (include/wmadec_lib.h).
CODEC_SIZE, CHANNEL_SIZE = 0x430, 0x70


def transform(o, c):
    r = generator('transform')
    f = c.function('fourier_transform_sse', None, c_void_p, c_int)
    exact = o.use_host_coprocessor(0x3911d1, 0x3911d1 + image.ROWS[0x3911d1]['n'])
    if not exact:
        raise Different('the angles come from an instruction that the emulator cannot do as exactly as the original; an x86 is needed')
    for bits in range(1, 13):
        for case in range(400 if bits < 4 else 20 if bits < 9 else 5):
            o.forget()
            kind = KINDS[case % len(KINDS)]
            data = floats(r, 2 << bits, kind)
            # At no multiple of 16 the original calls fourier_transform. That is no assembly, and its last bits are others; but two numbers alone
            # stay as they are only at a multiple of 16.
            for at in (0, 4 * r.randint(1, 3)):
                values, (room, place) = o.place(data, at), memory_at(data, at)
                o.call(0x3911d1, values, bits, pops=8)
                f(place, bits)
                theirs, mine = o.read(values, len(data)), ctypes.string_at(place, len(data))
                what = f'{1 << bits} numbers {at} bytes behind a multiple of 16, {kind}'
                if not at or bits == 1:
                    same_floats(0x3911d1, 'fourier_transform_sse', theirs, mine, what)
                elif kind != 'edge':
                    a, b = unpack(theirs), unpack(mine)
                    if max(abs(x - y) for x, y in zip(a, b)) > 2e-6 * max(map(abs, a)):
                        raise Different(f'fourier_transform_sse (3911d1) {what}: more than the last bits differ')


def output(o, c):
    """Hand out each block in one or more calls. During the overlap request multiples of 16, including zero.
    If a partial group remains in the overlap, the original calls write_samples with the count so far."""
    r = generator('output')
    write = c.function('stereo_write_samples_16', c_int, c_void_p, c_void_p, c_void_p)
    for case in range(400):
        o.forget()
        half = 16 * r.randint(1, 8)
        rise_end = half + 16 * r.randint(0, half // 16)
        fall_begin = r.randint(rise_end, 2 * half)
        size = r.choice((30.0, 3000.0, 40000.0, 5e9))
        # also exact halves, and the ends of the range
        special = (0.5, 1.5, 2.5, -0.5, -1.5, 32766.5, 32767.5, -32768.5, 32768.0, 2147483648.0, -2147483648.0, float('inf'), float('nan'))
        output_ = [struct.pack(f'<{half}f', *(r.choice(special) if case % 4 == 0 and r.random() < 0.5 else r.uniform(-size, size)
                                              for _ in range(half))) for _ in range(2)]
        window = struct.pack('<f', 1.0) * (rise_end + 4) if case % 8 == 0 else floats(r, rise_end + 4, 'small')
        overlap = struct.pack(f'<{2 * rise_end + 2}H', *(r.getrandbits(16) for _ in range(2 * rise_end + 2)))
        signs = [struct.pack(f'<{rise_end // 16 + 2}H', *(r.getrandbits(16) for _ in range(rise_end // 16 + 2))) for _ in range(2)]

        # the original's records
        codec, channels = o.place(bytes(CODEC_SIZE)), o.place(bytes(2 * CHANNEL_SIZE))
        places = [o.place(x + bytes(64), 4 * r.randrange(4)) for x in output_]
        their_window, their_overlap, their_signs = o.place(window), o.place(overlap), [o.place(x) for x in signs]
        fields = {0x58: struct.pack('<H', 2), 0xa0: struct.pack('<i', half), 0x390: struct.pack('<i', rise_end), 0x394: struct.pack('<i', fall_begin),
                  0x3a0: struct.pack('<I', channels)}
        at_window = next_window_field()
        fields[at_window] = struct.pack('<I', their_window)
        for offset, value in fields.items():
            o.write(codec + offset, value)
        for i in range(2):
            o.write(channels + i * CHANNEL_SIZE + 0x38, struct.pack('<HHIII', 0, 0, places[i], their_overlap + 2 * i, their_signs[i]))
            o.write(channels + i * CHANNEL_SIZE + 0x48, struct.pack('<I', their_overlap + 2 * i))

        # those of the C version
        keep = [memory_of(x + bytes(64)) for x in output_], memory_of(window), memory_of(overlap), [memory_of(x) for x in signs]
        ours = Codec(half, rise_end, fall_begin, ctypes.addressof(keep[1]))
        for i in range(2):
            place = ctypes.addressof(keep[2]) + 2 * i
            ours.channels[i] = Channel(ctypes.addressof(keep[0][i]), place, ctypes.addressof(keep[3][i]), place, 0)

        while ours.channels[0].position < fall_begin:
            position = ours.channels[0].position
            wanted = 0 if r.random() < 0.05 else 16 * r.randint(1, 6) if position < rise_end else r.randint(1, 70)
            result, count = o.place(b'\x77' * (4 * wanted + 16)), o.place(struct.pack('<h', wanted))
            mine, my_count = memory_of(b'\x77' * (4 * wanted + 16)), c_int16(wanted)
            what = f'half {half}, to {rise_end}, from {fall_begin}, at {position}, {wanted} wanted, up to {size}'
            same(0x38ea85, 'stereo_write_samples_16', o.call(0x38ea85, codec, result, count, 0, pops=16),
                 write(ctypes.byref(ours), mine, ctypes.byref(my_count)), what)
            same(0x38ea85, 'stereo_write_samples_16', (o.read(count, 2), o.read(result, 4 * wanted + 16)), (bytes(my_count), bytes(mine)), what)
            for i in range(2):
                theirs = struct.unpack('<h', o.read(channels + i * CHANNEL_SIZE + 0x38, 2))[0], \
                    struct.unpack('<I', o.read(channels + i * CHANNEL_SIZE + 0x3c, 4))[0] - places[i], \
                    struct.unpack('<I', o.read(channels + i * CHANNEL_SIZE + 0x48, 4))[0] - their_overlap
                channel = ours.channels[i]
                same(0x38ea85, 'stereo_write_samples_16', theirs, (channel.position, channel.output_next - ctypes.addressof(keep[0][i]),
                                                                   channel.overlap_next - ctypes.addressof(keep[2])), what)
            same(0x38ea85, 'stereo_write_samples_16', struct.unpack('<I', o.read(codec + at_window, 4))[0] - their_window,
                 ours.rising_window - ctypes.addressof(keep[1]), what)


def next_window_field():
    """Where the header says that s_codec::rising_window stands."""
    import os
    import re
    header = open(os.path.join(image.ROOT, 'include', 'wmadec_lib.h'), encoding='utf-8').read()
    return int(re.search(r'\*rising_window;\s*// (0x[0-9a-f]+)', header)[1], 16)


GROUPS = [transform, output]
