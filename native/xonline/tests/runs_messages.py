"""Runs in which players send each other messages (native/xonline/programs/messages.cpp)."""
from consoles import Failed
from message_server import DELETE, DETAILS, LIST, SEND, MessageServer
from online_world import TROUBLE, Runs, sound, when
from presence_server import with_presence
from storage_server import StorageServer
from streams import Answer

run = Runs()


def with_messages(t):
    """The online service with a server for messages, in which two wait already, and the servers for files."""
    tickets, services, presence = with_presence(t)
    server = MessageServer(services, presence)
    for _ in range(2):
        server.put(ONE, BORIS, 'boris', b'', time=314_000_000, minutes=43200)
    return tickets, services, server, StorageServer(services)


ONE, ANNA, BORIS, HAS_TEXT = 0x1001, 0x3001, 0x3002, 8
FILM = bytes((i * 7 >> 3) & 0xff for i in range(3000))         # as the program makes it
DONE, FAILED, TIMED_OUT, NOT_TO_ALL, NOT_FOUND, NO_ATTRIBUTE, IS_FILE = '1500f0', '8007042a', '800705b4', '1', '80155a01', '80155a03', '80155a02'
CREATED = ('XOnlineMessageCreate: 0', 'a text: 0', 'its language: 0', 'a number: 0', 'a small one: 0', 'yes or no: 0', 'some bytes: 0', 'a file: 0')
READ = ('XOnlineMessageDetails: 0', 'it ends: ' + DONE, 'the text: 0, size 14', 'it is: ' + 'Well played \u263a'.encode('utf-16le').hex(), 'the language: 0, size 4',
        'the number: 0, size 8', 'it is: 8967452301', 'the small one: 0', 'it is: 0200', 'yes or no: 0', 'the bytes: 0, size 5', 'it is: 0102030405',
        f'the file: {IS_FILE}, size 3000', 'one that is not there: ' + NO_ATTRIBUTE, 'it ends: ' + DONE, '3000 of 3000 bytes, as they were sent: 1')


@run
def messages(t):
    """Two messages wait. Another one is sent to two players, comes back to its sender, and is read twice. The server takes one of the first two away, and
    the player deletes the others."""
    tickets, services, server, storage = with_messages(t)
    when(t, 'XOnlineMessageDestroy', server.remove, ONE, 2)
    services.send_notices(t.world)
    t.run(200)
    sound(tickets, services, storage.host)
    server.expect(('list', ONE), ('send', ONE, (ANNA, ONE), 1, HAS_TEXT), ('one', ONE, 4), ('details', ONE, 4), ('details', ONE, 4), ('delete', ONE, 4, 0),
                  ('delete', ONE, 1, 1))
    storage.expect(('find', 'msg.00'), ('write',), ('read',), ('read',))
    if storage.seen[1][4] != FILM:
        raise Failed('the file of the message is another one')
    t.expect('a', 'XOnlineMessageEnumerate: 155a01, messages: 0', 'a notice: message 1 of type 1', 'a notice: message 2', 'XOnlineMessageEnumerate: 0, messages: 2',
             'message 1 from boris, 3002: type 1', *CREATED, 'it ends: ' + DONE, 'a notice: message 4 of type 1', 'messages: 2', 'message 4 from player one, 1001',
             *READ * 2, 'XOnlineMessageDelete: 0', 'once more: ' + NOT_FOUND, 'with a block: 0', 'messages: 0', 'still in use: 0')


@run
def messages_in_trouble(t):
    """Packets are lost, late or doubled. The server does not give the list, cannot send at first, reaches only one of the two players then, leaves a question
    for the message without an answer, and does not delete it; then it takes the other message away by itself."""
    t.name = 'messages'
    tickets, services, server, storage = with_messages(t)
    server.deaf.add(ANNA)
    server.faults.update({LIST: [Answer(status=500)], SEND: [Answer(status=500), 2.5], DETAILS: [None], DELETE: [Answer(status=503)]})
    t.world.fate('home router', TROUBLE)
    when(t, 'with a block', server.remove, ONE, 1)
    services.send_notices(t.world)
    t.run(400)
    sound(tickets, services, storage.host)
    server.expect(('send', ONE, (ANNA, ONE), 1, HAS_TEXT), ('one', ONE, 3), ('details', ONE, 3), ('list', ONE))
    t.expect('a', 'XOnlineMessageEnumerate: 0, messages: 0', *CREATED, 'it ends: ' + FAILED, 'it ends: ' + NOT_TO_ALL, 'a notice: message 3 of type 1',
             'messages: 1', 'XOnlineMessageDetails: 0', 'it ends: ' + TIMED_OUT, *READ, 'XOnlineMessageDelete: 0', 'with a block: ' + NOT_FOUND, 'messages: 0',
             'a notice: message 2', 'messages: 2', 'message 2 from boris', 'message 3 from player one', 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('message_list.cpp', 'if (*(byte *)&attribute->offset > 1)', 'if (1)', 'a message with a yes or a no in it counts as damaged'),
    ('message_draft.cpp', 'draft->attributes.used += size;', 'draft->attributes.used += item->type == k_attribute_blob ? 0 : size;',
     'the value behind some bytes is written over them'),
    ('message_tasks.cpp', 'players[task->user].flags |= k_player_read_messages;', ';', 'a message that the server does not delete is gone from the list all the same'),
    ('message_list.cpp', 'if (flags & k_wanted_by_any_title)', 'if (0)', 'an invitation to another game is no news'),
]
