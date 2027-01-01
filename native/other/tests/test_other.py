"""The heap for the network code, with a source of memory like that of the game and with the usual one, which asks the kernel. After each call the whole memory
of the heap is compared, with all its tables. The last runs are for what else stands in the folder: the default filter of the physics library, and functions
that only hand over."""
import random
import struct

from base_console import BaseConsole, LibraryKernel
from beside import AT, VARIABLES
from runs import Runs, runs_into

RUNS = {}
PAGE = 0x1000                                          # bytes of a page of the source
METHODS = {'heap_make': 0x32a850, 'heap_end': 0x32ac90, 'source_make': 0x329d20,
           **{name: AT['c_front_end::' + name] for name in (
               'new_allocation', 'delete_allocation', 'resize', 'multiple_new', 'multiple_delete', 'new_permanent', 'get_allocation_size', 'is_allocated',
               'contains', 'next_allocation', 'delete_all', 'trim', 'lock_all', 'unlock_all')},
           'source_end': 0x329e10, 'sharelock_make': 0x32fea0, 'sharelock_end': 0x3300d0,
           **{'sharelock_' + name: AT['c_sharelock::' + name] for name in ('wake', 'wait_shared', 'wait_exclusive')},
           'spinlock_make': 0x32ae90, 'spinlock_end': 0x32b070, **{'spinlock_' + name: AT['c_spinlock::' + name] for name in ('wait', 'wake')}}
DELETE_AREA, PAGE_SIZE, NEW_AREA = 30, 31, 32          # numbers of the methods of the game's source of memory
NEW_BLOCK = 33                                         # of a method of the physics library's allocator


class HeapKernel(LibraryKernel):
    also = (*LibraryKernel.also, 'atexit', 'breakpoint', 'signature_file_reset', 'filter_settings_construct', 'accepts_two', 'accepts_child', 'accepts_ray_child')
    caller_takes_off = (*LibraryKernel.caller_takes_off, 'atexit')

    def atexit(self, function):
        """What is to be done when the program ends, which it never does here. For most objects only the original asks: today's compilers have functions of their
        own for it."""

    # ---- functions of the game: that they are called is all

    def breakpoint(self):
        """Stops in the debugger."""

    def signature_file_reset(self):
        """Gives up what was entered for a signature file."""

    def filter_settings_construct(self, this):
        """Makes a record of settings that has none."""

    def accepts_two(self):
        """The default filter: may two bodies touch each other, or a ray and a body?"""

    def accepts_child(self):
        """The same for a body and a part of a shape."""

    def accepts_ray_child(self):
        """The same for a ray and a part of a shape."""


class HeapConsole(BaseConsole):
    kernel = HeapKernel
    addresses = METHODS
    first = 0x379610,                                  # the constructor of the lock for the shared table of pages
    places = {name: 'ecx' + ' stack' * 13 for name in METHODS}         # the object comes in ecx; of the rest each call takes as many as it has
    others = {**BaseConsole.others, 'atexit': AT['atexit'], 'breakpoint': 0x1edf40, 'signature_file_reset': AT['signature_file_reset'],
              'filter_settings_construct': 0x31bc70, 'accepts_two': 0x30d220, 'accepts_child': 0x30d200, 'accepts_ray_child': 0x30d210}
    in_registers = {'filter_settings_construct': ('ecx',)}
    quiet = (*BaseConsole.quiet, 'atexit')
    callbacks = {**BaseConsole.callbacks, DELETE_AREA: 4, PAGE_SIZE: 1, NEW_AREA: 4, NEW_BLOCK: 3}
    leaves_arguments = (*BaseConsole.leaves_arguments, 'havok_construct_default_filter_settings')
    callback_bytes = {DELETE_AREA: [3], NEW_AREA: [3]}
    methods = DELETE_AREA, PAGE_SIZE, NEW_AREA, NEW_BLOCK
    without_result = (*BaseConsole.without_result, 'heap_make', 'heap_end', 'source_make', 'delete_all', 'lock_all', 'unlock_all', 'source_end',
                      'sharelock_make', 'sharelock_end', 'sharelock_wake', 'spinlock_make', 'spinlock_end', 'spinlock_wake', 'havok_construct_default_filter_settings', 'construct_heap_area_source',
                      'destroy_heap_area_source', 'stop_in_debugger')
    one_byte = (*BaseConsole.one_byte, 'delete_allocation', 'multiple_new', 'multiple_delete', 'get_allocation_size', 'is_allocated', 'contains',
                'next_allocation', 'trim', 'sharelock_wait_shared', 'sharelock_wait_exclusive', 'spinlock_wait')


def start(g):
    """Gives the game's source of memory its methods, and starts the base library."""
    g.console.game.update({DELETE_AREA: lambda this, address, size, for_page: g.kernel.free(address & -PAGE),
                           PAGE_SIZE: lambda this: PAGE,
                           NEW_AREA: lambda this, mask, size, for_page: g.kernel.new_block(size, alignment=mask + 1)})
    g.call('XapiInitProcess')


run = runs_into(RUNS, begin=start)


def table(lengths, stack=0, chunk=0):
    """The descriptions of caches: each has the length of its pieces, how many it keeps ready, and the lengths of its chunks and pages. A page is a piece of
    a cache with longer pieces. chunk: the length of all chunks, if it is not the usual one."""
    rows = []
    for length in lengths:
        page = next(page for most, page in ((56, 0x200), (112, 0x400), (224, 0x800), (960, 0x1000), (0xc00, 0x2000), (0x10000, 0x10000)) if length <= most)
        rows += [length, stack if length < 0x2000 else 0, chunk or (0x40 if length < 0x18 else page), page]
    return rows + [0] * 4


SMALL = (4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 896, 960)
# the last one is for all that is longer
LARGE = (0x400, 0x800, 0xc00, 0x1000, 0x1400, 0x1800, 0x1c00, 0x2000, 0x2800, 0x3000, 0x4000, 0x5400, 0x8000, 0x10000, 0x10000)


class Heap:
    """A heap, and what the game has in it. stack: how many pieces each cache keeps ready. usual: with the usual source of memory. small: the descriptions of
    the caches for short pieces, if they are not the usual ones. words: for how many pieces the header of a page has room."""

    def __init__(self, g, seed=0, stack=0, usual=False, shared=False, locks=False, small=None, words=(1, 4, 16, 64)):
        self.g, self.random, self.pieces = g, random.Random(seed), {}
        self.object = g.place(bytes(0x34))
        methods = [g.side.callback(number) for number in (DELETE_AREA, PAGE_SIZE, NEW_AREA)]
        source = g.place([g.place(methods)])
        if usual:
            g.call('source_make', source)
        small, large, vectors = g.place(small or table(SMALL, stack)), g.place(table(LARGE, stack)), g.place([*words, 0])
        # 0x80 recent addresses, looked at from the first call on, 0x400 lists in the table of pages, 256 KB stay in empty pages
        g.call('heap_make', self.object, small, large, 0x80, 0, 0x400, 0x40000, vectors, source, int(stack > 0), int(shared), 4, 0x400, int(locks))
        self.out = g.place(bytes(8))

    def call(self, name, *arguments):
        return self.g.call(name, self.object, *arguments)

    def length(self):
        """A length that the game may want: mostly a short one."""
        return self.random.randrange(self.random.choice((16, 64, 64, 300, 300, 2000, 9000, 40000, 100000)) + 1)

    def keep(self, address, size, zeros=False, kept=b''):
        """Looks at a piece that the heap has given away, and fills it."""
        g, actual = self.g, self.g.memory.read32(self.out)
        g.expect(f'a piece of {size} bytes has {actual}', address != 0 and actual >= size)
        others = [other for other, (length, _) in self.pieces.items() if other < address + actual and address < other + length]
        g.expect('two pieces lie over each other', not others)
        g.expect('its content is lost', g.memory.read(address, len(kept)) == kept)
        g.expect('it is not empty', not zeros or g.memory.read(address, actual) == bytes(actual))
        content = bytes([self.random.randrange(1, 256)]) * min(size, 0x400)
        g.memory.write(address, content)
        self.pieces[address] = actual, content

    def new(self):
        size, zeros = self.length(), self.random.random() < 0.3
        self.keep(self.call('new_allocation', size, self.out, int(zeros)), size, zeros)

    def delete(self):
        if self.pieces:
            address = self.random.choice(list(self.pieces))
            size, content = self.pieces.pop(address)
            self.g.expect('something was written over a piece', self.g.memory.read(address, len(content)) == content)
            self.g.expect('it cannot be freed', self.call('delete_allocation', address, self.random.choice((0, size))) == 1)

    def resize(self):
        if self.pieces:
            address, size = self.random.choice(list(self.pieces)), self.length()
            old, content = self.pieces[address]
            stays = self.random.random() < 0.2             # the old piece stays as it is, and the new one is a copy
            now = self.call('resize', address, size, self.random.choice((1, 64, -64)), self.out, int(stays), int(stays))
            if now:
                if not stays or now == address:
                    del self.pieces[address]
                self.keep(now, size, kept=content[:min(size, len(content))])

    def many(self):
        size, count, zeros = self.random.choice((12, 60, 300, 3000, 50000)), self.random.randrange(1, 9), self.random.random() < 0.3
        addresses, got = self.g.place(bytes(4 * count)), self.g.place([0])
        done = self.call('multiple_new', got, addresses, count, size, self.out, int(zeros))
        self.g.expect('not all were made', done == 1 and self.g.memory.read32(got) == count)
        made = self.g.memory.words(addresses, count)
        for address in made:
            self.keep(address, size, zeros and size < 50000)      # the longest ones are not emptied
        if self.random.random() < 0.5:
            for address in made:
                del self.pieces[address]
            self.g.expect('not all were freed', self.call('multiple_delete', count, addresses, 0) == 1)

    def look(self):
        if self.pieces:
            address, out = self.random.choice(list(self.pieces)), self.out + 4
            size = self.pieces[address][0]
            self.g.expect('its length', self.call('get_allocation_size', address, out) == 1 and self.g.memory.read32(out) == size)
            self.g.expect('it is free', self.call('is_allocated', address, 0) == 1)
            self.g.expect('it is not in the heap', self.call('contains', address + size // 2) == 1)
        self.g.expect('the game itself is in the heap', self.call('contains', self.object) == 0)

    def walk(self):
        """Goes through the heap from piece to piece. All that the game has must come."""
        allocated, at, size, found = self.g.place([0]), self.g.place([0]), self.g.place([0]), {}
        while self.call('next_allocation', allocated, at, size):
            if self.g.memory.read8(allocated):
                found[self.g.memory.read32(at)] = self.g.memory.read32(size)
        self.g.expect('it does not find what the game has', {address: length for address, (length, _) in self.pieces.items()}.items() <= found.items())

    def go_on(self, steps):
        for _ in range(steps):
            what = self.random.random()
            (self.new if what < 0.4 else self.resize if what < 0.5 else self.many if what < 0.55 else self.look if what < 0.6 else self.delete)()

    def end(self):
        self.call('heap_end')
        self.pieces = {}


def random_row(g, seed, **options):
    """A heap in a random row of asking, growing and giving back."""
    before = set(g.kernel.blocks)
    heap = Heap(g, seed, **options)
    heap.go_on(150)
    if not options.get('stack'):
        heap.walk()                                    # pieces that a stack keeps ready count as allocated there
    heap.call('new_permanent', 100)
    g.expect('it gives nothing back', heap.call('trim', 0) == 1)
    heap.go_on(40)
    heap.call('delete_all', 1)
    heap.pieces = {}
    heap.go_on(40)
    heap.end()
    left = set(g.kernel.blocks) - before
    g.expect(f'{len(left)} areas are left', not left)
    g.expect('a heap that has gone gives something', heap.call('new_allocation', 10, 0, 0) == 0)


@run
def heap_with_stacks(g):
    """A random row with a heap that keeps some pieces of each length ready."""
    random_row(g, 2, stack=8)


@run
def exactly_what_is_ready(g):
    """A heap that keeps up to eight pieces ready, and as many deleted ones, gives out some at once: fewer than are ready, exactly these, or more. In between some go
    back one by one."""
    heap, there = Heap(g, 3, stack=8), []
    for _ in range(150):
        count = heap.random.randrange(1, 9)
        addresses = g.place(bytes(4 * count))
        g.expect('not all were made', heap.call('multiple_new', g.place([0]), addresses, count, 60, heap.out, 0) == 1)
        there += g.memory.words(addresses, count)
        for _ in range(heap.random.randrange(min(len(there), 12) + 1)):
            g.expect('it cannot be freed', heap.call('delete_allocation', there.pop(heap.random.randrange(len(there))), 0) == 1)
    heap.end()


@run
def heap_of_the_kernel(g):
    """A random row with the usual source of memory, which asks the kernel."""
    random_row(g, 4, usual=True)


@run
def many_pages(g):
    """So many short pieces that the table of pages has to grow. They go back in another order."""
    heap, count, all_of_them = Heap(g), 700, []
    for _ in range(12):
        addresses = g.place(bytes(4 * count))
        g.expect('not all were made', heap.call('multiple_new', 0, addresses, count, 56, heap.out, 0) == 1)
        all_of_them += g.memory.words(addresses, count)
    g.expect('one was given away twice', len(set(all_of_them)) == 12 * count)
    heap.random.shuffle(all_of_them)
    for i in range(0, len(all_of_them), count):
        g.expect('not all were freed', heap.call('multiple_delete', count, g.place(all_of_them[i:i + count]), 56) == 1)
    heap.walk()
    heap.end()


@run
def small_things(g):
    """What the calls do with nothing."""
    heap = Heap(g, 13)
    piece = heap.call('resize', 0, 40, 0, heap.out, 0, 1)
    g.expect('it is none of the heap', piece != 0 and g.memory.read(piece, 40) == bytes(40))
    g.expect('it has moved', heap.call('resize', piece, 30, 0, heap.out, 0, 0) == piece)
    g.expect('it is long enough', heap.call('resize', piece, 400, 0, heap.out, 0, 0) == 0)
    piece = heap.call('new_allocation', 128, heap.out, 0)
    g.expect('it has moved', heap.call('resize', piece, 64, 65, heap.out, 0, 0) == piece)
    g.expect('it has not moved', heap.call('resize', piece, 64, 64, heap.out, 0, 0) not in (0, piece))
    g.expect('a piece without a length', heap.call('new_allocation', 0, heap.out, 0) != 0 and g.memory.read32(heap.out) == 4)
    g.expect('nothing', heap.call('is_allocated', 0, heap.out) == 1 and heap.call('is_allocated', piece + 4, 0) == 0)
    g.expect('none', heap.call('multiple_delete', 0, heap.out, 0) == 0 and heap.call('new_permanent', PAGE) == 0)
    # and with less than nothing
    g.expect('there is such a length', heap.call('new_allocation', -1, heap.out, 0) == 0 == heap.call('resize', piece, -1, 0, heap.out, 0, 0))
    g.expect('there are some', heap.call('multiple_new', 0, heap.out, 2, -1, 0, 0) == 0 == heap.call('multiple_new', 0, heap.out, -1, 40, 0, 0))
    for stays in 0x20000, 0xffff, -1, -0x20000:        # bytes, of three or more free pages of 0x10000, each for two pieces
        large = [heap.call('new_allocation', 0x8000, heap.out, 0) for _ in range(6)]
        for address in large:
            heap.call('delete_allocation', address, 0)
        g.expect('a piece is lost', heap.call('trim', stays) == 1)
    heap.end()


@run
def no_memory(g):
    """The source has nothing any more, and later it has something again."""
    heap = Heap(g)
    heap.go_on(20)
    g.kernel.rooms = 0
    g.expect('there is an area', heap.call('new_allocation', 100000, 0, 0) == 0)
    while heap.call('new_allocation', 0x4000, heap.out, 0):
        pass
    g.expect('there is a small piece', heap.call('new_allocation', 0x5400, heap.out, 0) == 0)
    g.kernel.rooms = None
    heap.go_on(20)
    heap.end()


@run
def two_heaps(g):
    """Two heaps share a table of pages, so that each can free what the other one has given away."""
    first, second = Heap(g, 10, shared=True), Heap(g, 11, shared=True)
    for heap in (first, second):
        heap.go_on(30)
    for heap, other in ((first, second), (second, first)):
        address, (size, _) = next(iter(other.pieces.items()))
        g.expect('it is not found', heap.call('contains', address) == 1 and heap.call('get_allocation_size', address, heap.out) == 1)
        g.expect('another length', g.memory.read32(heap.out) == size)
        g.expect('it cannot be freed', heap.call('delete_allocation', address, 0) == 1)
        del other.pieces[address]
        other.go_on(20)
    first.end()
    second.go_on(20)
    second.end()


@run
def heaps_with_locks(g):
    """All that a heap can do, when it is made for several threads: each part of it claims its lock and gives it back. Two of them share a table of pages."""
    first, second = Heap(g, 15, stack=4, locks=True, shared=True), Heap(g, 16, stack=4, locks=True, shared=True)
    for turn in range(3):
        for heap in first, second:
            heap.go_on(60)
            heap.walk()
            heap.call('trim', 0)
            g.expect('there is no memory that stays', heap.call('new_permanent', 100) != 0)
    first.call('delete_all', 1)
    first.pieces = {}
    first.go_on(10)
    first.end()
    second.end()


@run
def two_threads(g):
    """A thread has claimed the whole heap for a while; another one, which wants a piece, waits for that."""
    heap = Heap(g, 12, stack=4, locks=True)
    heap.go_on(20)
    got = []

    def other(parameter):
        got.append((yield 'new_allocation', heap.object, 48, 0, 0))
        got.append((yield 'delete_allocation', heap.object, got[0], 0))
    heap.call('lock_all')
    heap.call('lock_all')
    thread = g.call('CreateThread', 0, 0, g.function(1, other), 0, 0, 0)
    g.wait(5)
    g.expect('it has not waited', not got)
    heap.go_on(5)
    heap.call('unlock_all')
    g.wait(5)
    g.expect('it was let in too early', not got)
    heap.call('unlock_all')
    g.expect('it waits forever', g.call('WaitForSingleObject', thread, 1000) == 0)
    g.expect(f'it has got {got}', got[0] != 0 and got[1] == 1)
    heap.end()


@run
def chunks_of_odd_lengths(g):
    """Chunks whose length is no power of two, with a rest that is too short for a piece. So the place of a piece is calculated with a multiplication and a
    division, not with shifts."""
    heap = Heap(g, 14, small=table((20,), chunk=0x68)[:4] + table(SMALL[5:]))
    pieces = [heap.call('new_allocation', 20, heap.out, 0) for _ in range(60)]
    g.expect('no chunk has a rest', {20, 24} <= {b - a for a, b in zip(pieces, pieces[1:])})
    for piece in pieces[::2]:
        g.expect('it is not found', heap.call('is_allocated', piece, 0) == 1 and heap.call('is_allocated', piece + 4, 0) == 0)
        g.expect('it cannot be freed', heap.call('delete_allocation', piece, 0) == 1)
    heap.call('delete_all', 0)
    heap.go_on(30)
    heap.end()


@run
def long_headers(g):
    """The header of each page fills a block. So the table of blocks is full after some thousand pieces, and the heap needs a longer one."""
    heap, count = Heap(g, words=(200,)), 800
    for _ in range(12):
        g.expect('not all were made', heap.call('multiple_new', 0, g.place(bytes(4 * count)), count, 56, heap.out, 0) == 1)
    heap.end()


READERS, WRITERS, TOTAL, WAITING_READERS, WAITING_WRITERS = 4, 8, 0xc, 0x14, 0x1c        # places in c_sharelock


@run
def readers_and_writers(g):
    """The lock for many readers or one writer: threads that find it taken sleep, each until somebody wakes it or until it has waited long enough."""
    lock, got = g.place(bytes(0x20)), []

    def holds(writers, total):
        g.memory.write(lock + WRITERS, struct.pack('<2I', writers, total))

    def waits(name, milliseconds):
        def other(parameter):
            holds(1 + (name == 'exclusive'), 2)        # as the lock counts who comes before it sleeps
            got.append((name, (yield 'sharelock_wait_' + name, lock, milliseconds)))
        g.call('CreateThread', 0, 0, g.function(len(g.console.game) % 19 + 1, other), 0, 0, 0)

    def free():
        holds(0, 0)
        g.call('sharelock_wake', lock)
        g.wait(3)

    g.call('sharelock_make', lock, 10, 2)
    # nobody waits long: at once, or after 5 milliseconds
    for name in ('shared', 'exclusive'):
        holds(1 + (name == 'exclusive'), 2)
        g.expect('it has not given up at once', g.call('sharelock_wait_' + name, lock, 0) == 0)
        waits(name, 5)
        g.wait(10)
        g.expect('it has not given up', got.pop() == (name, 0))
    # whoever has given up is still counted, so the next one who wakes the others wakes nobody
    free()
    free()
    g.expect('somebody is counted', g.memory.words(lock + WAITING_READERS, 1) == g.memory.words(lock + WAITING_WRITERS, 1) == (0,))
    g.call('sharelock_end', lock)
    # a writer comes before two readers, and each call wakes one of them
    g.call('sharelock_make', lock, 10, 2)
    for name in ('shared', 'shared', 'exclusive'):
        waits(name, 0xffffffff)
        g.wait(3)
    g.expect('they do not sleep', not got)
    for i in range(3):
        free()
    g.expect(f'they have come in as {got}', got == [('exclusive', 1), ('shared', 1), ('shared', 1)])
    # more were woken than slept
    g.memory.write32(lock + WAITING_READERS, 0xffffffff)
    g.memory.write32(lock + WAITING_WRITERS, 0xffffffff)
    free()
    # it is free already: nobody has to sleep. And too many readers count as one who writes
    holds(0, 1)
    g.expect('a free lock', g.call('sharelock_wait_shared', lock, 5) == 1 and g.call('sharelock_wait_exclusive', lock, 5) == 1)
    holds(0, 2)
    g.expect('there is no room for the last reader', g.call('sharelock_wait_shared', lock, 0) == 1)
    holds(0, 3)
    g.expect('it is full', g.call('sharelock_wait_shared', lock, 0) == 0)
    g.call('sharelock_end', lock)


@run
def one_at_a_time(g):
    """The lock for one thread: with none, one or several that sleep, each call wakes one of them, and the others go on sleeping. The run claims the lock itself."""
    claimed, waiting = 0xc, 0x10                       # places in c_spinlock
    lock, got = g.place(bytes(0x14)), []

    def other(parameter):
        got.append((yield 'spinlock_wait', lock, 0xffffffff))
    g.call('spinlock_make', lock, 10, 4)
    g.call('spinlock_wake', lock)
    g.expect('it is taken', g.call('spinlock_wait', lock, 0) == 1 and g.memory.read32(lock + claimed) == 1)
    for i in range(3):
        g.call('CreateThread', 0, 0, g.function(i + 1, other), 0, 0, 0)
        g.wait(3)
    g.expect('they do not sleep', not got and g.memory.read32(lock + waiting) == 3)
    for i in range(3):
        g.memory.write32(lock + claimed, 0)
        g.call('spinlock_wake', lock)
        g.wait(3)
        g.expect(f'{len(got)} have come in', len(got) == i + 1 and g.memory.read32(lock + waiting) == 2 - i)
    # one that gives up stays counted; then more were woken than slept, and the next one wakes at once
    g.expect('it has come in', g.call('spinlock_wait', lock, 5) == 0 and g.memory.read32(lock + waiting) == 1)
    for count in 0, -1, -3:
        g.memory.write32(lock + waiting, count & 0xffffffff)
        g.call('spinlock_wake', lock)
        g.expect('another number', g.memory.read32(lock + waiting) == count & 0xffffffff)
    g.call('spinlock_end', lock)


@run
def reports(g):
    """What the heap says of a number that cannot be: a line for the debugger, and an exception, which nobody catches here."""
    for spins, readers in ((0, 1), (1, 0), (1, 0x101), (0, 0)):
        g.call('sharelock_make', g.place(bytes(0x20)), spins, readers)
    lock = g.place(bytes(0x14))
    g.call('spinlock_make', lock, 10, 4)
    g.memory.write32(lock + 0x10, 1)                   # somebody is counted, but there is nothing on which a thread can sleep
    g.call('spinlock_wake', lock)
    Heap(g, small=[0] * 4)                             # no cache for short pieces


@run
def single_functions(g):
    """An object of the heap library that the start of the program constructs, a filter of the physics library that lets everything touch, and two functions that
    only hand over."""
    g.call('construct_heap_area_source')
    g.call('destroy_heap_area_source')
    source = g.place([0])
    g.call('source_make', source)
    g.call('source_end', source)
    # the memory for the filter: what lies there is looked at here, because each compiler has its own tables of virtual functions
    place = 0x83000000
    g.console.game[NEW_BLOCK] = lambda this, size, kind: place
    g.memory.write32(g.variable('g_havok_allocator'), g.place([g.place([*[0] * 4, g.side.callback(NEW_BLOCK), 0])]))
    g.expect('it lies elsewhere', g.call('havok_create_default_filter') == place)
    g.log.append(('result', g.memory.read32(place + 4)))
    for interface in range(8, 0x18, 4):
        methods = g.memory.read32(place + interface)
        g.console.call(struct.unpack('<I', g.side.read(methods, 4))[0], ())
    g.expect('another class', g.call('havok_get_default_filter_type') == VARIABLES['g_havok_default_filter_type'])
    g.call('havok_construct_default_filter_settings', g.place(bytes(4)))
    g.call('stop_in_debugger')
    g.call('signature_file_give_up')


TESTS = Runs('other', RUNS, HeapConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('heap.cpp', 'ABSOLUTE(change) >= minimum_change', 'ABSOLUTE(change) > minimum_change',
     'a piece stays where it is though it grows by as much as the game has said'),
    ('heap_cache.cpp', 'batch < room ? batch : room', 'room', 'a cache takes more pieces at once from its pages than it should'),
    ('heap_bucket.cpp', 'if (address < last->address)', 'if (address < first_page()->address)', 'a page is put in the list where its address does not belong'),
    ('heap_lock.cpp', '\t\t\tif (recursion <= 0)\n', '\t\t\tif (recursion <= 1)\n',
     'a heap that was claimed twice is free after it was given back once'),
    ('heap_bucket.cpp', 'long chunk = offset / chunk_size;', 'long chunk = offset / (chunk_size + 1);',
     'a piece in a chunk of an odd length counts as another one'),
    ('heap_new_pages.cpp', '(table_size > 0 ? table_size : page_size) * 2', '(table_size > 0 ? table_size : page_size) * 4',
     'the table of blocks becomes four times as long'),
    ('heap_sharelock.cpp', 'total > maximum_shared', 'total >= maximum_shared', 'the last reader for whom there is room has to wait'),
    ('heap_failures.cpp', '"*** Software Failure: %s ***\\n"', '"*** Failure: %s ***\\n"', 'the line for the debugger is another one'),
    ('heap_cache.cpp', 'result = multiple_delete(deleted, &actual, deleted_count);\n\t\t\t\tdeleted_count = 0;', 'result = true;\n\t\t\t\tdeleted_count = 0;',
     'pieces that a cache has kept for the next caller are lost when it has too many'),
    ('havok_default_filter.cpp', '#define k_filter_memory_class 0x22', '#define k_filter_memory_class 0x21', 'the allocator is told the wrong use of the memory'),
]
