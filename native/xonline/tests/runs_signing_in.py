"""Runs in which players sign in and out (native/xonline/programs/signing_in.cpp): with all servers well, and with each of them failing in its own way."""
import struct

from consoles import Failed, mac
from machines import DhcpServer
from message_server import LIST, MessageServer
from online_service import TELL_PRESENCE
from online_world import Runs, sound, when
from port_router import PortRouter
from texts import TEXTS
from presence_server import ASKS_US, FETCH_LISTS, FRIENDS, with_presence
from streams import Answer
from ticket_server import CLOCK_IS_WRONG, PREAUTHENTICATION_REQUIRED
from world import SECOND

UNKNOWN_USER, WRONG_KEY = 6, 0x18           # codes of the ticket server (RFC 4120)
LOGGED_ON = 'the logon: 1510f0'             # k_online_logged_on
CANNOT_LOG_ON, UNKNOWN = 'the logon: 80151001', 'the logon: 80151006'
PORT_WANTED, PORT_NOT_WANTED = ('should the router pass on a port? ' + answer for answer in '10')
ONLINE, JOINABLE, ONE_GUEST = 1, 0x10, 1 << 5             # k_friend_ bits of what a player does, and how many guests there are
LONELY_GUEST = '80150004'                   # k_online_bad_guest
GONE = ('nobody is logged on', 'still in use: 0')
run = Runs()


def signing_in_with(t, **options):
    """The program of signing_in, with other servers."""
    t.name = 'signing_in'
    return with_presence(t, **options)


@run
def signing_in(t):
    """A player signs in, out, and in again, the second time with what the first one has left on the disk."""
    tickets, services, presence = with_presence(t)
    presence.users[0x1001].friends = {0x3001: FRIENDS, 0x3002: ASKS_US}
    presence.users[0x1001].blocked = [0x3003]
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, FETCH_LISTS)
    t.expect('a', *[LOGGED_ON, 'player 0: 1001, player one, result 0', 'service 6: 0, port 1006', 'XOnlineGetNatType: 1'] * 2, *GONE)


@run
def signing_in_errors(t):
    """The ticket server first wants data back, then says that the clock is wrong; one service is refused."""
    tickets, services, presence = signing_in_with(t, errors={'000000000001': [PREAUTHENTICATION_REQUIRED],
                                                             'player_one': [CLOCK_IS_WRONG, PREAUTHENTICATION_REQUIRED]})
    tickets.granted[7] = 0x80150001, 0
    t.run(200)
    sound(tickets, services)
    t.expect('a', *[LOGGED_ON, 'service 6: 0, port 1006', 'service 7: 80150001, port 0'] * 2, *GONE)


@run
def signing_in_refused(t):
    """The ticket server does not know the player; the second time it does not take the proof that the key is known."""
    tickets, services, presence = signing_in_with(t, errors={'player_one': [UNKNOWN_USER, WRONG_KEY]})
    t.run(200)
    sound(tickets, services)
    presence.expect()
    t.expect('a', UNKNOWN, UNKNOWN, *GONE)


@run
def signing_in_late(t):
    """The ticket servers are silent for five seconds; then answers of the router are lost, come late, or come twice."""
    tickets, services, presence = signing_in_with(t)
    tickets.silent_until = 5 * SECOND
    t.world.fate('home router', '.SLD.SL.DS')
    t.run(300)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, FETCH_LISTS)
    t.expect('a', LOGGED_ON, LOGGED_ON, *GONE)


@run
def signing_in_silence(t):
    """No ticket server ever answers."""
    tickets, services, presence = signing_in_with(t)
    tickets.silent_until = 10000 * SECOND
    t.run(300)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, *GONE)


@run
def signing_in_presence_fails(t):
    """The presence server answers that it cannot, then not at all."""
    tickets, services, presence = signing_in_with(t)
    presence.faults = [Answer(status=500), None]
    t.run(300)
    sound(tickets, services)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, *GONE)


@run
def changing_players(t):
    """Two players sign in, one goes; then the server ends the connection."""
    tickets, services, presence = with_presence(t)
    when(t, 'the logon goes on', services.hang_up, t.world)
    t.run(300)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, 'player 0: 1001', 'player 1: 1002', 'XOnlineChangeLogonUsers: 0', 'the change: 1513f0', 'the change: 1513f1, results 0',
             'player 1: 1002', 'the logon goes on: 1510f0', 'the end of it: 80151004', 'still in use: 0')


@run
def changing_places(t):
    """The second player takes the place of the first one, while the server is slow with the list of this player's messages. It arrives at the new place."""
    tickets, services, presence = with_presence(t)
    server = MessageServer(services, presence)
    server.put(0x1002, 0x3002, 'boris', b'', time=314_000_000, minutes=43200)
    server.faults[LIST] = [4]
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, 'XOnlineChangeLogonUsers: 0', 'player 0: 1002', 'the messages of player 0: 0, 1', 'message 1 from boris', 'still in use: 0')


@run
def guests(t):
    """Of two players the one who was here last comes first in the list of accounts. A guest plays on the account of another player, and never without."""
    tickets, services, server = with_presence(t)
    t.run(200)
    sound(tickets, services)
    server.expect(FETCH_LISTS, FETCH_LISTS, TELL_PRESENCE)
    _, number, state = struct.unpack('<4xBQI', server.seen[-1][1])
    if (number, state) != (0x1002, ONLINE | JOINABLE | ONE_GUEST):
        raise Failed(f'the presence server has heard of {number:x} the state {state:x}')
    one, two = 'an account: 1001, player one', 'an account: 1002, player two'
    t.expect('a', one, two, LOGGED_ON, two, one, 'XOnlineLogon: ' + LONELY_GUEST, 'XOnlineLogon: 0', LOGGED_ON, 'player 0: 1002, player two, result 0, flags 0',
             'player 1: 1002, player two, result 0, flags 30001', 'still in use: 0')


def with_a_lease(t, router):
    """The usual service, but the address of the console is lent, and the home router knows UPnP. Returns that one, too."""
    tickets, services, presence = with_presence(t, home_router=router)
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.1']))
    return tickets, services, next(machine for machine in t.world.machines if isinstance(machine, router))


class SlowRouter(PortRouter):
    """It does not hear the first two searches, and another device has the port that is wanted first. With the spaces behind it its description is as long as
    one may be: it has to fit into s_router_task::buffer with a zero behind it."""
    deaf_to, replies, description = 2, [('taken', 500), ('reply', 200)], TEXTS['description'].ljust(0x3000 - 1)


class StubbornRouter(PortRouter):
    replies = [('refused', 500)]


class DeafRouter(PortRouter):
    deaf_to = 1000


def asks(port):
    """What the console asks a home router for: that what comes for this port outside goes to the same port of the console."""
    return (f'AddPortMapping of WANIPConnection: RemoteHost=, ExternalPort={port}, Protocol=UDP, InternalPort={port}, InternalClient=192.0.2.1, Enabled=1, '
            'LeaseDuration=0')


@run
def home_router(t):
    """The home router is found at the third attempt, and passes on another port than the one that was wanted first."""
    tickets, services, router = with_a_lease(t, SlowRouter)
    t.run(200)
    sound(tickets, services)
    path, first, second = router.asked_for
    other = int(second.partition('ExternalPort=')[2].partition(',')[0])         # any one behind 5000
    if (path, first, second) != ('/router.xml', asks(3074), asks(other)) or other < 5000:
        raise Failed(f'the home router was asked for {router.asked_for}')
    t.expect('a', PORT_WANTED, LOGGED_ON, PORT_NOT_WANTED, LOGGED_ON, PORT_NOT_WANTED, 'still in use: 0')


@run
def home_router_refuses(t):
    """The home router does not pass a port on. The logon goes on without."""
    t.name = 'home_router'
    tickets, services, router = with_a_lease(t, StubbornRouter)
    t.run(200)
    sound(tickets, services)
    if router.asked_for != ['/router.xml', asks(3074)] * 2:
        raise Failed(f'the home router was asked for {router.asked_for}')
    t.expect('a', PORT_WANTED, LOGGED_ON, PORT_WANTED, LOGGED_ON, PORT_WANTED, 'still in use: 0')


@run
def home_router_is_deaf(t):
    """The home router does not know UPnP. The logon waits six seconds for it, then goes on."""
    t.name = 'home_router'
    tickets, services, router = with_a_lease(t, DeafRouter)
    t.run(200)
    sound(tickets, services)
    t.expect('a', PORT_WANTED, LOGGED_ON, PORT_NOT_WANTED, LOGGED_ON, 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('message_tasks.cpp', '\ttask->user = user;\n}', '}', 'the messages of a player who changes places arrive at the old place'),
    ('console_account.cpp', '\tif (use_saved)\n', '\tif (!use_saved)\n', 'the console asks for a new account although one is saved'),
    ('kerberos_requests.cpp', '\tkerberos_set_clock(time);\n', '', 'the clock stays wrong when the ticket server says what time it is'),
    ('logon.cpp', 'services[i].ticket = task->services[i].ticket;', ';', 'the services keep the tickets of the players before the change'),
    ('router_task.cpp', 'router_choose_port(task);', ';', 'a port that another device has is wanted again and again'),
    ('accounts.cpp', 'if (last_used[i] < record.last_used)', 'if (0)', 'the accounts come in the order of their places on the disk'),
    ('logon_start.cpp', 'task->users[i].flags |= k_flags_of_guests;', ';', 'a guest is not told from the owner of the account'),
]
