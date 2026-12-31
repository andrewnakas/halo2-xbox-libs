"""Between a library with addresses of 64 bits and everybody else in the test: the runs, the kernel, the chips and the lists that are compared.

These all know the console alone. An address has 32 bits there, and is called a number here; a record has the form that it has on the console. The library
has real addresses, and its records are longer if there is an address in them. WholeAddresses turns one into the other whenever somebody reads or writes the
memory of the console, and for each value in a message. So nobody else has to know of 64 bits, and the same runs and the same comparison serve all builds.

    number                 address in the program                      what lies there
    of a variable          where the linker has put it                 the variable, with longer records
    of a function          the function                                functions of the original and of the game (the callbacks)
    in a longer block      somewhere in LONGER                         records in memory of the heap or of the game, as soon as it is known what they are
    on a stack             FAR_STACKS + number                         the stacks of the threads
    of a chip              the number itself                           its registers, and memory that it has
    CODE + distance        the start of the program + distance         constants of the program
    any other              FAR_MEMORY + number                         the memory of the console

What a record looks like in this build comes from the compiler (native/layouts.py), and so does what a variable is. Of a block of memory it shows when the
library gets its address or somebody stores it: the parameter or the member says to what record it leads."""
import bisect
import struct

import layouts
from build import CODE
from console_memory import CALLBACKS, PHYSICAL, REGIONS, SEEN_BY_CHIPS, STACKS, Memory
from layouts import ADDRESS_OR_NUMBER, NOTHING

# k_far_memory and k_far_stacks of native/system/console/console.h
FAR_MEMORY, FAR_STACKS = 0x300012340000, 0x200012340000
LONGER = 0x3000000, 0x1000000                          # the numbers of the memory for longer records: nothing else of the console lies there
FILLED, FILLED_ADDRESS = 0xcdcdcdcd, 0xcdcdcdcdcdcdcdcd      # new memory that nobody has written yet, as an address
UNKNOWN = 0xbadadd2e                                   # stands for an address that leads nowhere, such as one that was cut
CODE_START, CODE_SIZE = CODE['linux'], 0x1000000       # the numbers for constants of the program
BELOW = 1 << 32                                        # an address in the program below this one is that of a chip
SMALL = 0x1000                                         # a number below this one, or from - this on, such as 1 or -1, is no address: it stays what it is
ADDRESS = struct.Struct('<Q')
AN_ADDRESS = 'void *', 4, 8, [(0, 0, 4, NOTHING)]      # a type as in layouts.py


def numbers_at(letter, size, places):
    """A struct of numbers of `size` bytes, each with this letter, that lie at these places. What is between them it skips."""
    ends = [0, *(place + size for place in places)]
    return struct.Struct('<' + ''.join(f'{place - end}x{letter}' for end, place in zip(ends, places)))


class Piece:
    """Some memory whose records are longer in the program. start, size: where it lies for the console. place, address: where it lies in the shared file, and
    for the program. kind: the type of a record, see layouts.py; there are `count` of them in a row, of which the last may be cut off."""

    def __init__(self, start, size, place, address, kind, count):
        self.name, one, longer, fields = kind
        self.start, self.size, self.place, self.address, self.long_size = start, size, place, address, count * longer
        self.fields = [(i * one + at, i * longer + there, min(length, size - i * one - at), target)
                       for i in range(count) for at, there, length, target in fields if i * one + at < size]
        self.plain = [(at, at + length, there, there + length) for at, there, length, target in self.fields if target is None]
        self.addresses = [(at, there, target) for at, there, _, target in self.fields if target is not None]
        self.long_form = numbers_at('Q', 8, [there for _, there, _ in self.addresses])       # all addresses in it, for the program
        self.form = numbers_at('I', 4, [at for at, _, _ in self.addresses])                  # and for the console
        self.starts, self.long_starts = [field[0] for field in self.fields], [field[1] for field in self.fields]
        self.raw = self.seen = None                    # the bytes of the program when they were looked at last, and the same as the console has them

    def distance_there(self, distance):
        """The distance from the start in the program, for one on the console."""
        if distance == self.size:
            return self.long_size
        at, there, _, _ = self.fields[max(bisect.bisect_right(self.starts, distance) - 1, 0)]
        return there + distance - at

    def distance_here(self, distance):
        """The other way round."""
        if distance == self.long_size:
            return self.size
        at, there, length, _ = self.fields[max(bisect.bisect_right(self.long_starts, distance) - 1, 0)]
        return at + min(distance - there, length)


class WholeAddresses(Memory):
    """The memory of the console, as Memory. program: with 64 bits. variables: name -> (number, size, address, counted from the start of the program);
    functions: number -> address, counted in the same way. pages: of the program, with the variables. hardware: the chips, see Hardware in runs.py.
    records_for: see Console there."""

    def __init__(self, program, variables, functions, pages, hardware, file, records_for):
        super().__init__([*pages, LONGER, *hardware.memory_at], file, hardware.mirrors_at)
        end = len(REGIONS) + len(pages)
        self.pages = self.regions[len(REGIONS):end]    # these are no numbers
        del self.regions[len(REGIONS):end]
        self.types, self.kinds, self.declared = layouts.read(program + '.layouts')
        self.by_name = {}                              # name of a record -> its type
        for kind in self.types:
            self.by_name.setdefault(kind[0], kind)
        self.by_name['void *'] = AN_ADDRESS
        self.chips, self.records_for = [*hardware.registers_at, *hardware.memory_at], records_for
        self.start = 0                                 # the address of the program; it says so itself, see begin
        self.blocks, self.taken = {}, LONGER[0]        # block of memory -> its size; and from here on LONGER is free
        self.pieces, self.numbers, self.owners = {}, [], []      # start -> Piece; the starts in order; and (address, Piece) in order
        self.has_physical_pieces = False               # whether one of them lies in memory that a chip reads
        self.layout, self.known, self.grounds = 0, {}, {}        # see changes_layout, number and raw
        self.questions = {}                            # thread -> for each question to the kernel without an answer: pieces that are lent to it, the type
                                                       # of the records for which it asks for memory or None, and whether other things follow them
        self.variables, self.functions = variables, functions
        self.numbers_of_functions = {address: number for number, address in functions.items()}
        self.seen_by_chips = []                        # pages of the program that a chip was told of, by their addresses / 4096

    # ---- what lies where

    def begin(self, start, callbacks):
        """The program runs: `start` is its address, callbacks: those of the functions that stand for the game's."""
        self.start = start
        for i, address in enumerate(callbacks):
            self.functions[CALLBACKS + 16 * i] = address - start
            self.numbers_of_functions[address - start] = CALLBACKS + 16 * i
        for name, (number, size, at) in self.variables.items():
            # what the compiler has not described are plain bytes: the program only uses it, or it is in assembly
            kind = self.types[self.kinds[name]] if name in self.kinds else (name, size, size, [(0, 0, size, None)])
            self.add(Piece(number, min(size, kind[1]), self.place_of_page(at), start + at, kind, 1))
            if kind[1] < size:                         # there nobody has said how long it is in the original, see map_of: the rest is not in the program
                self.add(self.plain_piece(number + kind[1], size - kind[1]))

    def place_of_page(self, at):
        """Where a part of the program lies in the shared file."""
        return next(at + shift for first, end, shift in self.pages if first <= at < end)

    def plain_piece(self, number, size):
        """A piece of LONGER with bytes that are the same for the program."""
        at, self.taken = self.taken, self.taken + size + 0x1f & ~0xf
        return Piece(number, size, self.place(at), FAR_MEMORY + at, ('', size, size, [(0, 0, size, None)]), 1)

    def changes_layout(self):
        """Something else lies at some addresses from now on: `layout` counts how often, and `known`, the numbers of addresses that were asked for, begins anew."""
        self.layout, self.known = self.layout + 1, {}

    def add(self, piece):
        """From now on this piece counts. Returns it."""
        self.changes_layout()
        self.pieces[piece.start] = piece
        bisect.insort(self.numbers, piece.start)
        self.owners.append((piece.address, piece))
        self.owners.sort(key=lambda owner: owner[0])
        return piece

    def piece_with(self, number):
        """The piece in which a number lies, or None."""
        for lent, _, _ in (question for questions in self.questions.values() for question in questions):
            for piece in lent:
                if piece.start <= number < piece.start + piece.size:
                    return piece
        if number >= PHYSICAL[0] and not self.has_physical_pieces:
            return None
        at = bisect.bisect_right(self.numbers, number)
        piece = self.pieces[self.numbers[at - 1]] if at else None
        return piece if piece and number < piece.start + max(piece.size, 1) else None

    def claim(self, address, size):
        """A new block lies at this number. What was known of the memory there holds no longer; its contents stay."""
        self.changes_layout()
        for piece in [piece for start, piece in self.pieces.items() if start < address + size and address < start + piece.size]:
            self.forget(piece)
        for start in [start for start, length in self.blocks.items() if start < address + size and address < start + length]:
            del self.blocks[start]
        self.blocks[address] = size

    def forget(self, piece):
        """The memory of this piece is no longer a record; it keeps what it holds. Nothing else comes to its place in LONGER, so its address stands for the same
        number in the whole run."""
        contents = self.contents(piece)
        self.changes_layout()
        del self.pieces[piece.start]
        self.numbers.remove(piece.start)
        if not LONGER[0] <= piece.address - FAR_MEMORY < sum(LONGER):
            self.owners = [owner for owner in self.owners if owner[1] is not piece]
        super().write(piece.start, contents)

    def becomes(self, number, kind, is_said=False, is_front=False):
        """A block of memory is full of records of this kind from now on, unless it is known already what it holds. is_said: a function has it as a parameter,
        which counts more. is_front: only the front of the block is one. What the block holds moves to where the records have room."""
        if not kind or not kind[1]:
            return
        piece = self.piece_with(number)
        if piece:
            if not is_said or piece.start != number or piece.name == kind[0] or piece.start not in self.blocks or self.begins_with(piece.name, kind[0]):
                return
            self.forget(piece)
        if kind[1] == kind[2]:
            return
        start = next((start for start, size in self.blocks.items() if start <= number < start + max(size, 1)), None)
        if start is None:
            return
        size = self.blocks[start] - (number - start)
        if is_front:
            size = kind[1]
        count = -(-size // kind[1])
        long_size = count * kind[2] + 0x1f & ~0xf
        if number >= PHYSICAL[0]:                      # a chip is told of it, too: it stays there, and whoever has put it there has left room for it
            at, self.has_physical_pieces = number, True
        else:
            at, self.taken = self.taken, self.taken + long_size
        if self.taken > sum(LONGER):
            raise ValueError('there is no more room for longer records')
        contents = super().read(number, size)
        super().write(at, b'\xcd' * long_size)
        piece = self.add(Piece(number, size, self.place(at), FAR_MEMORY + at, kind, count))
        self.fill(piece, 0, contents)

    def holds_address(self, address):
        self.becomes(address, AN_ADDRESS)

    def holds(self, address, record):
        self.becomes(address, self.by_name[record], is_front=True)

    def holds_parts(self, address, parts):
        at = self.address(address) - FAR_MEMORY        # not `address`, which can stand for the end of the piece before
        for record, count in parts:
            kind = self.by_name[record] if record else ('', 1, 1, [(0, 0, 1, None)])
            if record and count:
                self.add(Piece(at, count * kind[1], self.place(at), FAR_MEMORY + at, kind, count))
            at += count * kind[2]
        self.has_physical_pieces |= at >= PHYSICAL[0]

    def holds_records(self, address, size, record):
        there = self.by_name[record][2]
        self.holds_parts(address, ((None, size % there), (record, size // there)))

    def record_words(self, address, record, count):
        kind = self.by_name[record]
        if not self.piece_with(address) and kind[1] != kind[2]:
            return struct.unpack_from(f'<{count}I', self.contents(Piece(address, kind[1], self.at(address, kind[2]), self.address(address), kind, 1)))
        return self.words(address, count)

    def lengthen(self, record, size):
        """Makes a kind of record longer: its last member stands for so many bytes more than it has in its declaration."""
        at = next(i for i, kind in enumerate(self.types) if kind[0] == record)
        name, _, _, fields = self.types[at]
        first, there, length, _ = fields[-1]
        self.types[at] = self.by_name[record] = name, first + length + size, there + length + size, [*fields[:-1], (first, there, length + size, None)]

    def size_of(self, record, size):
        _, here, there, _ = self.by_name[record]
        return here if size == there else size

    def begins_with(self, name, first):
        """Whether a record is one of another kind with more members behind it. Such a one is given as `first` now and then."""
        kind, front = self.by_name.get(name), self.by_name.get(first)
        return bool(kind and front and front[1] < kind[1] and front[3] == [(at, there, min(size, front[1] - at), target)
                                                                           for at, there, size, target in kind[3] if at < front[1]])

    def lend(self, lent, address, kind):
        """A function of the kernel gets the address of something on the stack, or in a plain block, that is longer in the program. Until the answer it has the
        form of the console for whoever reads or writes there. And something without an address in it, such as a time, is only that until then, also if the
        library has it in a union with an address. Returns the number."""
        number = self.number(address)
        piece = self.piece_with(number) if number else None
        if number and not piece and kind[1] != kind[2]:
            lent.append(Piece(number, kind[1], self.at(number, kind[2]), address, kind, 1))
        elif piece and kind[1] == kind[2]:
            lent.append(Piece(number, kind[1], piece.place + address - piece.address, address, kind, 1))
        return number

    # ---- numbers and addresses

    def address(self, number, target=NOTHING, is_said=False):
        """The address in the program for a number. target: the number of the type of what it leads to."""
        if number < SMALL:
            return number
        if number == FILLED:
            return FILLED_ADDRESS
        if number in self.functions:
            return self.start + self.functions[number]
        if target not in (ADDRESS_OR_NUMBER, NOTHING, None):
            self.becomes(number, self.types[target], is_said)
        piece = self.piece_with(number)
        if piece is None and number not in self.blocks:            # the end of a piece belongs to it, unless something else begins there
            piece = self.piece_with(number - 1)
        if piece:
            return piece.address + piece.distance_there(number - piece.start)
        if STACKS[0] <= number < sum(STACKS):
            return FAR_STACKS + number
        if self.is_of_a_chip(number):
            return number
        if CODE_START <= number < CODE_START + CODE_SIZE:
            return self.start + number - CODE_START
        return FAR_MEMORY + number if number < BELOW - SMALL else number + (1 << 64) - BELOW

    def number(self, address):
        """The number for an address in the program. One that is a number itself, without being that of a chip, leads nowhere there."""
        if address not in self.known:
            self.known[address] = self.find_number(address)
        return self.known[address]

    def find_number(self, address):
        if address < BELOW:
            return address if address < SMALL or self.is_of_a_chip(address) else UNKNOWN
        if address >= (1 << 64) - SMALL:
            return address & 0xffffffff
        if address == FILLED_ADDRESS:
            return FILLED
        if FAR_STACKS <= address < FAR_STACKS + BELOW:
            return address - FAR_STACKS
        at = bisect.bisect_right(self.owners, address, key=lambda owner: owner[0])
        if at:
            piece = self.owners[at - 1][1]
            # the end of a piece belongs to it, unless a block begins there
            if address < piece.address + piece.long_size or address == piece.address + piece.long_size and address - FAR_MEMORY not in self.blocks:
                return piece.start + piece.distance_here(address - piece.address)
        if FAR_MEMORY <= address < FAR_MEMORY + BELOW:
            return address - FAR_MEMORY
        inside = address - self.start
        if inside in self.numbers_of_functions:
            return self.numbers_of_functions[inside]
        return CODE_START + inside if 0 <= inside < CODE_SIZE else UNKNOWN

    def is_of_a_chip(self, number):
        return any(first <= number < first + size for first, size in self.chips)

    def number_or_half(self, value):
        """The same for a value of which nobody says whether it is an address: one that is none has only 32 bits that count."""
        number = self.number(value)
        return value & 0xffffffff if number == UNKNOWN else number

    def physical(self, address):
        """Here a page is one of the program: where a buffer lies in its page the library sees by the real address."""
        if PHYSICAL[0] <= address < sum(PHYSICAL) and not self.piece_with(address):
            return super().physical(address)
        page, place = divmod(self.address(address), 0x1000)
        if page not in self.seen_by_chips:
            self.seen_by_chips.append(page)
        return SEEN_BY_CHIPS | 2 * self.seen_by_chips.index(page) << 12 | place      # after each page one is left out, so that nobody can count on the next one

    def virtual(self, address):
        if not address & SEEN_BY_CHIPS:
            return super().virtual(address)
        page, place = divmod(address & ~SEEN_BY_CHIPS, 0x2000)
        return self.number((self.seen_by_chips[page] << 12) + place)

    # ---- messages

    def declaration(self, name):
        """The types of the result and of the parameters of a function. In front of a name may stand a class, whose methods the program has as functions."""
        return self.declared.get(name.split('::')[-1], (None, ()))

    def has_address(self, kind):
        """Whether a type, given by its number, is an address."""
        return kind is not None and self.types[kind][3][0][3] is not None

    def arguments(self, name, numbers):
        """The values for a call of a function of the library. What is too much for its declaration stays as it is."""
        _, parameters = self.declaration(name)
        left, values = list(numbers), []
        for kind in parameters:
            if not left:
                break
            (_, size, longer, fields), number = self.types[kind], left.pop(0)
            if self.has_address(kind):
                number = self.address(number, fields[0][3], is_said=True)
            elif size == longer:                       # a number of 64 bits is two on the console, and a record as many as it has words: here two go together
                for _ in range(4, size - 4, 8):
                    values.append(number | left.pop(0) << 32)
                    number = left.pop(0)
                if size % 8 == 0:
                    number |= left.pop(0) << 32
            values.append(number)
        return values + left

    def result(self, name, value):
        """The number for what a function of the library returns."""
        return self.number(value) if self.has_address(self.declaration(name)[0]) else value & 0xffffffff

    def told(self, thread, name, values):
        """The numbers for what a function of the kernel gets. The arguments of one that no source declares are taken for what they look like."""
        lent, numbers, record = [], [], None
        for value, kind in zip(values, self.declaration(name)[1]):
            _, size, longer, fields = self.types[kind]
            target = fields[0][3]
            if size == longer == 8:
                numbers += [value & 0xffffffff, value >> 32]
            elif target is None:
                numbers.append(value & 0xffffffff)
            else:
                numbers.append(self.number(value) if target == NOTHING else self.lend(lent, value, self.types[target]))
        if records := self.records_for(name, numbers):
            numbers[0], record = self.size_on_the_console(numbers[0], records)
        self.questions.setdefault(thread, []).append((lent, record, bool(record) and records[0].endswith('..')))
        return numbers if name in self.declared else [self.number_or_half(value) for value in values]

    def answer(self, thread, name, number):
        """What the library gets for the answer."""
        _, record, is_front = self.questions[thread].pop()
        if record and number:
            self.becomes(number, record, is_front=is_front)
        return self.address(number) if self.has_address(self.declaration(name)[0]) else number

    def size_on_the_console(self, size, names):
        """How large a block is for the console that has this size in the program, and the type of what it holds: one of these records, the front of one, or a
        row of them. A block of another size has the same one on both sides."""
        for name in names:
            _, one, longer, fields = kind = self.by_name[name.rstrip('[].')]
            if name.endswith('..'):                    # only the front of the block is the record
                return size, kind
            if size == longer or name.endswith('[]') and size % longer == 0:
                return size // longer * one, kind
            for at, there, _, _ in fields:             # the front ends where a member begins that has other places
                if there == size and at != there:
                    return at, kind
        return size, None

    # ---- contents

    def has(self, address, size):
        return self.piece_with(address) is not None or super().has(address, size)

    def room_from(self, address):
        piece = self.piece_with(address)
        return piece.start + piece.size - address if piece else super().room_from(address)

    def contents(self, piece):
        """What a piece holds, in the form of the console."""
        raw = self.bytes[piece.place:piece.place + piece.long_size]
        if raw != piece.raw:
            seen, values = bytearray(piece.size), piece.long_form.unpack_from(raw)
            piece.form.pack_into(seen, 0, *(self.number(value) if target != ADDRESS_OR_NUMBER else self.number_or_half(value)
                                            for (_, _, target), value in zip(piece.addresses, values)))
            for at, end, there, long_end in piece.plain:
                seen[at:end] = raw[there:long_end]
            piece.raw, piece.seen = raw, bytes(seen)
        return piece.seen

    def fill(self, piece, start, data):
        """Writes into a piece from a distance on, as the console sees it."""
        now, end = bytearray(self.contents(piece)), start + len(data)
        now[start:end] = data
        for at, there, size, target in piece.fields:
            if at < end and at + size > start:
                if target is None:
                    first, last = max(at, start), min(at + size, end)
                    self.bytes[piece.place + there + first - at:piece.place + there + last - at] = bytes(now[first:last])
                else:
                    number, = struct.unpack_from('<I', now, at)
                    is_address = target != ADDRESS_OR_NUMBER or number in self.functions or self.has(number, 1)
                    ADDRESS.pack_into(self.bytes, piece.place + there, self.address(number, target) if is_address else number)

    def read(self, address, size):
        piece = self.piece_with(address)
        if not piece:
            return super().read(address, size)
        found = self.contents(piece)[address - piece.start:address - piece.start + size]
        return found + self.read(address + len(found), size - len(found)) if len(found) < size else found

    def write(self, address, data):
        piece = self.piece_with(address)
        if not piece:
            super().write(address, data)
            return
        left = piece.start + piece.size - address
        self.fill(piece, address - piece.start, data[:left])
        if data[left:]:
            self.write(address + left, data[left:])

    def inside(self, start, end):
        """The pieces between two numbers, the last one first."""
        found, at = [], bisect.bisect_left(self.numbers, end)
        while at and start < self.numbers[at - 1] + self.pieces[self.numbers[at - 1]].size:
            at -= 1
            found.append(self.pieces[self.numbers[at]])
        return found

    def raw(self, start, end):
        """The bytes of the program in which the pieces between two numbers lie, and what else decides how they look for the console. All variables are pieces."""
        layout, places = self.grounds.get(start, (None, ()))
        if layout != self.layout:
            places = []
            for first, last in sorted((piece.place, piece.place + piece.long_size) for piece in self.inside(start, end)):
                if places and first - places[-1][1] < 0x1000:
                    places[-1][1] = max(places[-1][1], last)
                else:
                    places.append([first, last])
            self.grounds[start] = self.layout, places
        return self.layout, [self.bytes[first:last] for first, last in places]

    def view(self, start, end):
        inside = self.inside(start, end)
        if len(inside) == 1 and inside[0].start <= start and end <= inside[0].start + inside[0].size:
            return self.contents(inside[0])[start - inside[0].start:end - inside[0].start]
        found = bytearray(super().view(start, end) if super().has(start, end - start) else end - start)
        for piece in inside:
            first, last = max(piece.start, start), min(piece.start + piece.size, end)
            found[first - start:last - start] = self.contents(piece)[first - piece.start:last - piece.start]
        return bytes(found)

    def read32(self, address):
        return int.from_bytes(self.read(address, 4), 'little') if self.piece_with(address) else super().read32(address)

    def write32(self, address, value):
        self.write(address, struct.pack('<I', value & 0xffffffff))

    def write_size(self, address, value):
        self.write(address, struct.pack('<Q', value))      # else the upper half would be whatever was there before

    def read16(self, address):
        return int.from_bytes(self.read(address, 2), 'little')

    def write16(self, address, value):
        self.write(address, struct.pack('<H', value & 0xffff))

    def read8(self, address):
        return self.read(address, 1)[0]

    def write8(self, address, value):
        self.write(address, bytes([value & 0xff]))

    def words(self, address, count):
        return struct.unpack(f'<{count}I', self.read(address, 4 * count)) if self.piece_with(address) else super().words(address, count)
