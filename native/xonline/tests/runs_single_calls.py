"""Runs of parts of the library that nothing in it starts, and of calls that a game seldom makes (native/xonline/programs/single_calls.cpp and
rare_calls.cpp)."""
import hashlib

from consoles import Runs
from online_world import CONTENT, sound
from presence_server import with_presence
from streams import Answer

ANSWER = bytes(i * 7 >> 3 & 0xff for i in range(5000))
DONE, NOT_STARTED = '1500f0', '80150005'
run = Runs()


def digest_of(data):
    return 'their digest: ' + hashlib.sha1(data).hexdigest()


@run
def single_calls(t):
    """Searches in a folder and walks through a tree, also given up in the middle; an answer in parts, twice, the second time after the delay that the server
    wants; one that is copied; the file with the tickets of the services is read by the block, and deleted; of the names of three games two go;
    and a digest cannot be made. Of the signature file that it was for two small blocks of memory stay behind, as in the original."""
    t.left_behind = 2
    tickets, services, presence = with_presence(t)
    services.pages[CONTENT, '/made-up/bytes'] = lambda request, time: Answer(ANSWER, lines=['X-Delay: 700'])
    t.run(200)
    sound(tickets, services)
    found = 'found: one.txt', 'found: two.map', "the last task: t:\\tree\\*.*", 'the search: ' + DONE
    files = ['a file in: u:\\copy\\inner\\deep\\', *['a file in: u:\\copy\\'] * 2]
    parts = [digest_of(ANSWER[i:i + 2000]) for i in range(0, len(ANSWER), 2000)] + ['it ends: ' + DONE]
    t.expect('a', 'that for teams at 0', 'names: 3, bytes: 26', 'names: 2, bytes: 16', 'of the game 12349999', 'of the game 11112222',
             'names: 1, bytes: 8', 'of the game 11112222', 'found: inner', *found * 2, 'the search: 0', 'a folder: t:\\tree\\inner\\',
             'a folder: t:\\tree\\inner\\deep\\', *files, 'the walk: ' + DONE, 'a folder: t:\\tree\\inner\\', 'the walk: 0',
             'it waits for 0 milliseconds', *parts, 'it waits for 5', *parts,
             'behind the request: a task', 'friends_request_run: ' + DONE, 'the copy: ' + bytes(12).hex() + ANSWER[0x28:0x70].hex(), 'bytes: 512',
             'the file is open: 0', 'XcsCreateSignatureFile: 1', 'XcsRegisterSignatureWithData: 0')


@run
def rare_calls(t):
    """A message to send is read back, the library says where content is kept, and the online dashboard is started, which gets the logon."""
    tickets, services, presence = with_presence(t)
    t.run(200)
    sound(tickets, services)
    t.expect('a', 'too many bytes: 80155a08', 'the text: 0, size 12', 'the path of the file: 0, size 12', 'too little room: 80150001',
             "place 0 with room for 256: 0, 23, 't:", 'next comes the dashboard: xonlinedash.xbe', 'it gets: 3072 bytes', 'the console begins anew')


@run
def next_program(t):
    """Another program can only come from some places."""
    t.console('a')
    t.run(60)
    t.expect('a', *[f'{drive}:\\other.xbe: 87' for drive in 'uyt'], 'next comes \\Device\\Harddisk0\\Partition2\\other.xbe', 'the console begins anew')


@run
def too_early(t):
    """A game that calls the library before it is started hears that, from nearly every function."""
    t.console('a')
    t.run(60)
    t.expect('a', *[f'{call}: {NOT_STARTED}' for call in ('XOnlineCleanup', 'XOnlineLogon', 'XOnlineMessageSend', 'XOnlineTitleUpdate')])


# as in test_xonline.py
FAULTS = [
    ('title_names.cpp', 'items[j].name = (wchar *)((byte *)items[j].name - size);', ';',
     'when the name of a game goes those behind it are looked for in the wrong place'),
    ('folder_tasks.cpp', 'long folder = (found.attributes >> 4) & 1;', 'long folder = 0;', 'a search for files finds folders, too'),
    ('web_request_frame.cpp', 'long left = call->time + entry->delay;', 'long left = call->time;', 'a request does not wait as long as the server wants'),
    ('folder_tasks.cpp', 'strcpy(task->path, found.name);\n\t\ttask->flags |= k_find_task_runs;', 'task->flags |= k_find_task_runs;',
     'the task for what is found does not get its name'),
    ('message_draft.cpp', 'length = strlen(file->path) + 1;', 'length = strlen(file->path);', 'the path of a file in a message comes back without its end'),
    ('content_folders.cpp', "k_place_u_content ? 'u'", "k_place_u_content ? 't'", 'the content of a user is looked for where that of the title is'),
    ('title_launch.cpp', 'g_online_client->logon_save((s_logon_record *)((byte *)data + k_logon_record_offset));', ';',
     'the online dashboard does not get the logon'),
    ('friends_requests.cpp', 'copy->parts.part_5 = reply->parts.part_5;', '', 'a part of an answer is not copied'),
    ('content.cpp', '\tif (this == 0)\n\t\treturn k_online_not_started;\n', '', 'a question for new content before the library is started ends the program'),
]
