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
PHYSICAL, HEAP, STACKS, PROCESSOR = (0x80000000, 0x4000000), (0x2000000, 0x1000000), (0xb1000000, 32 * 0x40000), (0x3fde0000, 0x1000)
# The stacks lie where few numbers and no texts point to, because Sameness looks for such addresses in all that changes
EXECUTABLE = 0x10000, 0x1000                           # the header of the running program
REGIONS = PHYSICAL, HEAP, STACKS, PROCESSOR, EXECUTABLE
STACK_SIZE, STORAGE = 0x40000, 0x1000                   # of each thread; and the upper end of it, where the console keeps the variables of the thread
GAME = HEAP[0] + HEAP[1] // 2                          # from here on the heap belongs to the game
CALLBACKS = 0x1f00000                                  # functions of the game, 16 bytes each
KERNEL = 0x3fff0100                                    # each function of the kernel gets 16 bytes from here on in the emulator
IN_THE_FILE = 0x10000                                   # each region begins at a multiple of this in the shared file, see console.h
NEAR = 32                                              # bytes on each side of a byte that decide what Sameness.of makes of it, see there
SEEN_BY_CHIPS = 0x40000000                             # a bit of the physical addresses of what is not in PHYSICAL, see SystemKernel.physical


class Memory:
    """further: regions with variables, or memory that a chip has, (address, size) for each. file: an open file with all of it, or None for memory that
    nobody else sees. mirrors: addresses at which PHYSICAL is there once more."""

    def __init__(self, further, file=None, mirrors=()):
        self.regions, at = [], 0
        for address, size in [*REGIONS, *further]:
            self.regions.append((address, address + size, at - address))
            at += -(-size // IN_THE_FILE) * IN_THE_FILE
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

    def has(self, address, size):
        """Whether all of this is memory of the console."""
        return self.place(address, size) is not None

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

    def room_from(self, address):
        """How many bytes from here on are surely there, if this one is."""
        return 0x1000 - address % 0x1000

    def physical(self, address):
        """The address that a chip knows a byte by. Of all memory but the one in one piece two pages change places, so that nobody can count on the page behind
        another one."""
        return address - PHYSICAL[0] if PHYSICAL[0] <= address < sum(PHYSICAL) else (address ^ 0x1000) | SEEN_BY_CHIPS

    def virtual(self, address):
        """The other way round."""
        return (address & ~SEEN_BY_CHIPS) ^ 0x1000 if address & SEEN_BY_CHIPS else address + PHYSICAL[0]

    def view(self, start, end):
        """The bytes that are compared between two addresses. Only what lies in one region."""
        place = self.place(start)
        return self.bytes[place:place + end - start]

    def raw(self, start, end):
        """If this is equal to what it was, so are all variables between the two addresses, which lie in one region."""
        return self.view(start, end)

    # With 32 bits an address of the program is the address of the console, and so is each value in a message. whole_addresses.py has these for 64 bits,
    # where they differ, and says more about each

    def claim(self, address, size):
        """From now on a new block lies there."""

    def holds_address(self, address):
        """A block of the game is there for an address, which the library will write."""

    def holds(self, address, record):
        """A block has a record with this name at its front. In memory that a chip reads the game has to say so, and to leave room for a longer one."""

    def holds_parts(self, address, parts):
        """The library has cut a piece of memory for itself, in which these things lie one behind the other: (name of a record, how many), or (None, so many
        bytes) for others. Where each lies is counted in the program, so its number is another one than on the console, where the pieces are shorter."""

    def holds_records(self, address, size, record):
        """The library has got a block of this size for records of this kind, or for one. In front of a row the compiler may keep their number."""

    def record_words(self, address, record, count):
        """The first numbers of 32 bits of a record, as the console has it, of which nobody has said before that it lies there."""
        return self.words(address, count)

    def size_of(self, record, size):
        """The size of a record on the console, for that in the program."""
        return size

    def address(self, number):
        """The address in the program for one of the console."""
        return number

    def number(self, address):
        """The other way round."""
        return address

    def arguments(self, function, numbers):
        """The values with which the program calls a function of the library."""
        return numbers

    def result(self, function, value):
        """What such a function has returned, for the console."""
        return value

    def told(self, thread, function, values):
        """The arguments with which the library calls a function of the kernel, for the console."""
        return values

    def answer(self, thread, function, number):
        """What the library gets for that."""
        return number

    def read32(self, address):
        return struct.unpack_from('<I', self.bytes, self.at(address, 4))[0]

    def write32(self, address, value):
        struct.pack_into('<I', self.bytes, self.at(address, 4), value & 0xffffffff)

    def write_size(self, address, value):
        """Writes a number that is as long as an address, such as a SIZE_T."""
        self.write32(address, value)

    def read16(self, address):
        return struct.unpack_from('<H', self.bytes, self.at(address, 2))[0]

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
        ends = {address >> 24 for address in (STACKS[0], STACKS[0] | SEEN_BY_CHIPS, *functions)}         # the last of the four bytes of such an address
        self.ends = re.compile(b'[' + b''.join(re.escape(bytes([end])) for end in sorted(ends)) + b']')

    def value(self, value):
        """What stands for a dword."""
        return ON_THE_STACK if self.on_the_stack(value) else self.functions.get(value, value)

    @staticmethod
    def on_the_stack(value):
        return STACKS[0] <= value & ~SEEN_BY_CHIPS < STACKS[0] + STACKS[1]

    def of(self, data):
        """The same for all addresses in some bytes: those of functions at multiples of 4, those on the stack wherever they stand, for the library has records
        whose members lie at odd places. Of two that overlap only one can be meant: a function counts more than the stack, because its address is one of few,
        and else the first one. So what a byte is can hang on the next address, and that on the one after it. NEAR bytes are enough for a long row of these."""
        found = {}                                     # place -> what stands there instead
        places = [match.start() - 3 for match in self.ends.finditer(data) if match.start() > 2]
        words = [(place, int.from_bytes(data[place:place + 4], 'little')) for place in places]
        for place, old in words:
            if place % 4 == 0 and old in self.functions:
                found[place] = self.functions[old].to_bytes(4, 'little')
        for place, old in words:
            if self.on_the_stack(old) and not any(near in found for near in range(place - 3, place + 4)):
                found[place] = ON_THE_STACK.to_bytes(4, 'little')
        if not found:
            return data
        out = bytearray(data)
        for place, new in found.items():
            out[place:place + 4] = new
        return bytes(out)
