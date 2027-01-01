"""Runs in which files go to a server and come back (native/xonline/programs/storage.cpp)."""
import hashlib

from compare_values import in_the_executable
from consoles import DATE, Failed, Runs
from online_world import TROUBLE, sound
from presence_server import USERS, with_presence
from storage_server import BLOCK, CABINET, StorageServer
from streams import Answer, break_off, in_pieces
from team_server import FOR_REQUEST, Team, TeamServer

DATA = bytes((i * i >> 7) & 0xff for i in range(40000))         # as the program makes them
OF_THE_TITLE = in_the_executable('g_online_storage_folders')[4].partition('\\')[2]       # the folder on the disk for files that belong to the title
MAPS = {'one.map': DATA, 'two.txt': b'a text', 'more\\three.map': DATA[:777]}
SAVE, NOTHING = ('//tuser.12345678/u:0000000000001001/12345678/' + name for name in ('save', 'nothing'))
TITLE_FILE, TEAM_FILE = '//title.12345678/t:12345678/maps', '//tteam.12345678/u:0000000000005000/12345678/0000000000001001/plan'
DONE, FAILED, TIMED_OUT, BROKEN_OFF, UNKNOWN_FILE, TOO_SMALL, WRONG_PACKING = '1500f0', '8007042a', '800705b4', '80072746', '8015c004', '8007007a', '8015c00e'
run = Runs()


def with_storage(t, **options):
    """The online service with the servers for files. Of a folder that is sent the library leaves seven small blocks of memory behind, as the original does:
    src/xonlines/signature_file.cpp says where."""
    tickets, services, presence = with_presence(t, **options)
    t.left_behind = 7
    return tickets, services, StorageServer(services)


def note_of(name, contents):
    """What the program notes about a file on its disk."""
    return f'the file t:\\{name}: {len(contents)} bytes', 'its digest: ' + hashlib.sha1(contents).hexdigest()


@run
def storage(t):
    """A block of memory is sent and read, also into too little memory; one that is not there is wanted; a folder is sent, and installed twice, but the second
    time nothing has changed."""
    tickets, services, server = with_storage(t)
    t.run(200)
    sound(tickets, services, server.host)
    server.expect(('find', 'tuser.12345678'), ('write', SAVE, 0x1001, BLOCK, DATA[:5000]), ('read', SAVE), ('read', SAVE), ('read', NOTHING),
                  ('find', 'title.12345678'), ('write', TITLE_FILE, 0x1001, CABINET), ('read', TITLE_FILE, 0x1001, False), ('signature',),
                  ('read', TITLE_FILE, 0x1001, True))
    sent = server.seen[6][4]
    if {name: data for name, data in sent.items() if name != 'contentmeta.xbx'} != MAPS:
        raise Failed(f'the cabinet has {list(sent)}')
    t.expect('a', f'{SAVE}', 'XOnlineStorageUploadFromMemory: 0', '100 percent, 5000 of 5000', 'it ends: ' + DONE, '5000 of 5000 bytes, in our buffer: 1',
             'their digest: ' + hashlib.sha1(DATA[:5000] + bytes(1000)).hexdigest(), 'GetResults: ' + TOO_SMALL, '1000 of 5000 bytes', 'it ends: ' + UNKNOWN_FILE,
             'XOnlineStorageUploadByServerPath: 0', 'it ends: ' + DONE, *['XOnlineStorageDownload: 0', 'it ends: ' + DONE] * 2, 'still in use')
    for name, contents in MAPS.items():
        t.expect('a', *note_of('maps\\' + name, contents), *note_of(OF_THE_TITLE + 'maps\\' + name, contents))


@run
def folder_and_back(t):
    """A small folder is sent and installed, once each."""
    tickets, services, server = with_storage(t)
    t.run(200)
    sound(tickets, services, server.host)
    server.expect(('find', 'title.12345678'), ('write', TITLE_FILE, 0x1001, CABINET), ('read', TITLE_FILE, 0x1001, False), ('signature',))
    for name, contents in ('one.map', DATA[:2000]), ('more\\two.txt', b'a text'):
        t.expect('a', *note_of(OF_THE_TITLE + 'maps\\' + name, contents))


@run
def folder_and_a_slow_disk(t):
    """The same, but the hard disk takes a second and a half longer to complete each overlapped transfer, so that the library has to wait for it."""
    t.name, t.common['disk_delay'] = 'folder_and_back', 1500
    folder_and_back(t)


@run
def storage_in_pieces(t):
    """The same as `storage`, but the servers send some answers in pieces, half a second apart. A line of the head may go on in the next piece. The record in
    front of a file may not: as in the original it is put together wrongly then, and the file is refused. So a server has to send both at once."""
    t.name = 'storage'
    tickets, services, server = with_storage(t)
    server.faults = {'resolvename': [in_pieces((5, 20, 45))], 'writefile': [in_pieces((30,))], 'VerifySignature': [in_pieces((10, 42))],
                     'readfile': [in_pieces((9, 20, 30)), in_pieces((20, 60, 100))]}
    t.run(200)
    sound(tickets, services, server.host)
    server.expect(('find', 'tuser.12345678'), ('write', SAVE, 0x1001, BLOCK, DATA[:5000]), ('read', SAVE), ('read', SAVE), ('read', NOTHING),
                  ('find', 'title.12345678'), ('write', TITLE_FILE, 0x1001, CABINET), ('read', TITLE_FILE, 0x1001, False), ('signature',),
                  ('read', TITLE_FILE, 0x1001, True))
    t.expect('a', 'it ends: ' + DONE, '5000 of 5000 bytes, in our buffer: 1', 'it ends: ' + WRONG_PACKING, 'it ends: ' + UNKNOWN_FILE,
             *['XOnlineStorageDownload: 0', 'it ends: ' + DONE] * 2, 'still in use')


@run
def storage_of_a_team(t):
    """A file that a team shares is stored and read, twice each. The console asks for the teams of the player before the first request."""
    tickets, services, server = with_storage(t)
    teams = TeamServer(services, USERS)
    teams.teams[0x5000] = Team(0x1001, ['the reds'], b'', b'')
    t.left_behind = 0
    t.run(200)
    sound(tickets, services, server.host)
    server.expect(('find', 'tteam.12345678'), *[('write', TEAM_FILE, 0x1001, BLOCK, DATA[:5000]), ('read', TEAM_FILE)] * 2)
    teams.expect(FOR_REQUEST)
    t.expect('a', TEAM_FILE, *['XOnlineStorageUploadFromMemory: 0', 'it ends: ' + DONE, '5000 of 5000 bytes, in our buffer: 1'] * 2)


@run
def storage_in_trouble(t):
    """Packets are lost, late or doubled. The server for names fails once, that for files refuses to store the block, and is late with the next answer; reading
    has no answer, then one that breaks off, and the folder is not to be had until the third attempt. Which server has a file is only good at that moment, so the
    console asks each time."""
    t.name = 'storage'
    tickets, services, server = with_storage(t)
    server.faults = {'resolvename': [Answer(status=500)], 'writefile': [Answer(status=500), 2.5], 'VerifySignature': [0, Answer(status=500)],
                     'readfile': [None, break_off(700), 0, break_off(20000)]}
    server.good_until = DATE
    t.world.fate('home router', TROUBLE)
    t.run(1000)
    sound(tickets, services, server.host)
    transfers, questions = (sum(seen[0] in kinds for seen in server.seen) for kinds in (('write', 'read'), ('find',)))
    if questions < transfers:
        raise Failed(f'the console has asked only {questions} times for the server, for {transfers} files')
    t.expect('a', 'XOnlineStorageUploadFromMemory: 0', 'it ends: ' + FAILED, 'it ends: ' + FAILED, 'it ends: ' + DONE,
             'XOnlineStorageDownloadToMemory: 0', 'it ends: ' + TIMED_OUT, 'it ends: ' + BROKEN_OFF, 'it ends: ' + UNKNOWN_FILE,
             'XOnlineStorageUploadByServerPath: 0', 'it ends: ' + DONE, 'XOnlineStorageDownload: 0', 'it ends: ' + BROKEN_OFF, 'it ends: ' + FAILED,
             'it ends: ' + DONE, 'it ends: ' + DONE)
    for name, contents in MAPS.items():
        t.expect('a', *note_of(OF_THE_TITLE + 'maps\\' + name, contents))


# as in test_xonline.py
FAULTS = [
    ('storage_names.cpp', 'head->time = *time;', 'memset(&head->time, 0, sizeof(head->time));', 'the server does not learn that there is a copy already'),
    ('storage_upload.cpp', 'XcSHAUpdate_2d6f8a(&task->folder_sha, block, size);', 'XcSHAUpdate_2d6f8a(&task->folder_sha, data, size - k_block_head);',
     'the digest of the files in a cabinet leaves out the heads of the blocks'),
    ('storage_lookup.cpp', 'task->record.expires = task->answer.expires;', '', 'which server has a file is asked each time'),
    ('storage_lookup.cpp', 'if (CompareFileTime(&task->record.expires, &now) > 0)', 'if (1)', 'which server has a file counts longer than the server has said'),
    ('storage_names.cpp', 'request->data.size += task->size + added;', 'request->data.size += task->size;',
     'the teams of the player do not go along with the request for a team\'s file'),
    ('web_request_head.cpp', 'if (request->total >= request->reply_size)', 'if (0)',
     'an answer counts as cut off when the record in front of a file is not there with the head'),
]
