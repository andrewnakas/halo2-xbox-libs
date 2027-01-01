"""Runs about the arbitration of rounds (native/xonline/programs/rounds.cpp)."""
from consoles import Runs
from online_world import TROUBLE, sound
from presence_server import with_presence
from round_server import CHANGES, CONSOLES, GROUPS, RoundServer
from streams import Answer

ONE, ANNA, BORIS, SESSION, LARGE = 0x1001, 0x3001, 0x3002, 0x1234567801020304, 0x1234567801020304
DONE, FAILED, NO_DATAGRAM = '1500f0', '8007042a', '8015b101'
REGISTRATION, MORE_TIME = ('register', 0x37, SESSION, 600), ('extend', 0, SESSION, 120)
# the changes that the program reports: the kind, then board and condition behind the players, and each column with its number in front
ALL_CHANGES = [('report', 0x4000 | CHANGES, SESSION),
               ('change', 0x8001, [ONE, 1, 5, 1, 77, 2, LARGE, 3, 1.5, 4, 0]),
               ('change', 0x8002, [ONE, ANNA, BORIS, 0, 2, 0, 1, 77]),
               ('change', 0x8005, [ONE, ANNA, 3, 0, 1.5, 0.0, 0.0]),
               ('change', 0x8006, [ONE, ANNA, 0, 0, BORIS, 0, 0, 0, 4, 0, 0.0, 0.0, 1.5]),
               ('change', 0x8007, [ONE, 1, 4, 1, 77]),
               ('change', 0x8008, [ANNA, 0, 0, 0, 2, 6, 2, LARGE]),
               ('change', 9, [0, 1, ONE, ONE, ONE, 1.5, 'One \u00fc\u20ac', ONE])]
WHO_WAS_THERE = [('report', CONSOLES | 0x1000 | GROUPS[0] | GROUPS[2], SESSION), ('consoles', 1), ('group', GROUPS[0], 'left before the end', 1, [ANNA]),
                 ('group', GROUPS[2], '', 0, [ONE, ANNA])]
run = Runs()


@run
def rounds(t):
    """A console registers for a round, asks for more time, and reports the end twice: with changes of statistics, and with those who were there."""
    tickets, services, presence = with_presence(t)
    server = RoundServer(services)
    t.run(200)
    sound(tickets, services)
    server.expect(REGISTRATION, MORE_TIME, *ALL_CHANGES, *WHO_WAS_THERE)
    t.expect('a', 'XOnlineArbitrationCreateRoundID: 0', *['it ends: ' + DONE] * 4, 'still in use: 0')


@run
def rounds_in_trouble(t):
    """Packets are lost, late or doubled. The server refuses the registration, is late with the next one, and does not answer the first datagrams about more
    time. It ends the connection of the first report without a word, and refuses the datagram that comes in its place; the next report gets no answer, and its
    datagram a good one."""
    t.name = 'rounds'
    tickets, services, presence = with_presence(t)
    server = RoundServer(services)
    server.faults = {'register': [Answer(status=500), 1.5], 'extend': [None] * 6, 'report': [Answer(cut=0), Answer(status=503), None]}
    t.world.fate('home router', TROUBLE)
    t.run(400)
    sound(tickets, services)
    server.expect(REGISTRATION, MORE_TIME, *ALL_CHANGES, *WHO_WAS_THERE)
    t.expect('a', 'XOnlineArbitrationRegister: 0', 'it ends: ' + FAILED, 'it ends: ' + DONE, 'XOnlineArbitrationExtendRound: 0', 'it ends: ' + NO_DATAGRAM,
             'it ends: ' + DONE, 'XOnlineArbitrationReport: 0', 'it ends: ' + FAILED, 'it ends: ' + DONE, 'it ends: ' + DONE, 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('arbitration.cpp', 'address->address.port += (word)(session % k_arbitration_ports);', ';', 'all sessions go to the same port'),
    ('stats_changes.cpp', 'if (ids[i] > *(qword *)&users[count])', 'if (0)', 'the members of a team go out unsorted'),
    ('arbitration.cpp', 'if (FAILED(result) && status == 0)', 'if (0)', 'a report without an answer does not go out once more as a datagram'),
    ('arbitration.cpp', 'body->flags |= k_body_flag_1 | k_body_flag_20;', 'body->flags |= k_body_flag_1;', 'a wish that comes with a registration gets lost'),
]
