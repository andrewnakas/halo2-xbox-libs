"""The server for teams of the made-up service, and the one that says which texts are allowed. The layouts are those of the comments in
src/xonline/teams_*.cpp, message_requests.cpp and text_check.cpp."""
import struct

from compare_values import in_the_executable
from consoles import DATE, Failed
from online_world import TEAMS, TEXTS
from streams import Answer, answer_or_fault

LIST, MEMBERS, CREATE, DELETE, REMOVE, SET, RECRUIT, ANSWER, FOR_REQUEST = 0x408, 0x409, 0x40a, 0x40b, 0x40c, 0x40e, 0x40f, 0x410, 0x411
REPLIES = {RECRUIT: 0x45a, ANSWER: 0x45b, FOR_REQUEST: 0x45c}          # the kinds of answers that the library looks at
NO_SUCH_TEAM = 0x80152200                   # made up
FORBIDDEN_TEXT = 0x80157101                 # made up, too


class Team:
    """members: number of a user -> (rights, data)."""

    def __init__(self, owner, texts, data, owner_data):
        self.texts, self.data, self.members = texts, data, {owner: (0xffffffff, owner_data)}


class TeamServer:
    """names: number of a user -> name. teams: number -> Team. faults: kind of a request -> a list for the next ones, see answer_or_fault."""

    def __init__(self, services, names, title=0x12345678):
        self.names, self.title, self.teams, self.seen = names, title, {}, []
        self.pages = {LIST: self.list, MEMBERS: self.members, CREATE: self.create, DELETE: self.delete, REMOVE: self.remove, SET: self.set,
                      RECRUIT: self.recruit, ANSWER: self.answer, FOR_REQUEST: self.for_request}
        self.faults = {kind: [] for kind in self.pages}
        self.text_faults, self.forbidden = [], 'forbidden'
        services.pages[TEAMS, in_the_executable('g_online_teams_service')[0]] = self.page
        services.pages[TEXTS, in_the_executable('g_online_text_check_path')[0]] = lambda request, time: answer_or_fault(self.text_faults, lambda: self.check(request.body))

    def page(self, request, time):
        """All requests have a kind, a size, the place of the user, the number of the console, the number of the user, and the title. An answer has a head of
        32 bytes, then its result."""
        kind, size, place = struct.unpack_from('<III', request.body)
        user, title = struct.unpack_from('<QI', request.body, 0x20)
        content = request.body[0x2c:]
        if (size, title) != (len(request.body) - 0x20, self.title):
            raise ValueError(f'request {kind:x} of {len(request.body)} bytes says {size}, and title {title:x}')
        self.seen.append(kind)
        return answer_or_fault(self.faults[kind], lambda: Answer(struct.pack('<III20x', REPLIES.get(kind, 0), 0, place) + self.pages[kind](user, content)))

    def on_team(self, content, change):
        """For the requests that begin with a team: does something with it, and says how that has ended."""
        number, = struct.unpack_from('<Q', content)
        if number not in self.teams:
            return struct.pack('<I', NO_SUCH_TEAM)
        change(self.teams[number], number)
        return bytes(4)

    def list(self, user, content):
        count, owner = struct.unpack('<IQ', content)
        found = [(number, team) for number, team in self.teams.items() if owner in team.members]
        answer = struct.pack('<II', 0, len(found))
        for number, team in found:
            texts = [(text + '\0').encode('utf-16le') for text in team.texts]
            answer += struct.pack('<QIHHHHHQ', number, len(team.members), *map(len, texts), len(team.data), DATE) + b''.join(texts) + team.data
        return answer

    def members(self, user, content):
        number, _ = struct.unpack('<QI', content)
        team = self.teams[number]
        answer = struct.pack('<I8xH', 0, len(team.members))
        for member, (rights, data) in team.members.items():
            name = self.names[member].encode() + b'\0'
            answer += struct.pack('<QBIIHQ', member, len(name), rights & 1, rights, len(data), DATE + member) + name + data
        return answer

    def create(self, user, content):
        limit, *sizes, data_size, owner_size = struct.unpack_from('<I6H', content)
        at, parts = 16, []
        for size in (*sizes, data_size, owner_size):
            parts.append(content[at:at + size])
            at += size
        texts = [part.decode('utf-16le').rstrip('\0') for part in parts[:4]]
        self.teams[0x5000 + len(self.teams)] = Team(user, texts, *parts[4:])
        return bytes(4)

    def delete(self, user, content):
        return self.on_team(content, lambda team, number: self.teams.pop(number))

    def remove(self, user, content):
        return self.on_team(content, lambda team, number: team.members.pop(struct.unpack_from('<Q', content, 8)[0]))

    def set(self, user, content):
        member, rights, size = struct.unpack_from('<QIH', content, 8)
        return self.on_team(content, lambda team, number: team.members.update({member: (rights, content[0x16:0x16 + size])}))

    def recruit(self, user, content):
        """Whoever is asked says yes at once here."""
        target, name, rights, flags, size, message_size = struct.unpack_from('<Q16sIIHH', content, 8)
        if target == 0:
            target = next(number for number, known in self.names.items() if known.encode() == name.rstrip(b'\0'))
        data = content[0x2c + message_size:]
        if len(data) != size:
            raise ValueError(f'{len(data)} bytes about a member, not {size}')
        return self.on_team(content, lambda team, number: team.members.update({target: (rights, data)}))

    def answer(self, user, content):
        """The answer names the message with which the team has asked."""
        number, message, says = struct.unpack('<QIB', content)
        self.seen.append((number, message, says))
        return self.on_team(content, lambda team, number: team.members.update({user: (1, b'')}))

    def for_request(self, user, content):
        """The teams of a user, as they go along with other requests."""
        found = [number for number, team in self.teams.items() if user in team.members]
        return struct.pack('<I8xHH', 0, len(found), 3) + struct.pack(f'<{len(found)}Q', *found) + b'abc'

    def check(self, body):
        """Which of some texts are allowed."""
        title, language, count = struct.unpack_from('<IHH', body)
        at, results = 8, []
        for _ in range(count):
            size, = struct.unpack_from('<H', body, at)
            text = body[at + 2:at + 2 + size].decode()
            at += 2 + size
            results.append(FORBIDDEN_TEXT if self.forbidden in text else 0)
        if at != len(body):
            raise ValueError('the texts')
        return Answer(struct.pack(f'<H{count}I', count, *results))

    def expect(self, *seen):
        """These requests have come, in this order."""
        if self.seen != list(seen):
            raise Failed(f'the server for teams has got {[hex(s) if isinstance(s, int) else s for s in self.seen]}')
