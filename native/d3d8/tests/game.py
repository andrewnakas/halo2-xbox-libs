"""Tests of the graphics library: a made-up game calls it, and everything that it tells the chip, asks of the kernel, returns and remembers is compared.

The runs are those of native/system/tests/runs.py, on the console of graphics_console.py. Besides the entries that all of them have, the list of a run has
those that only a chip with a push buffer can give:

    ('written', kind, method, repeated, values)    a command that the call has put into the push buffer: the kind of object it is for, and what that gets
    ('command', kind, method, repeated, values)    the same when the chip reads it, in this call or in a later one
    ('jump', place)                 the chip reads on at another place
    ('retrace',)                    the display goes back to the top
    ('note', text)                  a dword that is no command stands in the push buffer
    ('block', address, size, sum)   at the end: a check sum over a block of the memory that the chip can read, but for the push buffer"""
import itertools
import struct
import zlib

import chip_words
from beside import VARIABLES  # native/tests
from console_memory import PHYSICAL
from entries import first_difference
from game_side import build_game_side
from graphics_console import DEVICE, FLIPS_SIZE, MEMBERS, NAMES, PICTURE, SURFACE_SIZE, Graphics, GraphicsConsole
from runs import Game, Runs, dword

# functions that wait until a picture is on the screen, by a variable
WAIT_FOR_PICTURE = {'D3DDevice_Reset', 'D3DDevice_PersistDisplay', 'D3DDevice_Release', 'Direct3D_CreateDevice'}


class GraphicsGame(Game):
    """One run with the graphics library."""
    DEVICE = DEVICE

    def use(self, console):
        super().use(console)
        self.chip = console.chip

    def call(self, name, *arguments):
        """The same as for all libraries. If the function waits for a picture, each look at the variable gives the chip time."""
        if name == 'Direct3D_CreateDevice':
            self.console.written = 0                   # the push buffer begins anew
        if name not in WAIT_FOR_PICTURE:
            return super().call(name, *arguments)
        self.side.watch(DEVICE + MEMBERS['flips'], FLIPS_SIZE, True)
        try:
            return super().call(name, *arguments)
        finally:
            self.side.watch(DEVICE + MEMBERS['flips'], FLIPS_SIZE, False)

    # ---- memory

    def physical(self, data, align=0x1000):
        """Puts whole numbers and floats, such as vertices, into memory that the chip can read. Returns the address."""
        return self.kernel.new_block(4 * len(data), struct.pack(f'<{len(data)}I', *map(dword, data)), 'physical', align)

    def words(self, address, count):
        return struct.unpack(f'<{count}I', self.side.read(address, 4 * count))

    def write_table(self, address, values):
        """The game writes into a table of the library."""
        self.log.append(('call', f'the game writes to {address:06x}', tuple(values)))
        self.memory.write(address, struct.pack(f'<{len(values)}I', *map(dword, values)))
        self.console.note_changes()

    def set_member(self, member, values, further=0):
        """Sets a member of the device, or some dwords in it, from `further` bytes on."""
        self.write_table(DEVICE + MEMBERS[member] + further, values if isinstance(values, list) else [values])

    def member(self, member):
        """A member of the device."""
        return self.console.member(member)

    def end(self):
        """Writes down check sums of the memory that the chip can read. The push buffer is left out: its words are all in the list. So is what lies between a
        picture and the header in front of it: with 64 bits that one is longer."""
        push = self.member('push_start') | PHYSICAL[0]
        for address, size in [*sorted(self.kernel.blocks.items()), *Graphics.memory_at]:
            if address >= PHYSICAL[0] and not address <= push < address + size:
                contents = self.memory.read(address, size)
                if address in self.kernel.pictures:
                    contents = contents[:SURFACE_SIZE] + contents[PICTURE:]
                self.log.append(('block', address, size, zlib.crc32(contents)))

    # ---- time

    def chip_works(self):
        """The game does something else for a while, and the chip goes on."""
        self.log.append(('call', 'some time passes', ()))
        self.chip.pass_time()
        self.console.note_changes()

    def retrace(self):
        """The display goes back to the top."""
        self.log.append(('call', 'a retrace passes', ()))
        self.chip.retrace()
        self.console.note_changes()

    # ---- what a run has to see

    def commands(self, since=0):
        """What the chip was told: a list of (method, value), for the 3-D object."""
        found = []
        for entry in self.log[since:]:
            if entry[0] == 'command' and entry[1] == 0x97:
                found += [(entry[2] + (0 if entry[3] else 4 * i), value) for i, value in enumerate(entry[4])]
        return found


# Commands of the 3-D object whose values the library calculates, by their first method: the inverse of a matrix, the matrix to the screen, fog, light,
# points. And the variable for one of these matrices
CALCULATED = {*range(0x580, 0x680, 0x40), 0x680, 0x9c0, 0x9e0, 0xa10, 0xa30, *range(0xc00, 0xe00, 0x40), *range(0x1000, 0x1400, 4), 0x17a0, 0x1e28}
TOLD = 'written', 'command'
PROJECTION_VIEWPORT = range(DEVICE + 0x980, DEVICE + 0x9c0)
# how far such a value may be off, as a part of the largest one beside it; and one of the inverse of a matrix, which gcc calculates with fewer roundings
# than the original
NEAR, NEAR_INVERSE = 1e-6, 1e-4
INVERSES = range(0x580, 0x680)


# The library makes two events of the kernel itself, and such a record has its own size in it, in dwords: with addresses of 64 bits that is another one. The
# address of the byte, and what it is there and on the console
EVENT_SIZES = DEVICE + MEMBERS['retrace_event'] + 2, DEVICE + MEMBERS['fence_event'] + 2
LONG_EVENT, EVENT = 6, 4


# Without the chip (g_stop_after_kick) s_device::channel leads to 40h bytes before the variable that stands for two of its registers. With 64 bits no number
# is known for that address
CHANNEL, WITHOUT_THE_CHIP = DEVICE + MEMBERS['channel'], VARIABLES['g_stopped_channel'] - 0x40


def with_events_of_the_console(entry):
    """An entry in which the events have the size that they have on the console, and the channel that is none has its number there."""
    if entry[0] != 'memory':
        return entry
    changed, at = bytearray(entry[2]), CHANNEL - entry[1]
    if 0 <= at <= len(changed) - 4 and 0 < int.from_bytes(changed[at:at + 4], 'little') < Graphics.REGISTERS:
        changed[at:at + 4] = struct.pack('<I', WITHOUT_THE_CHIP)
    for place in EVENT_SIZES:
        if entry[1] <= place < entry[1] + len(changed) and changed[place - entry[1]] == LONG_EVENT:
            changed[place - entry[1]] = EVENT
    return entry[0], entry[1], bytes(changed)


def distance(ours, theirs):
    """How far the values of two entries are apart, as a part of the largest value; None if they are not to be compared so."""
    if ours[0] in TOLD and ours[:-1] == theirs[:-1] and ours[1] == 0x97 and ours[2] in CALCULATED:
        a, b = (struct.pack(f'<{len(entry[-1])}I', *entry[-1]) for entry in (ours, theirs))
    elif ours[0] == 'memory' and ours[:-1] == theirs[:-1] and ours[1] in PROJECTION_VIEWPORT:
        a, b = ours[-1], theirs[-1]
    else:
        return None
    if len(a) != len(b):
        return None
    a, b = (struct.unpack(f'<{len(data) // 4}f', data) for data in (a, b))
    largest = max(abs(value) for value in b)
    apart = max(abs(x - y) for x, y in zip(a, b))
    return apart / largest if apart == apart and largest else None


class Games(Runs):
    """The tests of the graphics library."""
    unit = 'entries'
    game, console = GraphicsGame, GraphicsConsole

    def prepare(self):
        build_game_side(NAMES)

    def words_of(self, entry):
        return chip_words.words_of(entry)

    def compare(self, ours, theirs):
        """The same as for all libraries, but some values may be a little off. The remark counts only written commands that differ."""
        calculated = sum(entry[0] == 'written' and entry[2] in CALCULATED for entry in ours)
        off = most = 0
        for a, b in zip(ours, theirs):
            if a != b and with_events_of_the_console(a) != b:
                apart = distance(a, b)
                if apart is None or apart > (NEAR_INVERSE if a[0] in TOLD and a[2] in INVERSES else NEAR):
                    return first_difference(ours, theirs, self.words_of, (a, b)), ''
                off += a[0] == 'written'
                most = max(most, apart)
        if len(ours) != len(theirs):
            at = min(len(ours), len(theirs))
            return first_difference(ours, theirs, self.words_of, (ours[at] if at < len(ours) else None, theirs[at] if at < len(theirs) else None)), ''
        return '', f'{off} of {calculated} calculated commands are off by up to {most:.1e}' if off else ''

    def show(self, name, program):
        """Prints one run in words. The commands stand below the call that has written them; when the chip reads them only their number is told."""
        failed, log = self.play(name, [program], program)
        for kind, entries in itertools.groupby(log, key=lambda entry: entry[0]):
            entries = list(entries)
            lines = [f'    the chip carries out {len(entries)} commands'] if kind == 'command' else [line for entry in entries for line in self.words_of(entry)]
            print('\n'.join(lines))
        print(failed or 'good')
        return not failed
