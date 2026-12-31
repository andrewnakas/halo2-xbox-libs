"""Runs in which statistics are written and read (native/xonline/programs/statistics.cpp)."""
import struct

from consoles import Runs
from online_world import TROUBLE, sound
from presence_server import with_presence
from runs_storage import note_of, with_storage
from stats_server import ANY_TEXT, DOUBLE, DWORD, FILE, NAME, QWORD, TEXT, WANTS_A_FILE, StatsServer
from streams import Answer

CLUSTER = 0x4000                            # the least room that a file takes on the disk
run = Runs()


def with_statistics(t):
    """The online service with a server for statistics, which has a row of another player and a text about the first one already."""
    tickets, services, presence = with_presence(t)
    server = StatsServer(services)
    server.rows[2, 0x3001] = {1: (DWORD, bytes([9, 0, 0, 0])), NAME: (TEXT, 'anna'.encode('utf-16le'))}
    server.rows[1, 0x1001] = {ANY_TEXT: (TEXT, 'schön'.encode())}
    return tickets, services, server


DONE, FILE_WANTED, REFUSED, TIMED_OUT = '1500f0', '159203', '80159abc', '800705b4'          # the third one is made up
ALL = [NAME, ANY_TEXT, 1, 2, 3, 9]
WRITTEN = [('write', [(0x1001, 1, [(1, DWORD, struct.pack('<I', 77)), (2, QWORD, struct.pack('<Q', 0x1234567801020304)), (3, DOUBLE, struct.pack('<d', 1.5)),
                                   (NAME, TEXT, 'player one'.encode('utf-16le'))]), (0x1001, 2, [(1, DWORD, struct.pack('<I', 5))])]),
           ('write', [(0x1001, 1, [(WANTS_A_FILE, DWORD, struct.pack('<I', 60))])])]
READ = 'read', [(0x1001, 1, ALL), (0x3001, 2, [1, NAME])]
READ_NOTES = ('XOnlineStatReadGetResult: 0', 'player 1001, board 1, column fffd: a text', 'it is: ' + 'player one'.encode('utf-16le').hex(),
              'it is: ' + 'schön'.encode('utf-16le').hex(),
              *(f'column {number}: type {number}, {value}' for number, value in ((1, '0 4d'), (2, '12345678 1020304'), (3, '3ff80000 0'))),
              'column 9: type 0', 'player 3001, board 2, column 1: type 1, 0 9', 'it is: ' + 'anna'.encode('utf-16le').hex())


@run
def statistics(t):
    """Rows on two boards are written, one with a file that is still to come; then rows of two players are read, twice."""
    tickets, services, server = with_statistics(t)
    t.run(200)
    sound(tickets, services)
    server.expect(*WRITTEN, READ, READ)
    t.expect('a', 'it ends: ' + DONE, 'XOnlineStatWriteGetResult: ' + DONE, 'it ends: ' + FILE_WANTED, 'a file is wanted, of the kind 1',
             'its name: ' + server.file_name(0x1001)[:-26].hex(), 'it is for 1001', 'it is for 3001', *READ_NOTES * 2, 'still in use: 0')


@run
def statistics_in_trouble(t):
    """Packets are lost, late or doubled. The server refuses to write at first, is late with the next answer, and leaves the first reading without one."""
    t.name = 'statistics'
    tickets, services, server = with_statistics(t)
    server.faults = {'write': [Answer(status=500, lines=['X-Err: ' + REFUSED]), 2.5], 'read': [None]}
    t.world.fate('home router', TROUBLE)
    t.run(400)
    sound(tickets, services)
    server.expect(*WRITTEN, READ)
    t.expect('a', 'it ends: ' + REFUSED, 'it ends: ' + DONE, 'it ends: ' + FILE_WANTED, 'it ends: ' + TIMED_OUT, 'it ends: ' + DONE, *READ_NOTES, 'still in use: 0')


@run
def statistics_with_a_file(t):
    """A row for which the server wants a file. The console sends it, tells the server for statistics how large it is, and installs it. Of 22 older folders
    with such files the three oldest have to go for it."""
    tickets, services, storage = with_storage(t)
    server = StatsServer(services)
    t.run(200)
    sound(tickets, services, storage.host)
    kind, date, data = storage.files[FILE.decode()]
    server.expect(WRITTEN[1], ('file', len(data), 2 * CLUSTER, [0x1001, 0x3001]))
    storage.expect(('find', 'stats.example'), ('write', FILE.decode()), ('read', FILE.decode()), ('signature',))
    t.expect('a', 'the file: 0', 'it ends: ' + DONE, 'XOnlineStorageDownload: 0', 'it ends: ' + DONE, *[f'gone: t:\\$y\\old0{i}' for i in range(3)],
             *note_of('$y\\record.bin\\lap.txt', b'a fast lap'))


# as in test_xonline.py
FAULTS = [
    ('stats_tasks.cpp', 'task->report.disk_size = files->disk_size;', '', 'the server for statistics does not learn how much room a file takes'),
    ('storage_names.cpp', 'if (CompareFileTime(&found.created, &oldest.created) < 0)', '', 'the folder that is found last goes, not the oldest'),
    ('stats_tasks.cpp', 'packed->type = (byte)row->columns[j].type;', 'packed->type = (byte)row->columns[0].type;', 'each column is written with the type of the first one'),
    ('stats_results.cpp', 'if (rows[i].columns[k].id == packed->id)', 'if (k == j)', 'the values are read in the order of the answer, not by the numbers of the columns'),
    ('stats_results.cpp', 'texts_used += length + sizeof(wchar);', 'texts_used += length;', 'the zero behind a name is written over by the next text'),
    ('stats_tasks.cpp', 'request->count = rows[i].count;', 'request->count = rows[0].count;', 'each wanted row says that it has as many columns as the first one'),
]
