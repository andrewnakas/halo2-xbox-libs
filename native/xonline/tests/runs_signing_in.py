"""Runs in which players sign in and out (native/xonline/programs/signing_in.cpp): with all servers well, and with each of them failing in its own way."""
import struct

from compare_values import in_the_executable
from consoles import Failed, Runs, mac
from machines import DhcpServer, NameServer
from message_server import LIST, MessageServer
from online_service import TELL_PRESENCE
from online_world import MATCHES, sound, when
from port_router import PortRouter
from texts import TEXTS
from presence_server import ASKS_US, FETCH_LISTS, FRIENDS, LOST, REFUSED, with_presence
from streams import Answer
from ticket_server import CLOCK_IS_WRONG, PREAUTHENTICATION_REQUIRED
from world import SECOND

UNKNOWN_CLIENT, WRONG_KEY, INTEGRITY = 6, 0x18, 31      # codes of the ticket servers (RFC 4120)
SILENCE = None                              # no answer at all
OUTDATED = 0x8015190c                       # k_logon_account_outdated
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
def next_evening(t):
    """The same, but the console was switched off in between: the library reads the account and the tickets from the disk."""
    tickets, services, presence = with_presence(t)
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, FETCH_LISTS)
    t.expect('a', *[LOGGED_ON, 'player 0: 1001, player one, result 0', 'service 6: 0, port 1006'] * 2, 'still in use: 0')


@run
def account_on_a_memory_unit(t):
    """Two accounts come on memory units: that of a friend, and a newer one of the first player, whose key on the disk is not good anymore."""
    tickets, services, presence = with_presence(t)
    t.run(200)
    sound(tickets, services)
    t.expect('a', 'an account: 1001, player one', 'an account: 1002, player two', 'where the account is: e0000000', 'where the account is: a0000000', LOGGED_ON,
             'player 0: 1001, player one, result 0', 'player 1: 1002, player two, result 0', 'still in use: 0')


@run
def signing_in_errors(t):
    """The ticket server first wants data back, then says that the clock is wrong; one service is refused."""
    tickets, services, presence = signing_in_with(t, errors={'000000000001': [PREAUTHENTICATION_REQUIRED],
                                                             'player_one': [CLOCK_IS_WRONG, PREAUTHENTICATION_REQUIRED]})
    tickets.granted[7], tickets.errors_in_full = (0x80150001, 0), True
    t.run(200)
    sound(tickets, services)
    t.expect('a', *[LOGGED_ON, 'service 6: 0, port 1006', 'service 7: 80150001, port 0'] * 2, *GONE)


@run
def signing_in_refused(t):
    """The ticket server does not know the player; the second time it does not take the proof that the key is known."""
    tickets, services, presence = signing_in_with(t, errors={'player_one': [UNKNOWN_CLIENT, WRONG_KEY]})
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


def second_player(t, change=lambda *servers: None):
    """The program of second_player_joins, in which something changes at the servers as soon as the first player is signed in."""
    t.name = 'second_player_joins'
    tickets, services, presence = with_presence(t)
    when(t, LOGGED_ON, change, tickets, presence)
    t.run(200)
    sound(tickets, services)


@run
def second_player_joins(t):
    """A player signs in, then a second one joins."""
    second_player(t)
    t.expect('a', LOGGED_ON, 'the change: 1513f1, results 0', 'player 0: 1001', 'player 1: 1002, player two, result 0', LOGGED_ON, 'still in use: 0')


@run
def second_player_must_wait(t):
    """The ticket servers are silent when the second player joins. The first one stays signed in, and the second attempt works."""
    def fall_silent(tickets, presence):
        tickets.silent_until = t.world.time + 15 * SECOND
    t.left_behind = None
    second_player(t, fall_silent)
    t.expect('a', LOGGED_ON, 'the change: 80151001', 'player 0: 1001', LOGGED_ON, 'the change: 1513f1, results 0', 'player 1: 1002', LOGGED_ON)


@run
def second_player_is_refused(t):
    """The presence server refuses the lists when the second player joins. Then no change works anymore; the first player stays signed in."""
    t.left_behind = None
    second_player(t, lambda tickets, presence: presence.list_results.append(REFUSED))
    t.expect('a', LOGGED_ON, *['the change: 80151300', 'player 0: 1001', LOGGED_ON] * 2)


@run
def second_player_and_a_lost_session(t):
    """The same, but the server says that it does not know the session anymore: the library deletes the saved tickets of the services as well."""
    t.left_behind = None
    second_player(t, lambda tickets, presence: presence.list_results.append(LOST))
    t.expect('a', LOGGED_ON, *['the change: 80151300', 'player 0: 1001', LOGGED_ON] * 2)


@run
def second_player_lacks_a_service(t):
    """The ticket server refuses the service for matches when the second player joins. The first player has it, so the change fails, and this one plays on."""
    t.left_behind = None
    second_player(t, lambda tickets, presence: tickets.granted.update({MATCHES: (0x80150001, 0)}))
    t.expect('a', LOGGED_ON, *['the change: 80151300', 'player 0: 1001', LOGGED_ON] * 2)


@run
def one_of_two_is_refused(t):
    """The ticket for the services says that one of two players must not play online."""
    t.name = 'changing_players'
    tickets, services, presence = with_presence(t)
    tickets.about_users = 0, 0x80151006, *(0,) * 6
    when(t, 'the logon goes on', services.hang_up, t.world)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, 'player 0: 1001, player one, result 0', 'player 1: 1002, player two, result 80151006', 'the change: 1513f1, results 0',
             'player 1: 1002', 'still in use: 0')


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


@run
def all_services(t):
    """A logon for fourteen services, for which the ticket has a longer form; a second logon and a second change of the players at the same time are refused,
    and so is a logon without a cable."""
    tickets, services, presence = with_presence(t)
    when(t, 'without the cable', t.world.cable, 'a', False)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, 'service 8: 0, port 1008', 'service 19: 0, port 1019', 'a second logon: 80150009', 'XOnlineChangeLogonUsers: 0',
             'a second change: 80150009', 'the change: 1513f1', 'player 1: 1001', 'XOnlineLogon: 80151000', GONE[1])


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
def network_without_a_router(t):
    """The local network lends addresses, but has no way out of it. No logon can begin."""
    t.name = 'home_router'
    tickets, services, presence = with_presence(t)
    t.world.add_machine(DhcpServer(mac(67), ['192.0.2.1'], router='0.0.0.0'))
    t.run(200)
    t.expect('a', PORT_WANTED, CANNOT_LOG_ON, PORT_WANTED, CANNOT_LOG_ON, PORT_WANTED, 'still in use: 0')


@run
def home_router_is_deaf(t):
    """The home router does not know UPnP. The logon waits six seconds for it, then goes on."""
    t.name = 'home_router'
    tickets, services, router = with_a_lease(t, DeafRouter)
    t.run(200)
    sound(tickets, services)
    t.expect('a', PORT_WANTED, LOGGED_ON, PORT_NOT_WANTED, LOGGED_ON, 'still in use: 0')


# ---- one server fails in the middle of a logon, or between two

def signing_in_with_refusals(t, first, last, code):
    """Runs the program of signing_in while the ticket servers answer to the requests from `first` to `last` with this error, or not at all."""
    t.left_behind = None
    tickets, services, presence = signing_in_with(t)
    tickets.refuses = first, last, code
    t.run(300)
    sound(tickets, services)


@run
def console_is_unknown(t):
    """The ticket server knows the player, but not the console. At the second logon it does not know the player either."""
    signing_in_with_refusals(t, 3, 99, UNKNOWN_CLIENT)
    t.expect('a', CANNOT_LOG_ON, UNKNOWN, 'nobody is logged on')


@run
def ticket_is_not_taken(t):
    """The server that gives the ticket for the services does not take the one for the player and the console, not even a new one."""
    signing_in_with_refusals(t, 4, 99, INTEGRITY)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'nobody is logged on')


@run
def services_ticket_is_lost(t):
    """The first question for the ticket for the services gets no answer."""
    signing_in_with_refusals(t, 4, 4, SILENCE)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'nobody is logged on')


@run
def services_ticket_never_comes(t):
    """No question for the ticket for the services gets an answer."""
    signing_in_with_refusals(t, 4, 99, SILENCE)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'nobody is logged on')


@run
def clock_is_never_right(t):
    """The ticket servers say that the clock of the console is wrong, however often it sets it. The console gives up after the third time: at the first logon
    with the ticket for the player, at the second one with its own account."""
    signing_in_with_refusals(t, 3, 99, CLOCK_IS_WRONG)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'nobody is logged on')


@run
def clock_is_never_right_for_the_services(t):
    """The same, but only for the ticket for the services."""
    signing_in_with_refusals(t, 4, 99, CLOCK_IS_WRONG)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'nobody is logged on')


@run
def saved_tickets_stand_in(t):
    """When the player signs in again the saved tickets are past the middle of their time, and the ticket servers are silent. The old tickets have to do."""
    tickets, services, presence = signing_in_with(t)
    tickets.life, tickets.refuses = 200, (5, 99, SILENCE)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'still in use: 0')


@run
def saved_tickets_stand_in_later(t):
    """The same after the console was switched off: the old tickets are read from the disk."""
    t.name = 'next_evening'
    tickets, services, presence = with_presence(t)
    tickets.life, tickets.refuses = 200, (5, 99, SILENCE)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'still in use: 0')


@run
def saved_tickets_are_over(t):
    """The time of the saved tickets has ended before the second logon, which gets new ones."""
    tickets, services, presence = signing_in_with(t)
    tickets.life = 2
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'still in use: 0')


@run
def saved_tickets_are_not_taken(t):
    """The services do not answer to the saved tickets. After a while the library asks for new ones, and these work."""
    tickets, services, presence = signing_in_with(t)

    def fall_deaf():
        services.deaf_to = 7
    when(t, 'XOnlineTaskClose', fall_deaf)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'still in use: 0')


@run
def account_is_outdated(t):
    """At the second logon the server for the tickets of the services wants the console to have a new account. The console gets one, and all goes well."""
    tickets, services, presence = signing_in_with(t)

    def outdate():
        tickets.status, count = OUTDATED, tickets.count
        t.world.run(until=lambda world: tickets.count > count)
        tickets.status = 0
    when(t, 'XOnlineTaskClose', outdate)
    t.run(200)
    sound(tickets, services)
    t.expect('a', LOGGED_ON, LOGGED_ON, 'still in use: 0')


@run
def account_stays_outdated(t):
    """The same server is not content with the new account either."""
    tickets, services, presence = signing_in_with(t)
    tickets.status = OUTDATED
    t.run(200)
    sound(tickets, services)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'still in use: 0')


def name_server(t):
    return next(machine for machine in t.world.machines if isinstance(machine, NameServer))


@run
def ticket_servers_are_not_known(t):
    """The name server does not know the ticket servers. At the second logon it does."""
    tickets, services, presence = signing_in_with(t)
    server = name_server(t)
    names, server.names = server.names, {}
    when(t, 'XOnlineTaskClose', lambda: server.names.update(names))
    t.run(200)
    sound(tickets, services)
    t.expect('a', CANNOT_LOG_ON, LOGGED_ON, 'still in use: 0')


@run
def name_server_is_silent(t):
    """The name server does not answer. At the second logon it does."""
    tickets, services, presence = signing_in_with(t)
    server = name_server(t)
    server.silent = set(server.names)
    when(t, 'XOnlineTaskClose', server.silent.clear)
    t.run(200)
    sound(tickets, services)
    t.expect('a', CANNOT_LOG_ON, LOGGED_ON, 'still in use: 0')


@run
def services_are_deaf(t):
    """The services never answer to a ticket. The logon tries it twice."""
    tickets, services, presence = signing_in_with(t)
    services.deaf_to = 99
    t.run(200)
    sound(tickets)
    t.expect('a', CANNOT_LOG_ON, CANNOT_LOG_ON, 'still in use: 0')


@run
def presence_refuses(t):
    """The presence server does not take the player, and at the second logon it does not know the session."""
    tickets, services, presence = signing_in_with(t)
    presence.list_results = [REFUSED, LOST]
    t.run(200)
    sound(tickets, services)
    t.expect('a', 'the logon: 80151003', 'the logon: 80151004', 'still in use: 0')


@run
def connection_ends_before_the_lists(t):
    """The presence server ends the connection while the console waits for its lists: once with the reason that the player is wanted elsewhere, once without."""
    tickets, services, presence = signing_in_with(t)
    presence.faults = [None, None]
    asks_for_lists = in_the_executable('g_online_presence_paths')[0]
    for reason in 2, 0:
        t.world.run(until=lambda world: any(path == asks_for_lists for _, path in services.asked))
        services.hang_up(t.world, reason)
        services.asked.clear()
    t.run(200)
    sound(tickets, services)
    t.expect('a', 'the logon: 80151005', 'the logon: 80151004', 'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('logon.cpp', 'ticket->long_ports[i]', 'ticket->short_ports[i]', 'of fourteen services the last ones get the ports of the first ones'),
    ('message_tasks.cpp', '\ttask->user = user;\n}', '}', 'the messages of a player who changes places arrive at the old place'),
    ('console_account.cpp', '\tif (use_saved)\n', '\tif (!use_saved)\n', 'the console asks for a new account although one is saved'),
    ('kerberos_requests.cpp', '\tkerberos_set_clock(time);\n', '', 'the clock stays wrong when the ticket server says what time it is'),
    ('logon.cpp', 'if (SUCCEEDED(services[i].result) && FAILED(task->services[i].result))', 'if (0)',
     'a service that the new players may not use is gone for those who had it'),
    ('logon.cpp', 'services[i].ticket = task->services[i].ticket;', ';', 'the services keep the tickets of the players before the change'),
    ('router_task.cpp', 'router_choose_port(task);', ';', 'a port that another device has is wanted again and again'),
    ('accounts.cpp', 'if (last_used[i] < record.last_used)', 'if (0)', 'the accounts come in the order of their places on the disk'),
    ('logon_start.cpp', 'task->users[i].flags |= k_flags_of_guests;', ';', 'a guest is not told from the owner of the account'),
    ('friends_start.cpp', '\t\t\tplayers[i].flags |= k_player_messages_loading;\n', '', 'the messages of a new player seem to be there before they are'),
    ('accounts.cpp', 'if (users[i].time < account->time)', 'if (0)', 'of two copies of an account the first one counts, not the newer one'),
    ('kerberos_read.cpp', 'READ_FIELD(CONTEXT(3), asn1_read_int(item', 'READ_FIELD(CONTEXT(2), asn1_read_int(item',
     'an error that repeats the time of the question is not understood'),
    ('console_ticket.cpp', '\t\t\t\tif (ticket_key_decipher(task->ticket->key, task->ticket->digest))\n\t\t\t\t{\n\t\t\t\t\tGetSystemTimeAsFileTime(&now);',
     '\t\t\t\tif (0)\n\t\t\t\t{\n\t\t\t\t\tGetSystemTimeAsFileTime(&now);', 'a ticket that has to be read from the disk first is not used'),
    ('services_ticket.cpp', 'task->attempt++;', 'task->attempt = g_online_ticket_tries;', 'a question for the ticket for the services is not asked again'),
    ('console_ticket.cpp', 'if (FAILED(task->result) && !current->new_tickets && task->old_ticket != 0)', 'if (0)',
     'an old ticket does not stand in when no server gives a new one'),
    ('logon.cpp', 'if (!task->reconnected)', 'if (0)', 'when the services do not take the saved tickets the logon ends without a try with new ones'),
    ('logon.cpp', 'task->status = result == k_presence_error_2001 ? k_online_presence_refused : k_logon_presence_failed;', 'task->status = k_logon_presence_failed;',
     'a player whom the presence server refuses does not hear the reason'),
    ('logon.cpp', 'if (task->saved_ticket || task->saved_machine)', 'if (0)', 'a console whose account is too old does not get a new one'),
    ('ticket_request.cpp', '\t\t\t\tserver->state = k_server_timed_out;', '\t\t\t\tserver->state = k_server_known;',
     'when the name server is silent the ticket servers count as found all the same'),
    ('ticket_request.cpp', 'if (task->repetitions < k_ticket_repetitions)', 'if (1)', 'a ticket server that always finds the clock wrong is asked for ever'),
    ('services_ticket.cpp', 'if (task->repetitions < k_ticket_repetitions)', 'if (1)', 'the same with the ticket for the services'),
]
