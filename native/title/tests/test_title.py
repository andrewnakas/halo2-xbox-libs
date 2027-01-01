"""The test of the made-up title (native/title): two copies of it on two consoles, with the online service around them, over 600 pictures. And one alone, on
the clock of this computer."""
import os
import struct
import subprocess

import build
from consoles import Consoles, Failed, Runs, mac
from device_words import DEVICES, graphics_entries, sound_without_addresses
from machines import DhcpServer, address
from match_server import NUMBER, MatchServer
from online_world import sound
from port_router import PortRouter
from presence_server import with_presence
from stats_server import DWORD, StatsServer

run = Runs()
DONE = '1500f0'                              # the result of a request that is done
PICTURES = 600
WAIT_FOR_PICTURE = 0x130                     # the method of the graphics chip that ends each picture: it goes on when one has left the display
QUESTION, KIND, OURS, BOARD, COLUMN = 9, 1, 77, 1, 1         # as in native/title/programs/online.cpp
ONE_AND_ONE_MORE = 1, 0, 1, 0                # the places of a match: taken by anybody and by invited players, free for anybody and for invited ones


def pictures(log, console):
    """How many pictures this console has drawn."""
    entries = (entry for _, name, kind, data in log if (name, kind) == (console, 'G') for entry in graphics_entries(data))
    return sum(entry[0] == 'command' and entry[2] == WAIT_FOR_PICTURE for entry in entries)


@run
def title(t):
    """Both consoles get their addresses, sign in, meet in a match, and send each other packets. Then each writes how many it has got."""
    tickets, services, presence = with_presence(t, home_router=PortRouter)
    t.console('b', 1)
    lender = DhcpServer(mac(67), ['192.0.2.1'])
    lender.lent = {mac(1): address('192.0.2.1'), mac(2): address('192.0.2.2')}
    t.world.add_machine(lender)
    matches, statistics = MatchServer(services), StatsServer(services)
    t.run(60)
    sound(tickets, services)

    everything_ends = 'signs out, all done: 1', 'the network ends: 0, 0', 'IDirectSound_Release: 0', 'D3DDevice_Release: 0', 'still in use: 0 bytes'
    t.expect('a', 'the address of this console: 192.0.2.1', 'signed in: 1510f0', f'the match is offered: {DONE}', 'the first message of the other console',
             'the tone begins: 0', 'messages: 49 sent, 49 received', f'the statistic is written: {DONE}', f'the match is over: {DONE}', *everything_ends)
    t.expect('b', 'the address of this console: 192.0.2.2', 'signed in: 1510f0', f'the search: {DONE}', 'the first message of the other console',
             'the tone begins: 0', 'messages: 50 sent, 48 received', f'the statistic is written: {DONE}', *everything_ends)
    matches.expect(('new', ONE_AND_ONE_MORE, [(KIND, NUMBER, OURS)]), ('search', QUESTION), ('end',))
    statistics.expect(*(('write', [(player, BOARD, [(COLUMN, DWORD, struct.pack('<I', count))])]) for player, count in ((0x1001, 49), (0x1002, 48))))
    for console in 'ab':
        count = pictures(t.world.log, console)
        if count != PICTURES:
            raise Failed(f'{console} has drawn {count} pictures')


def alone(processor='x86-32', compiler='clang'):
    """Builds the title with the main program of native/title/alone, and runs it: about ten seconds long, for that one looks at a real clock.
    Returns whether it is good, and what it has said."""
    program = build.build('title', processor, compiler, own_files=[os.path.join(build.HERE, 'title', 'alone', 'main.cpp')])
    done = subprocess.run([*build.PROCESSORS[processor][2], program], capture_output=True, text=True, timeout=60)
    return done.returncode == 0 and done.stdout.endswith('the program has ended\n'), done.stdout


class TitleTests(Consoles):
    """With one more part, `alone`, which has no original beside it."""

    def __init__(self, *rest):
        super().__init__(*rest)
        self.parts.append('alone')

    def without_addresses(self, log):
        """The memory of the sound library lies behind its objects, which are longer with 64 bits: so do the voices and the samples."""
        return [(*entry[:3], sound_without_addresses(entry[3])) if entry[2] == 'S' else entry for entry in log]

    def run(self, pool, parts, programs, has_original=True):
        endings = {}
        if 'alone' in parts:
            for name in programs:
                compiler = 'gcc' if name.endswith('-gcc') else 'clang'
                processor = name.removesuffix('-' + compiler)
                if processor in build.PROCESSORS:
                    endings[name] = pool.submit(alone, processor, compiler)
        yield from super().run(pool, [part for part in parts if part != 'alone'], programs, has_original)
        if endings:
            said = {name: ending.result() for name, ending in endings.items()}
            yield 'alone', sum(text.count('\n') for _, text in said.values()), {name: (good, '' if good else text) for name, (good, text) in said.items()}

    def show(self, name, program):
        if name != 'alone':
            return super().show(name, program)
        good, said = alone()
        print(said, end='')
        return good


TESTS = TitleTests('title', run, 'title_on_the_original', DEVICES)
# as in native/xonline/tests/test_xonline.py; the first word says of which library the source is
FAULTS = [
    ('d3d8/small_functions.cpp', 'push[1] = EXCHANGE_RED_BLUE(color);', 'push[1] = color;',
     'the color of a vertex comes to the chip with red and blue exchanged'),
    ('d3d8/swap_and_clear.cpp', 'if (interval & k_interval_one)', 'if (0)', 'a picture does not wait until the display has gone back to the top'),
    ('dsound/flat_3d.cpp', '(distance / min_distance - 1.0f) * rolloff', '(distance / min_distance) * rolloff', 'the tone gets quiet too early on its way'),
    ('xnet/packets.cpp', 'a == _byteswap_ushort(k_short_port) && b == _byteswap_ushort(k_short_port)', 'false',
     'the two ports of a packet take room though both are 1000'),
    ('xonline/stats_tasks.cpp', 'packed->id = row->columns[j].id;', 'packed->id = (word)j;', 'a statistic goes into the column with the number of its place'),
    ('d3d8/device.cpp', 'device->buffer_memory = FROM_SHORT_ADDRESS(void, address);', 'device->buffer_memory = (void *)(size_t)address;',
     'the library takes the number for the memory of its pictures for the address', 'x86-64'),
]
