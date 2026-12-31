"""Puts into words what the two chips of the title's console were told: the entries G and S of its log."""
import struct

from chip_words import words_of
from test_dsound import ADDRESSES, NAMES

HIGHEST = 0xe0000000                              # the top bits of a register's address, which have no room in the entry


def graphics_entries(data):
    """What the graphics chip was told since the last retrace, as native/title/console/graphics_log.c writes it down: entries for words_of()."""
    words, at = struct.unpack(f'<{len(data) // 4}I', data), 0
    while at < len(words):
        news, *rest = words[at:at + 4]
        if news == 1:
            entry, size = ('register', *rest), 4
        elif news == 2:
            kind, method, count = rest
            entry, size = ('command', kind, method, bool(count & 1), words[at + 4:at + 4 + (count >> 1)]), 4 + (count >> 1)
        elif news == 3:
            entry, size = ('jump', rest[0]), 2
        else:
            entry, size = ('retrace',), 1
        yield entry
        at += size


def graphics(data):
    """The same in words."""
    return (line.strip() for entry in graphics_entries(data) for line in words_of(entry))


def sound(data):
    """What the sound chip was told since then, as devices_tell in native/title/console/devices.cpp writes it down."""
    frames, checksum, _, *writes = struct.unpack(f'<{len(data) // 4}I', data)
    yield f'{frames} frames of sound were made, check sum {checksum:08x}'
    for place, value in zip(writes[::2], writes[1::2]):
        address = place >> 3 | HIGHEST
        yield f'{NAMES.get(address, hex(address))} = {value:#x}'


def sound_without_addresses(data):
    """The entry of the sound chip without the writes that give it an address of memory. How many there are hangs on where a page ends."""
    frames, checksum, _, *writes = struct.unpack(f'<{len(data) // 4}I', data)
    left = [word for pair in zip(writes[::2], writes[1::2]) if pair[0] >> 3 | HIGHEST not in ADDRESSES for word in pair]
    return struct.pack(f'<{len(left) + 3}I', frames, checksum, len(left) // 2, *left)


DEVICES = {'G': ('the graphics chip', graphics), 'S': ('the sound chip', sound)}
