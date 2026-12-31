"""The servers for small questions of the made-up service: searches, names of games, and feedback about players. The layouts are those of the comments in
src/xonline/query.cpp, title_names.cpp and feedback.cpp."""
import struct

from compare_values import in_the_executable
from consoles import Failed
from online_world import FEEDBACK, SEARCHES, TEXTS
from streams import Answer, answer_or_fault

NUMBER, TEXT, BYTES = 0, 1, 2               # kinds of values, in the bits from 20 on


class QuestionServer:
    """rows: of the answer to each search; names: number of a game -> its name. faults: name of a page -> a list for its next requests, see
    answer_or_fault."""

    def __init__(self, services, rows, names, title=0x12345678):
        self.rows, self.names, self.title, self.seen = rows, names, title, []
        pages = {'search': (SEARCHES, in_the_executable('g_online_query_service')[0], self.search), 'names': (TEXTS, '/msgserver/msgserver.ashx', self.give_names),
                 'feedback': (FEEDBACK, '/fbserver/fbserver.ashx', self.feedback)}
        self.faults = {name: [] for name in pages}
        for name, (service, path, page) in pages.items():
            services.pages[service, path] = lambda request, time, name=name, page=page: answer_or_fault(self.faults[name], lambda: Answer(page(request.body)))

    def search(self, body):
        """What is wanted: columns, and values that have to fit. A value has its number, its length and its bytes, here and in the rows."""
        title, *numbers, rows, column_count, value_count = struct.unpack_from('<7I', body)
        columns = [struct.unpack_from('<II', body, 28 + 8 * i) for i in range(column_count)]
        at, values = 28 + 8 * column_count, []
        for _ in range(value_count):
            number, size = struct.unpack_from('<II', body, at)
            values.append((number, body[at + 8:at + 8 + size]))
            at += 8 + size
        if title != self.title:
            raise ValueError(f'the title {title:x}')
        self.seen.append(('search', numbers, rows, columns, values))
        answer = struct.pack('<III', 100, len(self.rows), 0)
        for row in self.rows:
            for (number, _), value in zip(columns, row):
                answer += struct.pack('<II', number, len(value)) + value
        return answer

    def give_names(self, body):
        version, language, count = struct.unpack_from('<HHH', body)
        titles = struct.unpack_from(f'<{count}I', body, 6)
        self.seen.append(('names', language, titles))
        names = [self.names.get(title, '').encode() for title in titles]
        return struct.pack('<H', count) + b''.join(struct.pack('<H', len(name)) + name for name in names)

    def feedback(self, body):
        user, about, title, kind, length = struct.unpack_from('<QQIBB', body)
        self.seen.append(('feedback', user, about, kind, body[22:].decode()))
        if (title, length) != (self.title, len(body) - 22):
            raise ValueError('the feedback')
        return b'thanks'

    def expect(self, *seen):
        """These requests have come, in this order."""
        if self.seen != list(seen):
            raise Failed(f'the servers for questions have got {self.seen}')
