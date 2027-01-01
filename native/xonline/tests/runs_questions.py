"""Runs about searches, names of games, and feedback about players (native/xonline/programs/questions.cpp)."""
import struct

from consoles import Runs
from online_world import TROUBLE, sound
from presence_server import with_presence
from question_server import BYTES, NUMBER, TEXT, QuestionServer
from streams import Answer

ONE, ANNA = 0x1001, 0x3001
THIS_GAME, OTHER_GAME, NAMELESS_GAME = 0x12345678, 0x11112222, 0x12349999
WORD = 'One \u00fc\u20ac'
DONE, FAILED, TIMED_OUT, TOO_SMALL = '1500f0', '8007042a', '800705b4', '8007007a'
NUMBER_1, TEXT_2, BYTES_3 = NUMBER << 20 | 1, TEXT << 20 | 2, BYTES << 20 | 3
SEARCH = ('search', [1, 2, 3], 4, [(NUMBER_1, 0), (TEXT_2, 12), (BYTES_3, 6)],
          [(NUMBER_1, struct.pack('<Q', 77)), (TEXT_2, WORD.encode()), (BYTES_3, bytes([1, 2, 3, 4, 5]))])
FOUND = ('it ends: ' + DONE, f'XOnlineQuerySearchGetResults: {TOO_SMALL}, 0 of 0 rows, 160 bytes', f'XOnlineQuerySearchGetResults: {DONE}, 2 of 100 rows',
         'the first row: ' + struct.pack('<Q24sH6s', 5, 'schön'.encode('utf-16le'), 3, b'abc').hex(),
         'the second row: ' + struct.pack('<Q24sH6s', 6, b'', 6, b'abcdef').hex())
NAMES = 'names', 1, (NAMELESS_GAME, OTHER_GAME, THIS_GAME)              # the last one that was wanted comes first
ONE_NAME = 'names', 1, (NAMELESS_GAME,)
NAME_NOTES = ('the name: ' + 'this game'.encode('utf-16le').hex(), 'the name: ' + 'ein schönes Spiel'.encode('utf-16le').hex(), 'the name: ',
              '12345678 is this game: 1, is of the same publisher: 1', '11112222 is this game: 0, is of the same publisher: 0',
              '12349999 is this game: 0, is of the same publisher: 1')
run = Runs()


def with_questions(t):
    """The online service with the servers for these questions. A search finds two rows, and two of three games have names."""
    tickets, services, presence = with_presence(t)
    rows = [(struct.pack('<Q', 5), 'schön'.encode(), b'abc'), (struct.pack('<Q', 6), b'', b'abcdef')]
    return tickets, services, QuestionServer(services, rows, {THIS_GAME: 'this game', OTHER_GAME: 'ein schönes Spiel'})


@run
def questions(t):
    """Two searches, the names of three games, and feedback about a player: the library sends the same only once. When it begins anew it has the names on the
    disk, and asks only for the one that the server did not know."""
    tickets, services, server = with_questions(t)
    t.run(200)
    sound(tickets, services)
    server.expect(SEARCH, SEARCH, NAMES, ('feedback', ONE, ANNA, 2, WORD + '\0'), ('feedback', ONE, ANNA, 3, ''), ONE_NAME)
    t.expect('a', *FOUND * 2, *NAME_NOTES, *['XOnlineFeedbackSend: 0', 'it ends: ' + DONE] * 3, *NAME_NOTES, 'still in use: 0')


@run
def questions_in_trouble(t):
    """Packets are lost, late or doubled. The first search is refused, the answer to the second one is late. The names come at the second attempt. Feedback
    that the server did not take is not sent again either."""
    t.name = 'questions'
    tickets, services, server = with_questions(t)
    server.faults = {'search': [Answer(status=500), 2.5], 'names': [Answer(status=500)], 'feedback': [Answer(status=503)]}
    t.world.fate('home router', TROUBLE)
    t.run(400)
    sound(tickets, services)
    server.expect(SEARCH, NAMES, ('feedback', ONE, ANNA, 3, ''), ONE_NAME)
    t.expect('a', 'it ends: ' + FAILED, f'XOnlineQuerySearchGetResults: {FAILED}, 0 of 0 rows', *FOUND, 'XOnlineFeedbackSend: 0', 'it ends: ' + FAILED,
             'XOnlineFeedbackSend: 0', 'it ends: ' + DONE, 'it ends: ' + DONE, 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('query.cpp', '(*written)--;', ';', 'an empty value counts, though it does not go out'),
    ('title_names.cpp', 'names->request_body->language = names->items[i].language;', 'names->request_body->language = 0;', 'the names of games are wanted in no language'),
    ('feedback.cpp', 'sent_lists[player].sent[i].kinds |= 1 << kind;', ';', 'the same feedback goes out twice'),
    ('title_names.cpp', 'if (query.found != 0 && query.pending != 0)', 'if (0)', 'the names of games on the disk are not looked for'),
]
