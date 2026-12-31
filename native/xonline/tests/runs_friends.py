"""Runs about other players (native/xonline/programs/friends.cpp): friends, invitations, blocked users, players that the game watches, and invitations that
come as a message. Each has a second run with trouble: the packets of the service are lost, late or doubled, and some requests fail."""
import struct

from message_server import DETAILS, LIST, MessageServer
from online_service import TELL_PRESENCE
from consoles import Runs
from online_world import TROUBLE, sound, when
from presence_server import (ACCEPT, ANSWER_INVITATION, ASK_FRIEND, ASKS_US, BLOCK, FETCH_LISTS, FETCH_NEWS, FRIENDS, INVITE, REFUSE, REMOVE, STOP_WATCHING,
                             UNBLOCK, WATCH, WITHDRAW, with_presence)
from streams import Answer

ONE, ANNA, BORIS, CARLA, DORA = 0x1001, 0x3001, 0x3002, 0x3003, 0x3004
ONLINE, HIDDEN, JOINABLE = 1, 4, 0x10       # bits of what a player does
PEER_HEAD = 32                              # bytes of the news about one watched player in front of the data
THIS_GAME, OTHER_GAME = 0x12345678, 0x11112222
ASKS_TO_BE_A_FRIEND, INVITES, ASKS_FOR_A_COMPETITION, FOR_ANY_GAME = 2, 3, 6, 0x800000        # types of messages, and a flag
DONE, FAILED, TIMED_OUT, NOBODY, NOT_LOGGED_ON = '1500f0', '8007042a', '800705b4', '80152008', '80150002'   # results of a message
run = Runs()


def with_friends(t):
    """The player has a friend, and two others want to be one; somebody else is blocked."""
    tickets, services, presence = with_presence(t)
    presence.users[ONE].friends = {ANNA: FRIENDS, BORIS: ASKS_US, DORA: ASKS_US}
    presence.users[ONE].blocked = [CARLA]
    return tickets, services, presence


@run
def friends(t):
    """What friends do, also one who hides; asking by number and by name; yes to one who asks, no to another one; and the end of a friendship."""
    tickets, services, presence = with_friends(t)
    when(t, 'XOnlineNotificationSetState', presence.friend_does, ONE, ANNA, ONLINE | JOINABLE, THIS_GAME, 0x55, b'plays a map')
    services.send_notices(t.world)
    when(t, 'XOnlineFriendsRequestEx', presence.friend_does, ONE, ANNA, ONLINE | HIDDEN | JOINABLE, THIS_GAME, 0x56)
    services.send_notices(t.world)
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, TELL_PRESENCE, FETCH_NEWS, ASK_FRIEND, FETCH_NEWS, FETCH_NEWS, *[ASK_FRIEND, FETCH_NEWS] * 2, ACCEPT, FETCH_NEWS, REFUSE,
                    FETCH_NEWS, REMOVE, FETCH_NEWS)
    t.expect('a', 'friends: 3', '3001, anna, state 0', '3001, anna, state 11, title 12345678, session 0 55', 'its data: ' + b'plays a map'.hex(),
             'it ends: ' + DONE, '3001, anna, state 0, title 0, session 0 0', 'friends: 4', '3003, carla, state 40000000', 'it ends: ' + DONE, 'friends: 5',
             '1002, player two, state 40000000', 'it ends: ' + NOBODY, 'yes: 0', '3002, boris, state 0', 'no: 0', 'friends: 4', 'XOnlineFriendsRemove: 0', 'friends: 3',
             'once more: 1', 'still in use: 0')


@run
def friends_in_trouble(t):
    """The server says that it cannot take the second message, does not answer the third one, and gives an empty answer to the fourth one."""
    t.name = 'friends'
    tickets, services, presence = with_friends(t)
    when(t, 'XOnlineNotificationSetState', t.world.fate, 'home router', TROUBLE)
    when(t, 'XOnlineFriendsRequestByNameEx', presence.faults.extend, [Answer(status=500), None, Answer()])
    t.run(400)
    sound(tickets, services)
    t.expect('a', 'it ends: ' + DONE, 'friends: 4', 'it ends: ' + FAILED, 'it ends: ' + TIMED_OUT, 'yes: 0', 'XOnlineFriendsRemove: 0', 'still in use: 0')


@run
def invitations(t):
    """An invitation to two friends, their answers, and two invitations of theirs: no to the first one, yes to the other one."""
    tickets, services, presence = with_friends(t)
    presence.users[ONE].friends = {ANNA: FRIENDS, BORIS: FRIENDS}
    for text, title, session in ('XOnlineFriendsRevokeGameInvite', THIS_GAME, 0x77), ('XOnlineFriendsAnswerGameInvite', OTHER_GAME, 0x78):
        when(t, text, presence.friend_does, ONE, BORIS, ONLINE | JOINABLE, title, session)
        presence.friend_invites(ONE, BORIS, session)
        services.send_notices(t.world)
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, TELL_PRESENCE, INVITE, FETCH_NEWS, WITHDRAW, FETCH_NEWS, FETCH_NEWS, ANSWER_INVITATION, FETCH_NEWS, FETCH_NEWS)
    t.expect('a', '3001, anna, state 4000000', 'it ends: ' + DONE, '3001, anna, state 14000000', '3002, boris, state 24000000', '3001, anna, state 0',
             '3002, boris, state 2c000011, title 12345678, session 0 77', 'XOnlineFriendsAnswerGameInvite: 0', '3002, boris, state 24000011',
             'title 11112222, session 0 78', 'XOnlineFriendsJoinGame: 1500f0', 'XOnlineFriendsGetAcceptedGameInvite: 0, from 3002 to 1001, session 0 78',
             'XOnlineFriendsGetAcceptedGameInvite: 1', 'still in use: 0')


@run
def invitations_in_trouble(t):
    """The server refuses the invitation, and tells of that of the friend twice."""
    t.name = 'invitations'
    tickets, services, presence = with_friends(t)
    presence.users[ONE].friends = {ANNA: FRIENDS, BORIS: FRIENDS}
    when(t, 'XOnlineNotificationSetState', t.world.fate, 'home router', TROUBLE)
    presence.faults.append(Answer(status=500))
    when(t, 'XOnlineFriendsRevokeGameInvite', presence.friend_does, ONE, BORIS, ONLINE | JOINABLE, OTHER_GAME, 0x78)
    for _ in range(2):
        presence.friend_invites(ONE, BORIS, 0x78)
    services.send_notices(t.world)
    t.run(400)
    sound(tickets, services)
    t.expect('a', 'it ends: ' + FAILED, '3002, boris, state c000011, title 11112222', 'XOnlineFriendsGetAcceptedGameInvite: 0, from 3002', 'still in use: 0')


@run
def answers_to_invitations(t):
    """A message with an invitation waits when the friends are first looked at. Anna invites to another game and gets a yes. Boris has gone before the answer
    comes, invites to another session, and is no friend anymore then."""
    tickets, services, presence = with_friends(t)
    presence.users[ONE].friends = {ANNA: FRIENDS, BORIS: FRIENDS}
    server = MessageServer(services, presence)
    server.put(ONE, ANNA, 'anna', b'', kind=INVITES, time=314_000_000, minutes=43200)

    def now(*rows):
        for who, session, title in rows:
            presence.friend_does(ONE, who, ONLINE | JOINABLE if session else 0, title, session)
            if session:
                presence.friend_invites(ONE, who, session)
        services.send_notices(t.world)
    when(t, 'and opened again', now, (ANNA, 0x71, OTHER_GAME), (BORIS, 0x72, THIS_GAME))
    when(t, 'yes to Anna', now, (BORIS, 0, 0))
    when(t, 'too late', now, (BORIS, 0x73, THIS_GAME))
    t.run(200)
    sound(tickets, services)
    t.expect('a', '3001, anna, state 14000000', 'and opened again', '3001, anna, state 1c000011, title 11112222, session 0 71', '3002, boris, state 8000011',
             'yes to Anna: 0', '3001, anna, state 11', 'too late: 0', '3002, boris, state 8000011, title 12345678, session 0 73', 'to the session before: 0',
             'no friend anymore: 0', 'friends: 1', 'no friend anymore: ' + NOBODY, 'who has not asked: 1', 'whom the player has asked: 80152004',
             'a stranger: ' + NOBODY, 'still in use: 0')


@run
def blocked_users(t):
    """The list of the blocked: read, one more, one less."""
    tickets, services, presence = with_friends(t)
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, BLOCK, UNBLOCK)
    t.expect('a', 'blocked: 1', 'blocked: 3003', 'blocked: 2', 'blocked: 3003', 'blocked: 3001', 'blocked: 1', 'blocked: 3001', 'still in use: 0')


@run
def blocked_users_in_trouble(t):
    """The server has no answer to the one who is blocked, and refuses to unblock the other one."""
    t.name = 'blocked_users'
    tickets, services, presence = with_friends(t)
    t.world.fate('home router', TROUBLE)
    when(t, 'XOnlineMutelistGet', presence.faults.extend, [None, Answer(status=500)])
    t.run(200)
    sound(tickets, services)
    t.expect('a', 'blocked: 1', 'XOnlineMutelistAdd: 0', 'XOnlineMutelistRemove: 0', 'still in use: 0')


def tell_of_the_watched(t, services, presence):
    """The server tells what the watched players do, also one who is no friend and is not watched. The last news is as long as the console allows, k_news_room in
    presence_small.cpp: those of the watched come at its end, behind one with so many data that the console passes it over."""
    room = 0x1870 - 8 - sum(PEER_HEAD + size for size in (0, len(b'map two'), 0))         # 8: the counters
    for text, news in (('XOnlinePresenceSubmit', [(ANNA, ONLINE, THIS_GAME, 5, b'map one'), (CARLA, ONLINE | JOINABLE, THIS_GAME, 5)]),
                       ('XOnlinePresenceGetLatest', [(BORIS, ONLINE | HIDDEN, OTHER_GAME, 6), (DORA, ONLINE, THIS_GAME, 7)]),
                       ('XOnlinePresenceClear', [(DORA, ONLINE, THIS_GAME, 7, bytes(room)), (ANNA, ONLINE | JOINABLE, THIS_GAME, 8, b'map two'),
                                                (CARLA, 0, 0, 0)])):
        when(t, text, lambda news: [presence.peer_does(ONE, *row) for row in news], news)
        services.send_notices(t.world)


@run
def watched_players(t):
    """Three players are watched, then two."""
    tickets, services, presence = with_presence(t)
    tell_of_the_watched(t, services, presence)
    t.run(200)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, WATCH, *[FETCH_NEWS] * 3, WATCH, *[FETCH_NEWS] * 2, STOP_WATCHING)
    t.expect('a', 'in place 1: 3003, state 11, title 12345678', 'in place 2: 3001, state 1, title 12345678', 'its data: ' + b'map one'.hex(),
             'in place 2: 3002, state 0, title 0', 'XOnlinePresenceClear: 0', 'in place 1: 3003, state 0, title 0', 'in place 2: 3001, state 11',
             'its data: ' + b'map two'.hex(), 'still in use: 0')


@run
def watched_players_in_trouble(t):
    """The first message to the server fails, a later one has no answer."""
    t.name = 'watched_players'
    tickets, services, presence = with_presence(t)
    t.world.fate('home router', TROUBLE)
    when(t, 'XOnlinePresenceSubmit', presence.faults.append, Answer(status=503))
    when(t, 'XOnlinePresenceClear', presence.faults.append, None)
    t.run(400)
    sound(tickets, services)
    t.expect('a', 'XOnlinePresenceSubmit: 0', 'the list of the watched: ' + FAILED, 'XOnlinePresenceSubmit: 0', 'in place 1: 3003, state 0', 'still in use: 0')


def with_an_invitation(t, is_there=False):
    """Two of the watched players send a message: Anna wants to be a friend, Boris invites the player to a session of another game. is_there: both have done
    that before the player signs in, and the server is slow with the list."""
    tickets, services, presence = with_presence(t)
    server = MessageServer(services, presence)
    sent = {'time': 314_000_000, 'minutes': 43200}
    session = struct.pack('<HHBBHQ', 1, 8, 0x81, 5, 0, 0x78)    # one attribute, 8 bytes of data; its number and type, its place in the data; the data

    def send():
        server.tell(ONE, server.put(ONE, ANNA, 'anna', b'', kind=ASKS_TO_BE_A_FRIEND, **sent))
        server.tell(ONE, server.put(ONE, BORIS, 'boris', session, kind=INVITES, flags=FOR_ANY_GAME, title=OTHER_GAME, **sent))
    if is_there:
        server.faults[LIST].append(2)
        send()
        services.notices.clear()
    else:
        when(t, 'XOnlinePresenceSubmit', send)
        services.send_notices(t.world)
    return tickets, services, presence, server


def take_messages_away(t, services, server):
    """The server does that as soon as the player has answered the second time."""
    for action in (lambda: None, lambda: [server.remove(ONE, number) for number in (1, 2)]):
        when(t, 'XOnlineGameInviteAnswer', action)
    services.send_notices(t.world)


@run
def invited_by_message(t):
    """The mark of a watched player shows who has asked. No to the invitation, then yes; both messages go; the player invites both. The other game finds
    the invitation that got a yes."""
    tickets, services, presence, server = with_an_invitation(t)
    take_messages_away(t, services, server)
    t.run(300)
    sound(tickets, services)
    presence.expect(FETCH_LISTS, WATCH, ANSWER_INVITATION, ANSWER_INVITATION, INVITE, STOP_WATCHING)
    server.expect(('one', ONE, 1), ('one', ONE, 2), *[('details', ONE, 2)] * 3)
    t.expect('a', 'in place 1: 3001, state 80000000', *['its session: 0, 0 78 of title 11112222', 'it ends: ' + DONE] * 2, 'in place 1: 3001, state 0',
             'XOnlineGameInviteSend: 0', 'it ends: ' + DONE, 'XOnlineSaveLogonState: 0', 'its kind 4c, version 1, 516 bytes', f'after the end: {NOT_LOGGED_ON}',
             'XOnlineFriendsGetAcceptedGameInvite: 0, from 3002 to 1001, session 0 78', 'still in use: 0')


@run
def invited_before(t):
    """The invitation waits when the player signs in. The library reads it together with the list, because the game watches the one who has sent it."""
    t.name = 'invited_by_message'
    tickets, services, presence, server = with_an_invitation(t, is_there=True)
    take_messages_away(t, services, server)
    t.run(300)
    sound(tickets, services)
    server.expect(('list', ONE), *[('details', ONE, 2)] * 3, ('list', ONE))
    t.expect('a', 'in place 1: 3001, state 80000000', *['its session: 0, 0 78 of title 11112222', 'it ends: ' + DONE] * 2, 'in place 1: 3001, state 0',
             'XOnlineFriendsGetAcceptedGameInvite: 0, from 3002 to 1001, session 0 78', 'still in use: 0')


@run
def invited_by_message_in_trouble(t):
    """The library asks for the invitation as soon as it has come, and gets no answer; the game asks later and gets one. The first answer of the player is
    refused, the second one is not confirmed."""
    t.name = 'invited_by_message'
    tickets, services, presence, server = with_an_invitation(t)
    t.world.fate('home router', TROUBLE)
    server.faults[DETAILS].append(None)
    when(t, 'in place 2', presence.faults.extend, [Answer(status=500), None])
    take_messages_away(t, services, server)
    t.run(400)
    sound(tickets, services)
    server.expect(('one', ONE, 1), ('one', ONE, 2), *[('details', ONE, 2)] * 2)
    t.expect('a', *('XOnlineMessageDetails: 0', 'it ends: ' + DONE, 'XOnlineGameInviteAnswer: 0', 'it ends: ' + FAILED),
             *('XOnlineMessageDetails: 0', 'it ends: ' + DONE, 'XOnlineGameInviteAnswer: 0', 'it ends: ' + TIMED_OUT), 'it ends: ' + DONE,
             'XOnlineFriendsGetAcceptedGameInvite: 0, from 3002 to 1001', 'still in use: 0')


@run
def messages_of_friends(t):
    """Boris, a friend, invites the player, and Anna, who is watched, asks twice for a competition."""
    tickets, services, presence = with_friends(t)
    presence.users[ONE].friends = {ANNA: FRIENDS, BORIS: FRIENDS}
    server = MessageServer(services, presence)

    def send():
        presence.friend_does(ONE, BORIS, ONLINE | JOINABLE, session=0x78)
        presence.friend_invites(ONE, BORIS, 0x78)
        for sender, name, what in (BORIS, 'boris', {'kind': INVITES}), *[(ANNA, 'anna', {'kind': ASKS_FOR_A_COMPETITION, 'flags': 0x80, 'context': 9})] * 2:
            server.tell(ONE, server.put(ONE, sender, name, b'', time=314_000_000, minutes=43200, **what))
    when(t, 'XOnlinePresenceSubmit', send)
    services.send_notices(t.world)
    t.run(200)
    sound(tickets, services)
    server.expect(*[('one', ONE, number) for number in (1, 2, 3)], *[('delete', ONE, number, 0) for number in (1, 3, 2)])
    t.expect('a', '3002, boris, state 8000011', 'in place 1: 3001, state 400', 'messages: 3', 'XOnlineMessageDelete: 0', '3002, boris, state 11',
             'messages: 2', 'XOnlineMessageDelete: 0', 'in place 1: 3001, state 400', 'messages: 1', 'XOnlineMessageDelete: 0', 'in place 1: 3001, state 0',
             'still in use: 0')


# as in test_xonline.py
FAULTS = [
    ('friends_answers.cpp', 'list->entries[i].state &= ~k_friend_invited_us;', ';', 'a friend still seems to invite the player when the message is deleted'),
    ('presence_list.cpp', 'messages[i].type == message->type && messages[i].number != message->number', '0',
     'the mark of a watched player goes with the first of two messages'),
    ('friends_answers.cpp', 'body->block = answer == k_request_block;', 'body->block = answer != k_request_yes;', 'whoever is refused is blocked as well'),
    ('friends_entries.cpp', 'long first = a->state & k_friend_online;', 'long first = 0;', 'a friend who is online does not come before the others'),
    ('presence_list.cpp', 'peer->title_id = 0;', ';', 'a watched player who hides still shows the game'),
    ('friends_answers.cpp', 'friends_change_marks(players[player].friends, friends[i].id, k_friend_our_invite_bits, 0);', ';',
     'a friend still seems to be invited when the invitation was taken back'),
    ('friends_files.cpp', 'result = cache_remove(file, &query);', 'result = 0;', 'an accepted invitation is found a second time'),
    ('friends_answers.cpp', 'reply->accepted = 0;', 'reply->accepted = 1;', 'a no to an invitation reaches the server as a yes'),
    ('presence_list.cpp', 'peer->data.state.received_request = 1;', ';', 'a watched player who wants to be a friend gets no mark'),
    ('message_requests.cpp', 'if (invite->title_id != title_id || title_id == k_test_title)', 'if (0)', 'a yes to another game is not kept for that game'),
    ('client.cpp', 'id != k_service_presence && ', '', 'the logon that is kept for the next game names a service that this one adds by itself'),
    ('friends_lists.cpp', 'to->state &= k_friend_own_bits;', ';', 'a friend who hides is seen all the same'),
    ('friends_lists.cpp', 'friends_count_guests(*(qword *)&online_users[player].id) << k_guests_shift', '0', 'friends do not learn that a player has guests'),
    ('friends_answers.cpp', 'else if (memcmp(&found->session, &who->session, k_session_size) == 0)', 'else if (1)',
     'an answer to an invitation goes out though the friend is in another session by then'),
    ('message_server.cpp', '\t\t\t\t\twanted = entry->number;', '\t\t\t\t\t;', 'the library does not read an invitation that waited before the logon'),
]
