"""The server for matches of the made-up service. It keeps the sessions that consoles offer, and gives them to those that search. The layout of the messages
is that of the comments in src/xonline/match.cpp: a size, a head, a table of offsets, and the attributes, each with its number and its type in the bits from
20 on. The head of a row is this server's own (s_found_session in native/xonline/programs/matches.cpp)."""
import struct

from compare_values import in_the_executable
from consoles import Failed
from online_world import MATCHES
from streams import Answer, answer_or_fault

NUMBER, TEXT, BYTES, NULL = 0, 1, 2, 15
FIND_ONE = -1                               # in place of the number of a question: looks for one session
KEY = b'key of the match'


def read_attributes(data, count, at):
    """Reads the attributes. They have to lie one after the other behind the table at `at`, up to the end."""
    place, found = at + 4 * count, []
    for i in range(count):
        offset, = struct.unpack_from('<I', data, at + 4 * i)
        if offset != place:
            raise ValueError(f'attribute {i} lies at {offset}, not at {place}')
        name, = struct.unpack_from('<I', data, offset)
        kind, place = name >> 20, offset + 4
        if kind == NUMBER:
            value, = struct.unpack_from('<q', data, place)
            place += 8
        elif kind in (TEXT, BYTES):
            size, = struct.unpack_from('<H', data, place)
            value = data[place + 2:place + 2 + size]
            place += 2 + size
        else:
            value = None
        found.append((name & 0xfffff, kind, value))
    if place != len(data):
        raise ValueError(f'the attributes end at {place} of {len(data)} bytes')
    return found


class Session:
    def __init__(self, name, address):
        self.name, self.address, self.places, self.attributes = name, address, None, {}

    def row(self):
        """The session as a row of an answer: its head, the offsets of the attributes, the attributes."""
        values = [self.attributes[number] for number in sorted(self.attributes)]
        offsets, body, at = [], b'', 0x54 + 4 * len(values)
        for kind, value in values:
            offsets.append(at + len(body))
            body += struct.pack('<I', kind << 20)
            if kind == NUMBER:
                body += struct.pack('<q', value)
            elif kind != NULL:
                body += struct.pack('<H', len(value)) + value
        return struct.pack('<I8s16s36s4II', at + len(body), self.name, KEY, self.address, *self.places, len(values)) + struct.pack(f'<{len(values)}I', *offsets) + body


class MatchServer:
    """faults: name of a page -> a list for its next requests, see answer_or_fault."""

    def __init__(self, services, title=0x12345678):
        self.title, self.sessions, self.seen = title, {}, []
        pages = {'offer': self.offer, 'search': self.search, 'end': self.end}
        self.faults = {name: [] for name in pages}
        for (name, page), path in zip(pages.items(), in_the_executable('g_online_match_paths')):
            services.pages[MATCHES, path] = lambda request, time, name=name, page=page: answer_or_fault(
                self.faults[name], lambda: self.answer(page, request.body))

    def answer(self, page, body):
        size, = struct.unpack_from('<I', body)
        if size != len(body):
            raise ValueError(f'{size} bytes, but there are {len(body)}')
        return Answer(page(body))

    def note(self, what, title, *more):
        if title != self.title:
            raise ValueError(f'the title {title:x}')
        self.seen.append((what, *more))

    def offer(self, body):
        """Makes a session, or changes one. The name of a new one is zero but for its first byte, which has the kind of the home router."""
        name, title, address = struct.unpack_from('<8sI36s', body, 4)
        places, attributes = struct.unpack_from('<4I', body, 0x34), read_attributes(body, *struct.unpack_from('<I', body, 0x44), 0x48)
        is_new = name[1:] == bytes(7)
        if is_new:
            name = bytes([name[0], *b'match', 0, len(self.sessions) + 1])
            self.sessions[name] = Session(name, address)
        self.note('new' if is_new else 'changed', title, places, attributes)
        session = self.sessions[name]
        session.places = places
        session.attributes.update({number: (kind, value) for number, kind, value in attributes})
        return name + KEY if is_new else b''

    def search(self, body):
        """All sessions in which the attributes of a question are the same; the types have to fit, too. One that is empty in the question fits always."""
        title, question, address, users, router = struct.unpack_from('<Ii36sHH', body, 4)
        wanted = read_attributes(body, *struct.unpack_from('<I', body, 0x34), 0x38)
        self.note('search', title, question, users, router, wanted)
        if question == FIND_ONE:
            found = [session for name, session in self.sessions.items() if name == struct.pack('<q', wanted[0][2])]
        else:
            found = [session for session in self.sessions.values() if all(kind == NULL or session.attributes[number] == (kind, value) for number, kind, value in wanted)]
        return bytes(12) + b''.join(session.row() for session in found)

    def end(self, body):
        name, title = struct.unpack_from('<8sI', body, 4)
        self.note('end', title)
        del self.sessions[name]
        return b''

    def expect(self, *seen):
        """These requests have come, in this order. Of each only the first items have to be there."""
        if [entry[:len(right)] for entry, right in zip(self.seen, seen)] != list(seen) or len(self.seen) != len(seen):
            raise Failed(f'the match server has got {self.seen}')
