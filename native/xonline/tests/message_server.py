"""The server for messages of the made-up service. The layouts are those of the comments in src/xonline/message_*.cpp. New messages and removals
initiated by the server are counted for each player; the counters go out with the notices of the presence server, and the console then asks for
what is new."""
import struct

from consoles import DATE, Failed
from online_world import MESSAGES
from streams import Answer, answer_or_fault

LIST, ONE, DETAILS, DELETE, SEND = 0xd, 0xe, 0xf, 0x10, 0x11
REPLIES = {LIST: 0x66, ONE: 0x67, DETAILS: 0x68, DELETE: 0x69, SEND: 0x6a}
NEW, KINDS, REMOVED = 3, 7, 11              # places of counters, each with three numbers behind it
START = 12_685_852_800                      # of the clock of the messages, the year 2003, in seconds from 1601
NOT_FOUND, REACHED, NOT_REACHED = 0x80155a01, 0x155a10, 0x80155a11            # the last two are made up


class Message:
    def __init__(self, number, sender, name, attributes, kind=1, flags=0, minutes=600, title=0x12345678, context=0, time=0):
        self.number, self.sender, self.name, self.attributes, self.kind, self.flags = number, sender, name, attributes, kind, flags
        self.minutes, self.title, self.context, self.time = minutes, title, context, time

    def head(self):
        return struct.pack('<QQIiIIHHB15s', self.sender, self.context, self.time, self.number, self.flags, self.title, self.minutes, len(self.attributes), self.kind,
                           self.name.encode())


class MessageServer:
    """boxes: player -> its messages by number. deaf: players whom no message reaches. faults: kind of a request -> a list for the next ones, see
    answer_or_fault."""

    def __init__(self, services, presence):
        self.presence, self.boxes, self.deaf = presence, {}, set()
        self.new, self.removed = {}, {}     # player -> new messages or removed numbers, newest first
        self.faults, self.seen = {kind: [] for kind in REPLIES}, []
        self.numbers = 0
        services.pages[MESSAGES, '/xpnfront/xmessaging.srf'] = self.page
        presence.more_counters.append(self.counters)

    def page(self, request, time):
        kind, size, _ = struct.unpack_from('<III', request.body)
        content = request.body[0x20:]
        if len(content) != size:
            raise ValueError(f'request {kind:x} has {len(content)} bytes, not {size}')
        answers = {LIST: self.list, ONE: self.one, DETAILS: self.details, DELETE: self.delete, SEND: self.send}
        return answer_or_fault(self.faults[kind], lambda: Answer(struct.pack('<I28x', REPLIES[kind]) + answers[kind](content, time)))

    def counters(self, player):
        """The counters of a player, in the form of notices: a stamp one higher than the count, and place and size in the low byte."""
        def one(place, count, numbers):
            return struct.pack('<I3I', count + 1 << 8 | place << 2 | 3, *(numbers + [0, 0, 0])[:3])
        new, removed = self.new.get(player, []), self.removed.get(player, [])
        kinds = [m.kind << 24 for m in new]
        return (one(NEW, len(new), [m.number for m in new]) + one(KINDS, len(new), kinds) if new else b'') + (one(REMOVED, len(removed), removed) if removed else b'')

    def put(self, player, *message, **more):
        """A new message for a player, without telling anybody."""
        self.numbers += 1
        self.presence.with_messages.add(player)
        self.boxes.setdefault(player, {})[self.numbers] = made = Message(self.numbers, *message, **more)
        return made

    def tell(self, player, message):
        """Counts it as new, and sends the notice."""
        self.new.setdefault(player, []).insert(0, message)
        self.presence.notice(player)

    def remove(self, player, number):
        """The message is gone, but not because the console has asked for it."""
        del self.boxes[player][number]
        self.removed.setdefault(player, []).insert(0, number)
        self.presence.notice(player)

    # ---- the requests

    def list(self, content, time):
        player, = struct.unpack('<Q', content)
        self.seen.append(('list', player))
        box = self.boxes.get(player, {})
        return struct.pack('<IH', 0, len(box)) + b''.join(message.head() for message in box.values())

    def one(self, content, time):
        player, number = struct.unpack('<QI', content)
        self.seen.append(('one', player, number))
        message = self.boxes.get(player, {}).get(number)
        return struct.pack('<I', 0) + message.head() if message else struct.pack('<I52x', NOT_FOUND)

    def details(self, content, time):
        player, number, to_set, to_clear = struct.unpack('<QIII', content)
        self.seen.append(('details', player, number))
        message = self.boxes.get(player, {}).get(number)
        if message is None:
            return struct.pack('<I52x', NOT_FOUND)
        message.flags = (message.flags | to_set) & ~to_clear
        return struct.pack('<I', 0) + message.head() + message.attributes

    def delete(self, content, time):
        player, number, block = struct.unpack('<QII', content)
        self.seen.append(('delete', player, number, block))
        self.boxes[player].pop(number, None)
        return struct.pack('<I', 0)

    def send(self, content, time):
        """The message for one or more players. Its attributes are not looked at: the console that gets them reads them."""
        sender, context, flags, title, minutes, size, count, kind, name = struct.unpack_from('<QQIIHHHB15s', content)
        users, attributes = struct.unpack_from(f'<{count}Q', content, 0x2e), content[0x2e + 8 * count:]
        if len(attributes) != size:
            raise ValueError(f'attributes of {len(attributes)} bytes, not {size}')
        self.seen.append(('send', sender, users, kind, flags))
        for user in users:
            if user not in self.deaf:
                self.tell(user, self.put(user, sender, name.rstrip(b'\0').decode(), attributes, kind, flags, minutes, title, context,
                                         (DATE + time) // 10_000_000 - START))
        return struct.pack('<IH', 0, count) + b''.join(struct.pack('<QI', user, NOT_REACHED if user in self.deaf else REACHED) for user in users)

    def expect(self, *seen):
        """These requests have come, in this order."""
        if self.seen != list(seen):
            raise Failed(f'the server for messages has got {self.seen}')
