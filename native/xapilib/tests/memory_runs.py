"""Runs of the base library: memory in heaps, in pages and for the chips."""
import random
import struct

from base_console import COMMIT_FOR_HEAP, last_error, run
from beside import VARIABLES

WITH_EXCEPTION, ZEROS, IN_PLACE = 4, 8, 0x10           # flags of a heap
WITHOUT_LOCK, GROWABLE, CHECK_FREED = 1, 2, 0x40
WITH_VALUE, WITH_FLAG = 0x100, 0x200                   # the heap keeps a number of the caller with the block, or a bit
TAG = 5 << 18                                          # a number that groups blocks
NOTHING_FREE = 0xc0000017                              # a status of the kernel: no memory
NO_MEMORY, WRONG_ADDRESS = 8, 487                      # errors
COMMIT, RESERVE, DECOMMIT, RELEASE, ANY = 0x1000, 0x2000, 0x4000, 0x8000, 0xffffffff
READ_AND_WRITE = 4                                     # a protection
PAGE = 0x1000


class HeapUser:
    """A game that asks a heap for memory, writes into it, changes sizes and gives memory back, in a random row."""

    def __init__(self, g, heap, seed, sizes, flags):
        self.g, self.heap, self.random, self.sizes, self.flags = g, heap, random.Random(seed), sizes, flags
        self.blocks = {}                               # address -> what the game has written there

    def size(self):
        return self.random.randrange(self.random.choice(self.sizes) + 1)

    def fill(self, address, kept, size):
        """Looks whether the block still begins with what was in it, and fills it anew."""
        self.g.expect('the content of a block is lost', self.g.memory.read(address, len(kept)) == kept)
        others = [other for other in self.blocks if other < address + size and address < other + len(self.blocks[other])]
        self.g.expect('two blocks lie over each other', not others)
        self.blocks[address] = bytes([self.random.randrange(1, 256)]) * size
        self.g.memory.write(address, self.blocks[address])

    def ask(self):
        size, flags = self.size(), self.random.choice(self.flags)
        address = self.g.call('RtlAllocateHeap', self.heap, flags, size)
        if address:
            self.g.expect('a block does not begin at a multiple of 16', address % 16 == 0)
            self.fill(address, bytes(size) if flags & ZEROS else b'', size)
        return address

    def change(self):
        if self.blocks:
            address, size, flags = self.random.choice(list(self.blocks)), self.size(), self.random.choice((*self.flags, IN_PLACE))
            now = self.g.call('RtlReAllocateHeap', self.heap, flags, address, size)
            if now:
                self.fill(now, self.blocks.pop(address)[:size], size)

    def give_back(self):
        if self.blocks:
            address = self.random.choice(list(self.blocks))
            del self.blocks[address]
            self.g.expect('a block cannot be given back', self.g.call('RtlFreeHeap', self.heap, 0, address) == 1)

    def look(self):
        if self.blocks:
            address = self.random.choice(list(self.blocks))
            self.g.expect('a block has another size', self.g.call('RtlSizeHeap', self.heap, 0, address) == len(self.blocks[address]))

    def go_on(self, steps):
        for _ in range(steps):
            what = self.random.random()
            (self.ask if what < 0.45 else self.change if what < 0.62 else self.look if what < 0.67 else self.give_back)()

    def give_all_back(self):
        while self.blocks:
            self.give_back()


@run
def heap_in_a_random_row(g):
    """A heap as a game has one, without a lock. With some of its blocks it keeps a number of the caller, or a flag."""
    heap = g.call('HeapCreate', WITHOUT_LOCK, 0x8000, 0)
    g.expect('there is no heap', heap != 0)
    user = HeapUser(g, heap, 5, (60, 600, 3000), (0, ZEROS, WITH_VALUE, WITH_FLAG, WITH_VALUE | WITH_FLAG))
    user.go_on(160)
    user.give_all_back()
    user.go_on(50)
    block = g.call('RtlAllocateHeap', heap, 0, 100)
    g.expect('it is given back', g.call('RtlReAllocateHeap', heap, 0, block, 0) == block and g.call('RtlSizeHeap', heap, 0, block) == 0)
    g.expect('the heap stays', g.call('HeapDestroy', heap) == 1)


def parameters(commit=0, direct=0, first=0, reserve=0):
    """Settings for RtlCreateHeap (s_heap_parameters). All limits are low: a new segment has 128 KB, of which a page is usable at once, and both
    thresholds for returning pages are one page. commit: the caller's function that makes memory usable; direct: longer blocks come straight from
    the kernel; first and reserve: what of the caller's memory is usable at once, and how much there is."""
    return struct.pack('<12I', 0x30, 0x20000, PAGE, PAGE, PAGE, 0, direct, first, reserve, commit, 0, 0)


def use_and_destroy(g, heap, seed, sizes, flags=(0, ZEROS), steps=120):
    """A game uses a heap in a random row, and gives it back with some blocks still in it."""
    g.expect('there is no heap', heap != 0)
    user = HeapUser(g, heap, seed, sizes, flags)
    user.go_on(steps)
    user.give_all_back()
    user.go_on(steps // 4)
    g.expect('it cannot be destroyed', g.call('RtlDestroyHeap', heap) == 0)


@run
def heap_with_low_limits(g):
    """A heap that gets memory from the kernel and gives it back all the time. Blocks above 12 KB come straight from the kernel, with a record in which the
    caller can keep a number and a tag."""
    heap = g.call('RtlCreateHeap', GROWABLE, 0, 0x10000, 0, 0, parameters(direct=0x3000))
    use_and_destroy(g, heap, 7, (200, 5000, 12000, 40000), (0, ZEROS, WITH_VALUE, WITH_FLAG | ZEROS, TAG, WITH_VALUE | TAG), 300)


@run
def heap_that_gives_much_back(g):
    """Three heaps that grow and shrink by many pages: two with low limits, and one that may take half a megabyte, with blocks that have memory of their own."""
    use_and_destroy(g, g.call('RtlCreateHeap', GROWABLE, 0, 0x10000, 0, 0, parameters()), 123, (4000, 12000), steps=500)
    use_and_destroy(g, g.call('RtlCreateHeap', GROWABLE, 0, 0x10000, 0, 0, parameters(direct=0x3000)), 104, (3000, 9000), steps=500)
    use_and_destroy(g, g.call('HeapCreate', 0, 0x1000, 0x80000), 206, (60, 3000, 9000, 400000), steps=500)


@run
def heap_without_memory(g):
    """The kernel has no more memory for a heap, a piece later each time: while it is made, while it grows, and while a block becomes longer. The game gets 0, or
    an exception if it has asked for that."""
    def work():
        heap = g.call('RtlCreateHeap', GROWABLE, 0, 0x10000, 0, 0, parameters(direct=0x3000))
        if heap:
            blocks = [g.call('RtlAllocateHeap', heap, 0, size) for size in (100, 0x2800, 0x2800, 0x9000, 0x2800, 0x2800, 0x2800)]
            for block in filter(None, blocks):
                g.call('RtlReAllocateHeap', heap, 0, block, 0x2c00)
            if blocks[0]:
                for size in 0x9000, 0x100:
                    g.call('RtlReAllocateHeap', heap, 0, blocks[0], size)
            g.call('RtlDestroyHeap', heap)
    g.expect('it takes no memory', g.run_out_of_memory(work) > 5)
    heap = g.call('HeapCreate', 0, 0x1000, 0x10000)
    block = g.call('RtlAllocateHeap', heap, 0, 0x4000)
    for name, *arguments in (('RtlAllocateHeap', heap, WITH_EXCEPTION, 0x20000), ('RtlReAllocateHeap', heap, WITH_EXCEPTION, block, 0x20000),
                             ('RtlReAllocateHeap', heap, 0, block, 0x20000), ('RtlReAllocateHeap', heap, 0, 0, 100), ('RtlAllocateHeap', heap, 0, 0xfffffff8),
                             ('RtlAllocateHeap', heap, WITH_EXCEPTION, 0xfffffff8), ('RtlFreeHeap', heap, 0, 0)):
        g.call(name, *arguments)
    # and there is none for the records of the holes that freed blocks leave
    heap = g.call('RtlCreateHeap', GROWABLE, 0, 0x100000, 0, 0, parameters())
    blocks = [g.call('RtlAllocateHeap', heap, 0, 0x2800) for _ in range(60)]
    g.kernel.rooms = 0
    for block in blocks[::2]:
        g.call('RtlFreeHeap', heap, 0, block)
    g.kernel.rooms = None
    g.expect('it cannot be destroyed', g.call('RtlDestroyHeap', heap) == 0)


@run
def heap_with_long_neighbors(g):
    """Two freed blocks side by side that are too long together for one: a block has 1,044,480 bytes at most. Then a part of the first one is taken, or the
    block in front grows into it, or a block that stands in its place shrinks. What is left over joins with the second one: into one block if that is short
    enough now, else into two others."""
    keep, most, unit = 0x1000000, 0xff00, 16               # `most`: the longest block, in units of 16 bytes

    def lay_out(what, rest, length, behind):
        """rest: how much is left over; length: of the second block; behind: whether a block in use follows it. Without that it is the last one."""
        heap = g.call('RtlCreateHeap', GROWABLE, 0, 0x300000, 0, 0, struct.pack('<12I', 0x30, 0x300000, PAGE, keep, keep, 0, 0x7f000, 0, 0, 0, 0, 0))

        def ask(units):
            """Asks for a block that takes so many units, one of them for its head."""
            block = g.call('RtlAllocateHeap', heap, 0, (units - 1) * unit)
            g.expect('there is no memory', block != 0)
            return block

        def change(block, units):
            g.expect('it has moved', g.call('RtlReAllocateHeap', heap, IN_PLACE, block, (units - 1) * unit) == block)
        front, first = ask(0x300), ask(0x200)
        second = [ask(units) for units in (0x7800, 0x7800, length - 0xf000)]
        blocks = [front, ask(0x20)] if behind else [front]
        for block in [*second, first][:3 if what == 'shrink' else 4]:
            g.call('RtlFreeHeap', heap, 0, block)
        if what == 'take':
            blocks.append(ask(0x200 - rest))
            g.expect('it is another place', blocks[-1] == first)
        elif what == 'grow':
            change(front, 0x500 - rest)
        else:
            change(first, 0x200 - rest)
            blocks.append(first)
        blocks += [ask(units) for units in (0x7000, 0x6000, 0x80)]
        for block in blocks:
            g.call('RtlFreeHeap', heap, 0, block)
        g.expect('it cannot be destroyed', g.call('RtlDestroyHeap', heap) == 0)
    for what, least in ('take', 2), ('grow', 3), ('shrink', 2):
        lay_out(what, least, most + 1 - least, True)       # a single unit too long: no block may have only one
        for length in most, most - 1, most - 0x40, most - 0x1f0:      # two blocks come of it, or one, which may be the longest one
            for behind in True, False:
                lay_out(what, 0x40, length, behind)


@run
def heap_in_memory_of_the_game(g):
    """Heaps in memory that the game brings: a part of it usable already, with a lock of the game; only reserved; and with a function of the game that makes
    more of it usable."""
    lock = g.place(bytes(0x1c))
    g.kernel.RtlInitializeCriticalSection(lock)
    for first, lock in ((0x8000, lock), (0, 0)):
        base = g.call('VirtualAlloc', 0, 0x40000, RESERVE, READ_AND_WRITE)
        if first:
            g.call('VirtualAlloc', base, first, COMMIT, READ_AND_WRITE)
        use_and_destroy(g, g.call('RtlCreateHeap', 0, base, 0x40000, 0, lock, 0), 8, (100, 3000, 30000), steps=80)
        g.expect('the memory is not there anymore', g.call('VirtualFree', base, 0, RELEASE) == 1)
    base, asked = g.call('VirtualAlloc', 0, 0x20000, RESERVE | COMMIT, READ_AND_WRITE), []

    def commit(heap, address, size):
        asked.append(g.memory.read32(size))
        return NOTHING_FREE if g.memory.read32(address) + asked[-1] > base + 0x18000 else 0
    settings = parameters(commit=g.function(COMMIT_FOR_HEAP, commit), first=0x4000, reserve=0x20000)
    use_and_destroy(g, g.call('RtlCreateHeap', 0, base, 0, 0, 0, settings), 9, (100, 3000, 30000), steps=80)
    g.expect(f'the heap has asked for {asked}', len(asked) > 5)
    # of which so little is usable at once that it ends within the heap's own record, or just behind it
    for first in range(0x400, 0x800, 8):
        heap = g.call('RtlCreateHeap', 0, base, 0, 0, 0, parameters(commit=g.function(COMMIT_FOR_HEAP, commit), first=first, reserve=0x10000))
        g.expect(f'with {first} bytes', not heap or g.call('RtlAllocateHeap', heap, 0, 100) != 0)


@run
def heaps_that_are_refused(g):
    """What RtlCreateHeap does not take: a lock for a heap without locks, the caller's function without the caller's memory or with sizes that cannot be, memory
    that does not begin with a page, and memory that nobody has reserved. A record of another length counts as none."""
    base, commit = g.call('VirtualAlloc', 0, 0x10000, RESERVE | COMMIT, READ_AND_WRITE), g.function(COMMIT_FOR_HEAP, lambda heap, address, size: 0)
    lock = g.place(bytes(0x1c))
    for flags, place, use_lock, settings in (
            (WITHOUT_LOCK, 0, lock, 0), (0, 0, 0, parameters(commit=commit, first=0x1000, reserve=0x2000)),
            (0, base, 0, parameters(commit=commit, reserve=0x2000)), (0, base, 0, parameters(commit=commit, first=0x2000)),
            (0, base, 0, parameters(commit=commit, first=0x2000, reserve=0x1000)),
            (GROWABLE, base, 0, parameters(commit=commit, first=0x1000, reserve=0x2000)), (0, base + 0x100, 0, 0), (0, 0x100000, 0, 0)):
        g.expect(f'there is a heap at {place:x} with flags {flags:x}', g.call('RtlCreateHeap', flags, place, 0x10000, 0, use_lock, settings) == 0)
    g.expect('there is no heap', g.call('RtlCreateHeap', 0, 0, 0, 0x3000, 0, struct.pack('<12I', 0x2c, *[1] * 11)) != 0)
    g.expect('no heap is destroyed', g.call('RtlDestroyHeap', 0) == 0)


@run
def heap_for_debugging(g):
    """With the two bits for debugging, which no function here sets, a heap has records for tags, and a flag that freed blocks are not to be joined."""
    g.memory.write32(VARIABLES['g_heap_debug_flags'], 0x800 | 0x200000)
    use_and_destroy(g, g.call('RtlCreateHeap', GROWABLE, 0, 0, 0, 0, 0), 10, (40, 900, 5000), (0, ZEROS, TAG))
    # and with a flag of the heap itself freed memory is filled, and looked at before it is used again
    use_and_destroy(g, g.call('RtlCreateHeap', GROWABLE | CHECK_FREED, 0, 0x10000, 0, 0, parameters()), 123, (4000, 12000), steps=300)


@run
def memory(g):
    """Memory of the heap that belongs to the program, and of the function that a game takes for all its memory if it has none of its own."""
    heap = g.call('GetProcessHeap')
    block = g.call('LocalAlloc', 0x40, 100)            # 40: zeros
    g.expect('it is not empty', g.memory.read(block, 100) == bytes(100) and g.call('RtlSizeHeap', heap, 0, block) == 100)
    g.expect('it stays', g.call('LocalFree', block) == 0 and g.call('LocalFree', g.call('LocalAlloc', 0, 0)) == 0)
    g.expect('it was given back already', g.call('HeapFree', heap, 0, 0) == 1)
    # attributes: 80000000 is memory for the chips, bits 24 to 27 its alignment as a power of 2
    for attributes in (0, 0x40000000, 0x80000000, 0x8c000000, 0x81000000):
        block = g.call('XMemAllocDefault', 5000, attributes)
        g.expect(f'there is no memory with {attributes:x}', block != 0)
        g.memory.write(block, b'\x11' * 5000)
        g.call('XMemFreeDefault', block, attributes)
    block = g.call('XMemAllocDefault', 5000, 0xc0000000)            # memory for the chips, and all zeros
    g.expect('something is left of the last one', g.memory.read(block, 5000) == bytes(5000))
    g.kernel.rooms = 0
    g.expect('there is memory', g.call('LocalAlloc', 0, 0x90000) == 0 and g.call('HeapCreate', 0, 0, 0) == 0 and last_error(g) == NO_MEMORY)
    g.expect('there is memory for the chips', g.call('XMemAllocDefault', 5000, 0x80000000) == 0)


@run
def virtual_memory(g):
    """A range of addresses is reserved, and pages of it are used and given back."""
    base = g.call('VirtualAlloc', 0, 0x50000, RESERVE, READ_AND_WRITE)
    page = g.call('VirtualAlloc', base + 0x3010, 100, COMMIT, READ_AND_WRITE)
    g.expect('it is another page', page == base + 0x3000 and g.memory.read(page, PAGE) == bytes(PAGE))
    g.memory.write(page, b'used')
    g.expect('more is not usable', g.call('VirtualAlloc', base + 0x2000, 0x3000, COMMIT, READ_AND_WRITE) == base + 0x2000 and g.memory.read(page, 4) == b'used')
    g.expect('it is not usable', not g.call('IsBadReadPtr', page, 0x2000) and not g.call('IsBadWritePtr', page, 10) and not g.call('IsBadCodePtr', page))
    g.expect('nothing is usable at 0', g.call('IsBadReadPtr', 0, 1) and g.call('IsBadWritePtr', 0, 1) and not g.call('IsBadReadPtr', 0, 0))
    g.expect('a range over the end is usable', g.call('IsBadReadPtr', 0xfffffff0, 0x100) and g.call('IsBadWritePtr', 0xfffffff0, 0x100))
    g.expect('pages stay', g.call('VirtualFree', base + 0x3000, PAGE, DECOMMIT) == 1)
    g.expect('a part cannot be released', g.call('VirtualFree', base, PAGE, RELEASE) == 0)
    g.expect('it stays', g.call('VirtualFree', base, 0, RELEASE) == 1)
    g.expect('it is still there', g.call('VirtualFree', base, 0, RELEASE) == 0 and last_error(g) == WRONG_ADDRESS)
    g.expect('nothing is something', g.call('VirtualAlloc', 0, 0, COMMIT, READ_AND_WRITE) == 0)
    whole = g.call('VirtualAlloc', 0, 0x2000, COMMIT | RESERVE, READ_AND_WRITE)
    g.expect('there is none', whole != 0 and g.call('VirtualFree', whole, 0, RELEASE) == 1)
    status = g.place([0x20] + [0] * 7)
    g.call('GlobalMemoryStatus', status)
    size, _, total, free, *_ = struct.unpack('<8I', g.memory.read(status, 0x20))
    g.expect('how much there is', size == 0x20 and 0 < free < total == 64 << 20)


@run
def physical_memory(g):
    """Memory for the chips: anywhere, at an address, and between two addresses."""
    anywhere = g.call('XPhysicalAlloc', 5000, ANY, 0x8000, READ_AND_WRITE)
    g.expect('its alignment', anywhere != 0 and anywhere % 0x8000 == 0)
    g.expect('it is somewhere else', g.call('XPhysicalAlloc', 0x3000, 0x200000, 0, READ_AND_WRITE) & 0xfffffff == 0x200000)
    g.expect('it is given twice', g.call('XPhysicalAlloc', 0x1000, 0x201000, 0, READ_AND_WRITE) == 0 and last_error(g) == NO_MEMORY)
    between = g.call('XPhysicalAllocEx', 0x10000, 0x200000, 0x2fffff, 0x10000, READ_AND_WRITE)
    g.expect('it is not between', between & 0xfffffff == 0x210000)
    g.expect('it does not fit', g.call('XPhysicalAllocEx', 0x10000, 0x200000, 0x20ffff, 0, READ_AND_WRITE) == 0)
    g.call('XPhysicalProtect', between, 0x2000, 2)
    g.call('XPhysicalProtect', between, 0, 2)
    for block in (anywhere, between):
        g.call('XMemFreeDefault', block, 0x80000000)

