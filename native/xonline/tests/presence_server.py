"""The presence server of the made-up service: who is there, who are friends, who is blocked, who watches whom. Its two pages take messages, each with a
head of 32 bytes: the kind, the size of what follows, a number that the answer has again, and the number by which the service knows the console. What a
player has done is not told in the answer, which only says that the message has come: a notice goes through the channel, and the console then fetches the
news. The kinds and layouts are those of the comments in src/xonline/friends_*.cpp, blocked_users.cpp, message_requests.cpp and presence_*.cpp."""
import struct

from compare_values import in_the_executable
from consoles import Failed
from online_service import NOTICES, TELL_PRESENCE
from online_world import PRESENCE, SIGNATURES, online
from streams import Answer, answer_or_fault

FETCH_LISTS, LEAVE, FETCH_NEWS = 0x401, 0x400, 8
REMOVE, ACCEPT, REFUSE, BLOCK, UNBLOCK, WITHDRAW, ANSWER_INVITATION = 0x3ed, 0x3ee, 0x3ef, 0x3f0, 0x3f1, 0x3f3, 0x3f4
WATCH, STOP_WATCHING, ASK_FRIEND, INVITE = 0x412, 0x413, 0x416, 0x417
FRIENDS, ASKED_BY_US, ASKS_US = 0, 1, 2     # what somebody in a list is
FETCH_MESSAGES = 0x1512f1                   # a result: messages wait
REFUSED, LOST = 0x80152001, 0x80152005      # results that end the logon: the server does not take the player, or does not know the session anymore
CHANGES, STATES, INVITATIONS, ANSWERS, PEERS = 0, 2, 3, 4, 6         # kinds of news
CHANGE = {ASKED_BY_US: 1, ASKS_US: 2, FRIENDS: 3, None: 4}           # in news about the list: None = no friend anymore

SIGNING_KEY = bytes(range(100))              # a part that goes out with each signature, 0x50 bytes, and the key itself
USERS = {0x1001: 'player one', 0x1002: 'player two', 0x3001: 'anna', 0x3002: 'boris', 0x3003: 'carla', 0x3004: 'dora'}


class User:
    """name: as others see it. friends: number of a user -> what that one is; blocked, watched: numbers. The lists of friends and of
    blocked users have a version, which grows with each change."""

    def __init__(self, name):
        self.name, self.friends, self.blocked, self.watched = name, {}, [], []
        self.friends_version, self.blocked_version = 7, 3
        self.news = []                      # (kind, bytes) for this user, still to be fetched
        self.stamp = 0                      # of the last notice: only a newer one counts


class PresenceServer:
    """users: number -> User. faults: for the next requests, see answer_or_fault."""

    def __init__(self, services, users):
        self.services, self.users, self.faults, self.seen = services, users, [], []        # seen: (kind of the message, its body)
        self.with_messages = set()          # users for whom messages wait
        self.list_results = []              # what the next requests for lists get as the result, in place of the usual one
        self.more_counters = []             # of other servers: functions that get the number of a user and return counters in the form of a notice
        for path in in_the_executable('g_online_presence_paths'):
            services.pages[PRESENCE, path] = self.page
        services.told[TELL_PRESENCE] = self.state_told

    def page(self, request, time):
        return answer_or_fault(self.faults, lambda: Answer(self.read(request.body)))

    def read(self, body):
        """Reads the messages of a request and returns the answers to them."""
        said, at = b'', 0
        while at < len(body):
            kind, size, number = struct.unpack_from('<III', body, at)
            head, content = body[at:at + 0x20], body[at + 0x20:at + 0x20 + size]
            if len(content) != size:
                raise ValueError(f'message {kind:x} has {len(content)} bytes, not {size}')
            at += 0x20 + size
            self.seen.append((kind, content))
            answers = {FETCH_LISTS: self.lists, FETCH_NEWS: self.fetch, LEAVE: self.leave, REMOVE: self.remove, ACCEPT: self.accept, REFUSE: self.refuse,
                       BLOCK: self.block, UNBLOCK: self.unblock, WITHDRAW: self.withdraw, ANSWER_INVITATION: self.answer_invitation, ASK_FRIEND: self.ask,
                       INVITE: self.invite, WATCH: self.watch, STOP_WATCHING: self.stop_watching}
            said += answers[kind](head, content) or b''
        return said

    def reply(self, head, content):
        """An answer has the head of the message, with its own size."""
        return head[:4] + struct.pack('<I', len(content)) + head[8:] + content

    # ---- news

    def tell(self, user, kind, *entries):
        """Has news for a user, and sends the notice that there is some."""
        self.users[user].news += [(kind, entry) for entry in entries]
        self.notice(user)

    def notice(self, user):
        more = b''.join(counters(user) for counters in self.more_counters)
        self.services.notices.append(struct.pack('<Q', user) + self.counters(user) + more + bytes(4))

    def counters(self, user):
        """What waits for a user, a bit for each kind of news, in the form of a notice: a stamp and the size in front of it."""
        user, bits = self.users[user], 0
        for kind, _ in user.news:
            bits |= 1 << kind
        user.stamp += 1
        return struct.pack('<II', user.stamp << 8 | 1, bits)

    def fetch(self, head, content):
        number, kind = struct.unpack_from('<QH', content)
        user = self.users[number]
        entries = [entry for k, entry in user.news if k == kind]
        user.news = [(k, entry) for k, entry in user.news if k != kind]
        packed = b''.join(struct.pack('<IH', 0, len(entry)) + entry for entry in entries)
        return self.reply(head, struct.pack('<QHI6xHII', number, kind, 0, len(entries), 0, 2) + self.counters(number) + packed)

    def state_told(self, channel, number, content):
        """A console tells what its players do. The service confirms it."""
        self.seen.append((TELL_PRESENCE, content))
        return [self.services.say(channel, NOTICES, struct.pack('<I', number))]

    # ---- the lists

    def lists(self, head, content):
        """The lists of a user, but only those whose version is not the one that the console has."""
        number, size = struct.unpack_from('<QH', content)
        friends_version, blocked_version = struct.unpack_from('<II', content, 0x46)
        name = content[0x78:0x78 + size]
        user = self.users[number]
        if name != user.name.encode() + b'\0':
            raise ValueError(f'the name {name}')
        friends = [] if friends_version == user.friends_version else list(user.friends.items())
        blocked = [] if blocked_version == user.blocked_version else user.blocked
        entries = b''.join(struct.pack('<QHB', who, len(self.users[who].name) + 1, kind) + self.users[who].name.encode() + b'\0' for who, kind in friends)
        result = self.list_results.pop(0) if self.list_results else FETCH_MESSAGES if number in self.with_messages else 0
        return self.reply(head, struct.pack('<IIHIH', result, user.friends_version, len(friends), user.blocked_version, len(blocked)) + entries
                          + struct.pack(f'<{len(blocked)}Q', *blocked))

    def leave(self, head, content):
        struct.unpack('<Q', content)

    def change(self, user, other, kind, result=0):
        """Changes what `other` is for a user, and tells the user. result: of the request that asked for it, if it is refused."""
        mine = self.users[user]
        if result == 0:
            mine.friends_version += 1
            if kind is None:
                mine.friends.pop(other, None)
            else:
                mine.friends[other] = kind
        name = self.users[other].name.encode() + b'\0' if other in self.users else b'\0'
        self.tell(user, CHANGES, struct.pack('<IQHIH', mine.friends_version, other, CHANGE[kind], result, len(name)) + name)

    def ask(self, head, content):
        """A player asks somebody to become a friend, by number or by name."""
        user, other, flags, size = struct.unpack_from('<QQIH', content)
        name = content[0x16:0x26].split(b'\0')[0].decode()
        if other == 0:
            other = next((n for n, u in self.users.items() if u.name == name), 0)
        if len(content) != 0x26 + size:
            raise ValueError('the size of the message that goes along')
        self.change(user, other, ASKED_BY_US, 0 if other else 0x80152008)

    def accept(self, head, content):
        user, other = struct.unpack_from('<QQ', content)
        if self.users[user].friends.get(other) != ASKS_US:
            raise ValueError('nobody has asked')
        self.change(user, other, FRIENDS)

    def refuse(self, head, content):
        user, other, block = struct.unpack_from('<QQI', content)
        self.change(user, other, None)
        if block:
            self.block(head, content)

    def remove(self, head, content):
        user, other = struct.unpack_from('<QQ', content)
        self.change(user, other, None)

    def block(self, head, content):
        user, other = struct.unpack_from('<QQ', content)
        self.users[user].blocked.append(other)
        self.users[user].blocked_version += 1

    def unblock(self, head, content):
        user, other = struct.unpack_from('<QQ', content)
        self.users[user].blocked.remove(other)
        self.users[user].blocked_version += 1

    # ---- what friends do, and invitations

    def friend_does(self, user, friend, state, title=0x12345678, session=0, data=b''):
        """Tells a user what a friend does now. The data come in two parts."""
        half = len(data) // 2
        self.tell(user, STATES, struct.pack('<QIIQHH', friend, title, state, session, len(data) - half, half) + data[half:] + data[:half])

    def peer_does(self, user, peer, state, title=0x12345678, session=0, data=b''):
        """Tells a user what a watched player does now."""
        self.tell(user, PEERS, struct.pack('<QIIQH', peer, title, state, session, len(data)) + data)

    def friend_invites(self, user, friend, session):
        self.tell(user, INVITATIONS, struct.pack('<QQIQ', friend, session, 0x12345678, 0x5a5a))

    def invite(self, head, content):
        """A player invites some others to a session. The first one accepts, the others do not."""
        user, context, title, flags, count, size = struct.unpack_from('<QQIIHH', content)
        targets = struct.unpack_from(f'<{count}Q', content, 0x1c)
        if len(content) != 0x1c + 8 * count + size:
            raise ValueError('the size of an invitation')
        self.tell(user, ANSWERS, *(struct.pack('<Q16xH', target, i == 0) for i, target in enumerate(targets)))

    def answer_invitation(self, head, content):
        struct.unpack_from('<QQQH', content)

    def withdraw(self, head, content):
        user, session, count = struct.unpack_from('<QQH', content)
        struct.unpack_from(f'<{count}Q', content, 18)

    def watch(self, head, content):
        """A player wants to know what these do."""
        user, count = struct.unpack_from('<QH', content)
        self.users[user].watched = list(struct.unpack_from(f'<{count}Q', content, 10))

    def stop_watching(self, head, content):
        user, = struct.unpack('<Q', content)
        self.users[user].watched = []

    # ---- for the runs

    def expect(self, *kinds):
        """These messages have come, in this order, and no others."""
        seen = [kind for kind, _ in self.seen]
        if seen != list(kinds):
            raise Failed(f'the presence server has got {" ".join(f"{kind:x}" for kind in seen)}')


def with_presence(t, **options):
    """The online service (online_world.py) with its presence server and the page that gives the key for signatures. Returns the three servers."""
    tickets, services = online(t, **options)
    presence = PresenceServer(services, {number: User(name) for number, name in USERS.items()})
    services.pages[SIGNATURES, '/xsig/GetSigningKey.ashx'] = lambda request, time: Answer(SIGNING_KEY)
    return tickets, services, presence
