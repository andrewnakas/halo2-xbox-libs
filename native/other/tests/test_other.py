"""The heap for the network code, with a source of memory like that of the game and with the usual one, which asks the kernel. After each call the whole memory
of the heap is compared, with all its tables."""
import random

from base_console import BaseConsole, LibraryKernel, begin
from beside import AT
from runs import Runs, runs_into

RUNS = {}
PAGE = 0x1000                                          # bytes of a page of the source
METHODS = {'heap_make': 0x32a850, 'heap_end': 0x32ac90, 'source_make': 0x329d20,
           **{name: AT['c_front_end::' + name] for name in (
               'new_allocation', 'delete_allocation', 'resize', 'multiple_new', 'multiple_delete', 'new_permanent', 'get_allocation_size', 'is_allocated',
               'contains', 'next_allocation', 'delete_all', 'trim', 'lock_all', 'unlock_all')}}
DELETE_AREA, PAGE_SIZE, NEW_AREA = 30, 31, 32          # numbers of the methods of the game's source of memory


class HeapKernel(LibraryKernel):
    also = (*LibraryKernel.also, 'atexit')
    caller_takes_off = (*LibraryKernel.caller_takes_off, 'atexit')

    def atexit(self, function):
        """What is to be done when the program ends, which it never does here. Only the original asks: today's compilers have functions of their own for it."""


class HeapConsole(BaseConsole):
    kernel = HeapKernel
    addresses = METHODS
    first = 0x379610,                                  # the constructor of the lock for the shared table of pages
    places = {name: 'ecx' + ' stack' * 13 for name in METHODS}         # the object comes in ecx; of the rest each call takes as many as it has
    others = {**BaseConsole.others, 'atexit': AT['atexit']}
    quiet = (*BaseConsole.quiet, 'atexit')
    callbacks = {**BaseConsole.callbacks, DELETE_AREA: 4, PAGE_SIZE: 1, NEW_AREA: 4}
    callback_bytes = {DELETE_AREA: [3], NEW_AREA: [3]}
    methods = DELETE_AREA, PAGE_SIZE, NEW_AREA
    without_result = (*BaseConsole.without_result, 'heap_make', 'heap_end', 'source_make', 'delete_all', 'lock_all', 'unlock_all')
    one_byte = (*BaseConsole.one_byte, 'delete_allocation', 'multiple_new', 'multiple_delete', 'get_allocation_size', 'is_allocated', 'contains',
                'next_allocation', 'trim')


def start(g):
    """Gives the game's source of memory its methods, and does what the start of a program does."""
    g.console.game.update({DELETE_AREA: lambda this, address, size, for_page: g.kernel.free(address & -PAGE),
                           PAGE_SIZE: lambda this: PAGE,
                           NEW_AREA: lambda this, mask, size, for_page: g.kernel.new_block(size, alignment=mask + 1)})
    begin(g)


run = runs_into(RUNS, begin=start)


# The caches of the heap: the lengths of their pieces, which each program can choose as it likes. The last one is for all that is longer than the one before,
# whose pages have the most that the usual source can give at a multiple of their length, 64 KB
SMALL = (*range(16, 257, 16), *range(320, 961, 64))
LARGE = 0x800, 0x1000, 0x1800, 0x2800, 0x4000, 0x8000, 0x10000, 0x10000
CHUNKS = {16: 0x400, 48: 0x100, 96: 0x140}             # how much of a page is used at once, else all of it; the last two leave a gap behind their pieces


def table(lengths, stack=0):
    """The descriptions of caches: each has the length of its pieces, how many it keeps ready, the length of its chunks, see CHUNKS, and that of its pages. A page
    is a piece of a cache with longer pieces, whose length is a power of 2; it has room for 40 of the shortest pieces, or for 8 longer ones if it can."""
    rows = []
    for length in lengths:
        wanted = length * (40 if length <= 64 else 8)
        page = next((page for page in (*SMALL, *LARGE) if page & page - 1 == 0 and page >= wanted), LARGE[-1])
        rows += [length, stack if length < 0x2000 else 0, CHUNKS.get(length, page), page]
    return rows + [0] * 4


class Heap:
    """A heap, and what the game has in it. stack: how many pieces each cache keeps ready. usual: with the usual source of memory."""

    def __init__(self, g, seed=0, stack=0, usual=False, shared=False, locks=False):
        self.g, self.random, self.pieces = g, random.Random(seed), {}
        self.object = g.place(bytes(0x34))
        methods = [g.side.callback(number) for number in (DELETE_AREA, PAGE_SIZE, NEW_AREA)]
        source = g.place([g.place(methods)])
        if usual:
            g.call('source_make', source)
        small, large, vectors = g.place(table(SMALL, stack)), g.place(table(LARGE, stack)), g.place([1, 2, 4, 8, 0])
        # the smallest tables that the heap takes: 0x80 recent addresses, looked at from the first call on, and 0x400 lists of pages. 0x60000 bytes stay in
        # empty pages. The lengths are multiples of 16 and of 0x800
        g.call('heap_make', self.object, small, large, 0x80, 0, 0x400, 0x60000, vectors, source, int(stack > 0), int(shared), 16, 0x800, int(locks))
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


def rows(seed, **options):
    def heap_run(g):
        before = set(g.kernel.blocks)
        heap = Heap(g, seed, **options)
        heap.go_on(150)
        if not options.get('stack'):
            heap.walk()                                # pieces that a stack keeps ready count as allocated there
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
    heap_run.__name__ = f'heap_{seed}'
    heap_run.__doc__ = 'A heap in a random row of asking, growing and giving back.'
    run(heap_run)


rows(0)
rows(1)
rows(2, stack=8)
rows(3, stack=32, locks=True)
rows(4, usual=True)


@run
def many_pages(g):
    """So many pieces, eight to a page, that the table of pages has to grow. They go back in another order."""
    heap, count, all_of_them = Heap(g), 700, []
    for _ in range(12):
        addresses = g.place(bytes(4 * count))
        g.expect('not all were made', heap.call('multiple_new', 0, addresses, count, 500, heap.out, 0) == 1)
        all_of_them += g.memory.words(addresses, count)
    g.expect('one was given away twice', len(set(all_of_them)) == 12 * count)
    heap.random.shuffle(all_of_them)
    for i in range(0, len(all_of_them), count):
        g.expect('not all were freed', heap.call('multiple_delete', count, g.place(all_of_them[i:i + count]), 500) == 1)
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
    g.expect('a piece without a length', heap.call('new_allocation', 0, heap.out, 0) != 0 and g.memory.read32(heap.out) == SMALL[0])
    g.expect('nothing', heap.call('is_allocated', 0, heap.out) == 1 and heap.call('is_allocated', piece + 4, 0) == 0)
    g.expect('none', heap.call('multiple_delete', 0, heap.out, 0) == 0 and heap.call('new_permanent', PAGE) == 0)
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


TESTS = Runs('other', RUNS, HeapConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('heap.cpp', 'ABSOLUTE(change) >= minimum_change', 'ABSOLUTE(change) > minimum_change',
     'a piece stays where it is though it grows by as much as the game has said'),
    ('heap_cache.cpp', 'batch < room ? batch : room', 'room', 'a cache takes more pieces at once from its pages than it should'),
    ('heap_bucket.cpp', 'if (address < last->address)', 'if (address < first_page()->address)', 'a page is put in the list where its address does not belong'),
    ('heap_lock.cpp', '\t\t\tif (recursion <= 0)\n', '\t\t\tif (recursion <= 1)\n',
     'a heap that was claimed twice is free after it was given back once'),
]
