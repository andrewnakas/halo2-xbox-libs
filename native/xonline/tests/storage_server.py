"""The servers for stored files of the made-up service: one that knows which server has a file, and one that has them. The layouts are those of the comments
in src/xonline/storage_*.cpp. A folder comes as a cabinet, which is read here and compared with the digests that are in it."""
import hashlib
import hmac
import struct

from consoles import DATE, Failed
from online_world import FILE_NAMES, SIGNATURES, STORAGE, ServiceHost
from presence_server import SIGNING_KEY
from streams import Answer, answer_or_fault
from world import SECOND

HOST, PORT = '203.0.113.13', 1015
WRITE, READ = 1, 2                          # what a console wants to do
CABINET, BLOCK = 0, 1                       # what a file is
UNKNOWN_FILE, NOT_CHANGED = 'X-Err: 8015c004', 'X-Err: 15c013'
FOLDERS_AT, FOLDER_ENTRY = 0x180, 0x24      # where the list of folders begins in a cabinet, and the bytes for each: with a digest, which others have not


def is_signed(digest, signature):
    """Whether a signature of the online library belongs to a digest: a part of the key that came at the logon, then an HMAC with the rest of it."""
    return signature[:0x64] == SIGNING_KEY[:0x50] + hmac.new(SIGNING_KEY[0x50:], digest, hashlib.sha1).digest()


def read_cabinet(data):
    """The files in a cabinet: name -> contents. All digests in it have to be right, and the signature of its head."""
    def digest(what, contents, place):
        if hashlib.sha1(contents).digest() != data[place:place + 20]:
            raise ValueError(f'the digest of {what}')
    magic, size, files_at, version, folder_count, file_count = struct.unpack_from('<4s4xI4xI4xHHH', data)
    if (magic, size) != (b'MSCF', len(data)):
        raise ValueError(f'a cabinet of {size} bytes, not {len(data)}')
    folders = [struct.unpack_from('<IHH', data, FOLDERS_AT + FOLDER_ENTRY * i) for i in range(folder_count)]
    digest('the list of folders', data[FOLDERS_AT:FOLDERS_AT + FOLDER_ENTRY * folder_count], 0x28)
    digest('the list of files', data[files_at:folders[0][0]], 0x44)
    contents = []
    for i, (at, blocks, _) in enumerate(folders):
        start, unpacked = at, b''
        for _ in range(blocks):
            _, packed_size, block_size = struct.unpack_from('<IHH', data, at)
            unpacked += data[at + 8:at + 8 + block_size]
            at += 8 + packed_size
        digest(f'folder {i}', data[start:at], FOLDERS_AT + FOLDER_ENTRY * i + 8)
        contents.append(unpacked)
    if not is_signed(hashlib.sha1(data[:0x7c]).digest(), data[0x80:]):
        raise ValueError('the signature of the head')
    files, at = {}, files_at
    for _ in range(file_count):
        length, place, folder = struct.unpack_from('<IIH', data, at)
        end = data.index(b'\0', at + 16)
        files[data[at + 16:end].decode()] = contents[folder][place:place + length]
        at = end + 1
    return files


class StorageServer:
    """files: name -> (kind, date of the caller, contents). good_until: the date up to which a console may remember which server has the files of a name.
    faults: name of a page -> a list for its next requests, see answer_or_fault."""

    def __init__(self, services, title=0x12345678):
        self.title, self.files, self.seen, self.good_until = title, {}, [], DATE + 100_000 * SECOND
        self.host = ServiceHost(services.tickets)
        services.internet.add(self.host, HOST)
        pages = {'resolvename': (services, FILE_NAMES, '/stfd/resolvename.ashx', self.find_server),
                 'VerifySignature': (services, SIGNATURES, '/xsig/VerifySignature.ashx', self.check_signature),
                 'writefile': (self.host, STORAGE, '/stfd/writefile.ashx', self.write), 'readfile': (self.host, STORAGE, '/stfd/readfile.ashx', self.read)}
        self.faults = {name: [] for name in pages}
        for name, (host, service, path, page) in pages.items():
            host.pages[service, path] = lambda request, time, name=name, page=page: answer_or_fault(self.faults[name], lambda: page(request.body))

    def find_server(self, body):
        """Which server has the files of a host name such as title.12345678: all of them are at one."""
        name = body[2:]
        if len(name) != struct.unpack_from('<H', body)[0]:
            raise ValueError('the length of a name')
        self.seen.append(('find', name.decode()))
        address = bytes(map(int, HOST.split('.')))
        return Answer(struct.pack('<4sHHIQH', address, PORT, 0, 1, self.good_until, len(name)) + name)

    def check_signature(self, body):
        """The digest of the front of a package, and its signature. The answer has a result for each: 0 is good."""
        self.seen.append(('signature',))
        if len(body) != 20 + 0x64 or not is_signed(body[:20], body[20:]):
            raise ValueError('a signature')
        return Answer(bytes(4))

    def name(self, body, action):
        """Reads the record of a name. Returns the name, who asks, and where the rest begins."""
        what, version, service, _, user, length = struct.unpack_from('<HHIIQ8xH', body)
        if (what, version, service) != (action, 1, STORAGE):
            raise ValueError(f'the record of a name: {what}, {version}, {service}')
        return body[0x1e:0x1e + length].decode(), user, 0x1e + length

    def without_teams(self, body, rest):
        """The rest of a request. If the file belongs to a team, the teams of the player stand in front of it, in the form in which the server for teams has
        given them; the player has to be in one of them."""
        is_team, = struct.unpack_from('<I', body, 8)
        if not is_team:
            return rest
        version, size, users, player, count, more = struct.unpack_from('<HHHQHH', rest)
        teams = struct.unpack_from(f'<{count}Q', rest, 0x12)
        if (version, size, users) != (1, 2 + 0xc + 8 * count + more, 1) or teams != (0x5000,):
            raise ValueError(f'the teams {teams} of {users} players')
        return rest[4 + size:]

    def write(self, body):
        name, user, at = self.name(body, WRITE)
        date, largest, more = struct.unpack_from('<8xQIH', body, at)
        title, version, _, _, kind, digest, _, disk_size, _, size = struct.unpack_from('<IIBBI20s100sIHI', body, at + 0x16)
        data = self.without_teams(body, body[at + 0x16 + 0x90:])
        if (title, version, more) != (self.title, 3, 0) or not len(data) == size <= largest:
            raise ValueError(f'title {title:x}, version {version}, {len(data)} bytes of {size}')
        self.seen.append(('write', name, user, kind, read_cabinet(data) if kind == CABINET else data))
        self.files[name] = kind, date, data
        return Answer()

    def read(self, body):
        name, user, at = self.name(body, READ)
        title, version, date_there = struct.unpack_from('<IIx8xQ', body, at + 10)
        if (title, version) != (self.title, 3) or self.without_teams(body, body[at + 10 + 0x19:]):
            raise ValueError(f'title {title:x}, version {version}')
        self.seen.append(('read', name, user, date_there != 0))
        if name not in self.files:
            return Answer(status=404, lines=[UNKNOWN_FILE])
        kind, date, data = self.files[name]
        head = struct.pack('<8xQ9xBI104xQ6x', date, 0, kind, date + 1)
        if date_there:                      # the console has a copy, and nobody has changed the file
            return Answer(head, lines=[NOT_CHANGED])
        return Answer(head + data)

    def files_in(self, name):
        """The files of a folder that a console has sent: name -> contents."""
        return read_cabinet(self.files[name][2])

    def expect(self, *seen):
        """These requests have come, in this order. Of each only the first items have to be there."""
        if len(self.seen) != len(seen) or any(entry[:len(right)] != right for entry, right in zip(self.seen, seen)):
            raise Failed(f'the servers for files have got {self.seen}'[:3000])
