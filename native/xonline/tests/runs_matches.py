"""Runs in which two consoles meet for a match (native/xonline/programs/matches.cpp)."""
import struct

from match_server import BYTES, FIND_ONE, KEY, NULL, NUMBER, TEXT, MatchServer
from consoles import Runs
from online_world import TROUBLE, sound
from presence_server import with_presence
from streams import Answer

run = Runs()


def with_matches(t):
    """The online service with a server for matches, and a second console."""
    tickets, services, presence = with_presence(t)
    t.console('b', 1)
    return tickets, services, MatchServer(services)


NAME = 'One \u00fc\u20ac'                     # the text among the attributes of the session
WANTED = [(1, NUMBER, 0x123456789abc), (4, NULL, None)]
ALL = [WANTED[0], (2, TEXT, NAME.encode() + b'\0'), (3, BYTES, bytes([1, 2, 3, 4, 5])), WANTED[1]]
SESSION = '10' + b'match\0\1'.hex()          # its name: the first byte tells the kind of the home router
DONE, FAILED, TIMED_OUT, NOT_OURS = '1500f0', '8007042a', '800705b4', '80155100'


def attributes(number):
    """The attributes as the program reads them out of a row, with this one for the number."""
    return struct.pack('<q', number).hex() + NAME.encode('utf-16le').ljust(32, b'\0').hex() + '0500' + '0102030405' + '00' * 7


@run
def matches(t):
    """A session is offered, found, joined and left; then the console that has offered it ends it."""
    tickets, services, server = with_matches(t)
    t.run(200)
    sound(tickets, services)
    server.expect(('new', (7, 2, 1, 0), ALL), ('search', 9, 1, 1, WANTED), ('changed', (6, 1, 2, 1), [(1, NUMBER, 5)]),
                  ('search', FIND_ONE, 1, 1, [(0, NUMBER, int.from_bytes(bytes.fromhex(SESSION), 'little'))]), ('changed', (7, 2, 1, 0), []), ('end',))
    t.expect('a', 'XOnlineMatchSessionCreate: 0', 'it ends: ' + DONE, 'the session: ' + SESSION, 'its key: ' + KEY.hex(), 'the other console says let me in',
             'XOnlineMatchSessionUpdate: 0', 'it ends: ' + DONE, 'the other console says goodbye', 'it ends: ' + DONE, 'a session of nobody: ' + NOT_OURS,
             'XOnlineMatchSessionDelete: 0', 'it ends: ' + DONE, 'once more: ' + NOT_OURS, 'still in use: 0')
    t.expect('b', 'it ends: ' + DONE, 'a session of 192.0.2.1, public 1 of 8, private 0 of 2', 'its number: ' + SESSION, 'its attributes: ' + attributes(0x123456789abc),
             'the other console says welcome', 'it ends: ' + DONE, 'a session of 192.0.2.1, public 2 of 8, private 1 of 2', 'its attributes: ' + attributes(5), 'still in use: 0')


@run
def matches_in_trouble(t):
    """Packets are lost, late or doubled. The server cannot make the session at first, does not answer the first search, is late with the second one, and
    cannot end the session."""
    t.name = 'matches'
    tickets, services, server = with_matches(t)
    server.faults = {'offer': [Answer(status=500)], 'search': [None, 1.5], 'end': [Answer(status=503)]}
    t.world.fate('home router', TROUBLE)
    t.world.fate('b', '...D..S...L')
    t.run(400)
    sound(tickets, services)
    server.expect(('new',), ('search', 9), ('changed',), ('search', FIND_ONE), ('changed',))
    t.expect('a', 'it ends: ' + FAILED, 'XOnlineMatchSessionCreate: 0', 'it ends: ' + DONE, 'the other console says let me in', 'it ends: ' + DONE,
             'XOnlineMatchSessionDelete: 0', 'it ends: ' + FAILED, 'once more: ' + NOT_OURS, 'still in use: 0')
    t.expect('b', 'it ends: ' + TIMED_OUT, 'XOnlineMatchSearch: 0', 'it ends: ' + DONE, 'its number: ' + SESSION, 'the other console says welcome', 'still in use: 0')


@run
def many_sessions(t):
    """One console offers five sessions. It may change those four that it has offered or changed last."""
    tickets, services, presence = with_presence(t)
    server = MatchServer(services)
    t.run(200)
    sound(tickets, services)
    offered, changed_first, changed = ('new', (7, 2, 1, 0), []), ('changed', (6, 2, 2, 0), []), ('changed', (5, 2, 3, 0), [])
    server.expect(*[offered] * 4, changed_first, offered, *[changed] * 4)
    results = 'it ends: ' + DONE, 'XOnlineMatchSessionUpdate: ' + NOT_OURS, *['it ends: ' + DONE] * 3
    t.expect('a', *['XOnlineMatchSessionCreate: 0'] * 4, 'the first one changes: 0', 'XOnlineMatchSessionCreate: 0', 'XOnlineMatchSessionUpdate: 0', *results,
             'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('match.cpp', 'body->count = changed_count;', 'body->count = count;', 'a changed session says that it has all its attributes along'),
    ('match.cpp', 'session[0] = (byte)(router_get_type() << 4);', 'session[0] = 0;', 'the server does not learn the kind of the home router'),
    ('match.cpp', 'match_touch_session(*(qword *)&task->id_low, 1);', ';', 'the console does not know the session that it has made'),
    ('match.cpp', 'body->private_filled = private_filled;', ';', 'the server does not learn how many of the kept places are taken'),
    ('match.cpp', 'memmove(&own_sessions[1], own_sessions, i * sizeof(session));', ';', 'a session that changes stays the oldest one'),
]
