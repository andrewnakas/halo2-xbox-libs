"""Runs about teams of players (native/xonline/programs/teams.cpp)."""
import struct

from message_server import MessageServer
from consoles import Runs
from online_world import TROUBLE, sound
from presence_server import USERS, with_presence
from round_server import RoundServer
from streams import Answer
from team_server import (ANSWER, CREATE, DELETE, FOR_REQUEST, LIST, MEMBERS, RECRUIT, REMOVE, SET, Team, TeamServer)

ONE, ANNA, BORIS, CARLA = 0x1001, 0x3001, 0x3002, 0x3003
INVITES, ASKS_FOR_A_TEAM, ABOUT_A_TEAM = 3, 4, 0x40               # kinds and a flag of a message
ASKED, INVITED = 1, 2                       # marks of a team or a member from whom there is a message
REDS, BLUES = 0x5001, 0x9001                # numbers of teams
MOTTO_REFUSED, NOT_ASKED = '8015210f', '8015210b'
DONE, FAILED, TIMED_OUT = '1500f0', '8007042a', '800705b4'
ALL = [CREATE, LIST, RECRUIT, RECRUIT, MEMBERS, FOR_REQUEST, SET, REMOVE, MEMBERS, ANSWER, (BLUES, 1, 1), DELETE, LIST]
run = Runs()


def with_teams(t):
    """The online service with the servers for teams, messages and rounds. A team of boris, who has asked the player to join, is there already, and an
    invitation of anna to a game with the team that is still to be made."""
    tickets, services, presence = with_presence(t)
    messages = MessageServer(services, presence)
    messages.put(ONE, BORIS, 'boris', b'', ASKS_FOR_A_TEAM, ABOUT_A_TEAM, context=BLUES, time=314_000_000, minutes=43200)
    messages.put(ONE, ANNA, 'anna', b'', INVITES, ABOUT_A_TEAM, context=REDS, time=314_000_000, minutes=43200)
    server = TeamServer(services, USERS)
    server.teams[BLUES] = Team(BORIS, ['the blues', '', '', ''], b'', b'')
    return tickets, services, server, RoundServer(services)


@run
def teams(t):
    """A team is made, joined, listed, changed and deleted, and another one is joined. Before that the library refuses what is a letter or a byte too long. The guest
    beside the player has no teams."""
    tickets, services, server, rounds = with_teams(t)
    t.run(200)
    sound(tickets, services)
    server.expect(*ALL)
    # the teams of the player go along with the registration: a head, the player, one team, three bytes about it
    rounds.expect(('register', 8, 0x1234567801020304, 600, struct.pack('<HHHQHHQ', 1, 25, 1, ONE, 1, 3, REDS) + b'abc'))
    t.expect('a', *[f'text {text} with {more} more: {(0, "80070057")[more]}' for text in range(5) for more in (0, 1)], 'it ends: ' + MOTTO_REFUSED,
             'it ends: ' + DONE, 'teams: 1', f'team 5001 has 1 members, flags {INVITED}', 'its name: ' + 'the reds'.encode('utf-16le').hex(),
             'members: 3', 'player one, 1001: rights ffffffff', 'the data: 0708', f'anna, 3001: rights 3, flags {INVITED}', 'the data: 0102', 'carla, 3003: rights 3',
             'XOnlineArbitrationRegister: 0', 'it ends: ' + DONE, 'members: 2', 'anna, 3001: rights 11', 'XOnlineTeamMemberAnswerRecruit: 0', 'it ends: ' + DONE,
             'has not asked: ' + NOT_ASKED, 'XOnlineTeamDelete: 0', 'it ends: ' + DONE, 'teams: 1', f'team 9001 has 2 members, flags {ASKED}', 'still in use: 0')


@run
def teams_in_trouble(t):
    """Packets are lost, late or doubled. The server for texts does not answer the first question. The other one refuses the first list, says nothing to the
    first who is to join, and is late with the teams for the round."""
    t.name = 'teams'
    tickets, services, server, rounds = with_teams(t)
    server.text_faults = [None]
    server.faults.update({LIST: [0, Answer(status=500)], RECRUIT: [None], FOR_REQUEST: [2.5]})
    t.world.fate('home router', TROUBLE)
    t.run(400)
    sound(tickets, services)
    server.expect(*ALL)
    t.expect('a', 'XOnlineTeamCreate: 0', 'it ends: ' + TIMED_OUT, 'XOnlineTeamCreate: 0', 'it ends: ' + DONE, 'teams: 1',
             'XOnlineTeamMemberRecruit: 0', 'it ends: ' + TIMED_OUT, 'members: 2', 'carla, 3003', 'XOnlineArbitrationRegister: 0', 'it ends: ' + DONE,
             'XOnlineTeamDelete: 0', 'it ends: ' + DONE, 'it ends: ' + FAILED, 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('teams_requests.cpp', 'return g_online_teams_text_errors[i];', 'return g_online_teams_text_errors[0];', 'whatever text is refused, the name gets the blame'),
    ('teams_info.cpp', 'info->valid = 1;', 'info->valid = 1, info->count = 0;', 'the teams of a player do not go along with other requests'),
    ('teams_results.cpp', 'data += entry->motto_size;', 'data += 0;', 'the address of a team on the web is its motto'),
    ('teams_results.cpp', 'if ((messages[j].flags & k_message_about_team) && teams[i].id == messages[j].context)', 'if (0)',
     'an invitation to a game with a team leaves no mark at the team'),
    ('teams_info.cpp', '!(client->online_users[i].flags & k_guest_number_mask) && ', '', 'a guest has the teams of the player'),
]
