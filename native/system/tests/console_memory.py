"""The memory of the made-up console. The test and the program of the native library share it, and the emulator of the original works on it directly, so
that nobody has to ask for its contents.

It also says what two sides may differ in. The kernel gives both the same addresses, and the variables of the library lie at the same places. But a
function has another address in the native library, and a variable on the stack lies elsewhere. `Sameness` turns such an address into one that is the same
for both."""
import mmap
import os
import re
import struct

from entries import ON_THE_STACK  # native/tests/entries.py

# the regions of native/system/console/console.h: address, size
PHYSICAL, HEAP, STACKS, PROCESSOR = (0x80000000, 0x4000000), (0x2000000, 0x1000000), (0xb1000000, 32 * 0x40000), (0x3ffe0000, 0x1000)
# The stacks lie where few numbers and no texts point to, because Sameness looks for such addresses in all that changes
EXECUTABLE = 0x10000, 0x1000                           # the header of the running program
REGIONS = PHYSICAL, HEAP, STACKS, PROCESSOR, EXECUTABLE
STACK_SIZE, STORAGE = 0x40000, 0x1000                   # of each thread; and the upper end of it, where the console keeps the variables of the thread
GAME = HEAP[0] + HEAP[1] // 2                          # from here on the heap belongs to the game
CALLBACKS = 0x1f00000                                  # functions of the game, 16 bytes each
KERNEL = 0x3fff0100                                    # each function of the kernel gets 16 bytes from here on in the emulator
NEAR = 32                                              # bytes on each side of a byte that decide what Sameness.of makes of it, see there


class Memory:
    """further: regions with variables, or memory that a chip has, (address, size) for each. file: an open file with all of it, or None for memory that
    nobody else sees. mirrors: addresses at which PHYSICAL is there once more."""

    def __init__(self, further, file=None, mirrors=()):
        self.regions, at = [], 0
        for address, size in [*REGIONS, *further]:
            self.regions.append((address, address + size, at - address))
            at += size
        self.regions += [(address, address + PHYSICAL[1], -address) for address in mirrors]      # that one comes first in `bytes`
        if file is not None:
            os.ftruncate(file, at)
        self.bytes = mmap.mmap(-1 if file is None else file, at)

    def place(self, address, size=1):
        """Where an address lies in `bytes`, or None if it is not here."""
        for first, end, shift in self.regions:
            if first <= address and address + size <= end:
                return address + shift
        return None

    def at(self, address, size):
        place = self.place(address, size)
        if place is None:
            raise ValueError(f'{address:08x} is no memory of the console')
        return place

    def read(self, address, size):
        place = self.at(address, size)
        return self.bytes[place:place + size]

    def write(self, address, data):
        place = self.at(address, len(data))
        self.bytes[place:place + len(data)] = data

    def read32(self, address):
        return struct.unpack_from('<I', self.bytes, self.at(address, 4))[0]

    def write32(self, address, value):
        struct.pack_into('<I', self.bytes, self.at(address, 4), value & 0xffffffff)

    def write16(self, address, value):
        struct.pack_into('<H', self.bytes, self.at(address, 2), value & 0xffff)

    def read8(self, address):
        return self.bytes[self.at(address, 1)]

    def write8(self, address, value):
        self.bytes[self.at(address, 1)] = value & 0xff

    def words(self, address, count):
        return struct.unpack_from(f'<{count}I', self.bytes, self.at(address, 4 * count))


class Sameness:
    """functions: address of a function on this side -> the one that stands for it on both; empty for the original."""

    def __init__(self, functions):
        self.functions = functions
        self.stack = re.compile(b'(?=(..[\x00-\x7f][' + bytes([STACKS[0] >> 24]) + b']))', re.S)
        self.code = None
        if functions:                                  # the last two of the four bytes of such an address
            third, fourth = (b'[' + b''.join(re.escape(bytes([byte])) for byte in sorted({address >> shift & 0xff for address in functions})) + b']'
                             for shift in (16, 24))
            self.code = re.compile(b'(?=(..' + third + fourth + b'))', re.S)

    def value(self, value):
        """What stands for a dword."""
        if STACKS[0] <= value < STACKS[0] + STACKS[1]:
            return ON_THE_STACK
        return self.functions.get(value, value)

    def of(self, data):
        """The same for all addresses in some bytes, wherever they stand: the library has records whose members do not lie at multiples of 4. Of two that
        overlap only one can be meant: a function counts more than the stack, because its address is one of few, and else the first one. So what a byte is can
        hang on the next address, and that on the one after it. NEAR bytes are enough for a long row of these."""
        found = {}                                     # place -> what stands there instead
        for pattern in (self.code, self.stack):
            for match in pattern.finditer(data) if pattern else ():
                old, place = int.from_bytes(match[1], 'little'), match.start()
                new = self.value(old)
                if new != old and not any(near in found for near in range(place - 3, place + 4)):
                    found[place] = new.to_bytes(4, 'little')
        if not found:
            return data
        out = bytearray(data)
        for place, new in found.items():
            out[place:place + 4] = new
        return bytes(out)
