"""The server for statistics of the made-up service: boards, on which each player has a row with columns. The layouts are those of the comments in
src/xonline/stats_tasks.cpp and stats_results.cpp."""
import struct

from compare_values import in_the_executable
from consoles import Failed
from online_world import STATS, STORAGE
from streams import Answer, answer_or_fault

EMPTY, DWORD, QWORD, DOUBLE, TEXT = 0, 1, 2, 3, 4
SIZES = {EMPTY: 0, DWORD: 4, QWORD: 8, DOUBLE: 8}
ANY_TEXT, NAME = 0xfffb, 0xfffd             # columns that have texts: any, and the name of the player
WANTS_A_FILE = 7                            # whoever writes this column has to send a file as well
FILE_WANTED = 'X-Err: 159203'
FILE = b'//stats.example/12345678/record.bin'       # its name at the server for storage


class StatsServer:
    """rows: (board, player) -> column -> (type, its bytes). faults: name of a page -> a list for its next requests, see answer_or_fault."""

    def __init__(self, services, title=0x12345678):
        self.title, self.rows, self.seen = title, {}, []
        write, read, *_, commit = in_the_executable('g_online_stats_pages')
        pages = {'write': (write, self.write), 'read': (read, self.read), 'commit': (commit, self.file_is_there)}
        self.faults = {name: [] for name in pages}
        for name, (path, page) in pages.items():
            services.pages[STATS, path] = lambda request, time, name=name, page=page: answer_or_fault(
                self.faults[name], lambda: page(request.body))

    def requests(self, body, read_columns):
        """The rows of a request: (player, board, what read_columns makes of each column)."""
        found, at = [], 0
        while at < len(body):
            title, player, board, count = struct.unpack_from('<IQII', body, at)
            if title != self.title:
                raise ValueError(f'the title {title:x}')
            at += 20
            columns = []
            for _ in range(count):
                column, at = read_columns(body, at)
                columns.append(column)
            found.append((player, board, columns))
        return found

    def write(self, body):
        def with_values(body, at):
            column, kind = struct.unpack_from('<HB', body, at)
            at += 3
            size = SIZES.get(kind)
            if size is None:                # only the name of a player comes as a text: a byte for its length, and characters of 16 bits
                size, at = body[at], at + 1
            return (column, kind, body[at:at + size]), at + size
        rows = self.requests(body, with_values)
        self.seen.append(('write', rows))
        for player, board, columns in rows:
            self.rows.setdefault((board, player), {}).update({column: (kind, data) for column, kind, data in columns})
        if any(column == WANTS_A_FILE for _, _, columns in rows for column, _, _ in columns):
            return Answer(self.file_name(rows[0][0]), lines=[FILE_WANTED])
        return Answer(b'good')

    def file_name(self, player):
        """The name for the file that goes with a row, in the form for the server for storage, and the players that it is for."""
        return (struct.pack('<HHIIQ8xH', 1, 1, STORAGE, 0, player, len(FILE)) + FILE + struct.pack('<8xQIH', 0, 1000000, 0)
                + struct.pack('<H', 2) + struct.pack('<QIQI', player, 0, 0x3001, 0))

    def file_is_there(self, body):
        """A console tells that it has sent the file: its size as it was sent, that of the files on the disk, its name, and again whom it is for."""
        title, packed_size, disk_size, length, count = struct.unpack_from('<IIIHH', body)
        name, users = body[0x10:0x10 + length], [user for user, _ in struct.iter_unpack('<QI', body[0x10 + length:])]
        if (title, name, len(users)) != (self.title, FILE, count):
            raise ValueError(f'the report about a file: title {title:x}, {name}, {count} users')
        self.seen.append(('file', packed_size, disk_size, users))
        return Answer(b'good')

    def read(self, body):
        """The wanted columns, those of a row in reverse order; one that nobody has written is empty."""
        def numbers(body, at):
            return struct.unpack_from('<H', body, at)[0], at + 2
        rows, answer = self.requests(body, numbers), b''
        self.seen.append(('read', rows))
        for player, board, columns in rows:
            answer += struct.pack('<QI', player, board)
            for column in reversed(columns):
                kind, data = self.rows.get((board, player), {}).get(column, (EMPTY, b''))
                length = b'' if kind != TEXT else bytes([len(data)]) if column == NAME else struct.pack('<H', len(data))
                answer += struct.pack('<HB', column, kind) + length + data
        return Answer(answer)

    def expect(self, *seen):
        """These requests have come, in this order."""
        if self.seen != list(seen):
            raise Failed(f'the server for statistics has got {self.seen}')
