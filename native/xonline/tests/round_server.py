"""The server for the arbitration of the made-up service: it collects what consoles say about a round. The layouts are those of the comments in
src/xonline/arbitration.cpp and stats_changes.cpp."""
import struct

from compare_values import in_the_executable
from consoles import Failed
from online_world import ARBITRATION
from streams import Answer, answer_or_fault

CHANGES, DATA = 0x100, 0x80                 # what a report has, in its flags
CONSOLES, GROUPS = 0x2000, (0x800, 0x400, 0x200)
TEAMS_ALONG = 8                             # in those of a registration
TEXT, USER = 6, 7                           # types of values
SIZES = {0: 0, 1: 1, 2: 2, 3: 4, 4: 8, 5: 8, USER: 8}


class Reader:
    """Takes values out of bytes, one after the other."""

    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, size):
        if self.at + size > len(self.data):
            raise ValueError(f'{len(self.data)} bytes are too few')
        self.at += size
        return self.data[self.at - size:self.at]

    def number(self, size):
        return int.from_bytes(self.take(size), 'little')

    def numbers(self, size):
        """A byte that tells how many, and the numbers."""
        return [self.number(size) for _ in range(self.number(1))]


class RoundServer:
    """faults: name of a page -> a list for its next requests, see answer_or_fault."""

    def __init__(self, services, title=0x12345678):
        self.title, self.seen = title, []
        pages = {'register': self.register, 'extend': self.extend, 'report': self.report}
        self.faults = {name: [] for name in pages}
        for name, page in pages.items():
            services.pages[ARBITRATION, in_the_executable(f'g_online_arbitration_{name}_path')[0]] = lambda request, time, name=name, page=page: answer_or_fault(
                self.faults[name], lambda: Answer(page(Reader(request.body))))

    def head(self, body):
        """What each message begins with: a version, flags, the title, the session, the round. Returns the flags and the session."""
        version, flags, title, session, round_number = struct.unpack('<HHIQQ', body.take(24))
        if (version, title) != (1, self.title) or round_number == 0:
            raise ValueError(f'version {version}, title {title:x}, round {round_number:x}')
        return flags, session

    def register(self, body):
        """The answer lists the consoles that are registered, each with its users: here two, one of which nobody has seen. With the flag for it the teams of
        the users stand behind the message, in a form that is only kept here."""
        said = 'register', *self.head(body), body.number(2)
        teams = body.take(len(body.data) - body.at)
        self.seen.append((*said, teams) if said[1] & TEAMS_ALONG else said)
        consoles = (0x51, [0x1001]), (0x52, [0x3001, 0x3002])
        return struct.pack('<H', len(consoles)) + b''.join(
            struct.pack('<QBB', number, 0, len(users)) + b''.join(struct.pack('<QI', user, 0) for user in users) for number, users in consoles)

    def extend(self, body):
        self.seen.append(('extend', *self.head(body), body.number(2)))
        return b''

    def report(self, body):
        flags, session = self.head(body)
        self.seen.append(('report', flags, session))
        if flags & CONSOLES:
            self.seen.append(('consoles', len(body.numbers(8))))
        for group in GROUPS:
            if flags & group:
                text = body.take(body.number(1)).decode()
                self.seen.append(('group', group, text, len(body.numbers(8)), body.numbers(8)))
        if flags & CHANGES:
            size = body.number(4)
            self.changes(Reader(body.take(size)))
        if flags & DATA:
            self.seen.append(('data', body.take(body.number(4))))
        if body.at != len(body.data):
            raise ValueError(f'{len(body.data) - body.at} bytes are left over')
        return b'good'

    def changes(self, stream):
        """Changes of statistics: the title and their number, then each with its kind, the number of its values, and these, with their types."""
        title, count = struct.unpack('<IH', stream.take(6))
        for _ in range(count):
            kind, values = struct.unpack('<HH', stream.take(4))
            read = []
            for _ in range(values):
                type_of = stream.number(1)
                read.append(stream.take(stream.number(2)).decode() if type_of == TEXT else struct.unpack('<d', stream.take(8))[0] if type_of == 5
                            else stream.number(SIZES[type_of]))
            self.seen.append(('change', kind, read))
        if title != self.title or stream.at != len(stream.data):
            raise ValueError('the changes')

    def expect(self, *seen):
        """These messages have come, in this order."""
        if self.seen != list(seen):
            raise Failed(f'the server for rounds has got {self.seen}')
