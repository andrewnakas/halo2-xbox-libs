"""The servers for encrypted packages of the made-up service: one tells which servers have a package, and with which key it is encrypted. Those are plain web
servers, which need no channel, because the package itself is encrypted.
The layouts are those of the comments in src/xonline/package.cpp and content_folders.cpp. A package is made of a folder that the console itself has sent
before, because the library wants to find a signature file in it that a console has written (storage_server.py reads it)."""
import hashlib
import hmac
import struct

from consoles import Failed
from machines import address
from online_world import CONTENT
from packed_file import FRAME, VERBATIM, Packer
from plain_web import PlainWeb
from storage_server import FOLDERS_AT, FOLDER_ENTRY
from streams import Answer, break_off
from ticket_server import rc4

KEY, PUBLIC_KEY = b'key of a package', bytes(i & 0xff for i in range(0x11c))          # made up, as everything here
CONTINUED, PLAIN, PACKED = 0x8000, 0, 3 | 15 << 8                   # an attribute of a file; methods of packing: none, and LZX that reaches back 32 KB
PART = 0x5000                                                       # so much of the large file is in the folder before
NO_PACKAGE = 'X-Err: 1'
WEB_SERVER = '198.51.100.7'


def sealed(key, plain, number):
    """A part of a package: what the digest of it is, with the number that was used once, and the part encrypted. See content_hash_start."""
    once = struct.pack('<II', number, 0x5eed)
    digest = hmac.new(key, once + plain, hashlib.sha1).digest()
    secret = rc4(hmac.new(key, digest, hashlib.sha1).digest(), once + plain)
    return digest + secret[:8], secret[8:]


def signature_of(digest):
    """What stands for a signature here: XcVerifyPKCS1Signature in native/xnet/console/ciphers.cpp takes it."""
    return hmac.new(PUBLIC_KEY[:16], digest, hashlib.sha1).digest().ljust(0x100, b'\0')


def packed(method, plain):
    """The contents of a folder, cut into frames: how many there are, and each with its packed and its plain size in front."""
    frames = [plain[i:i + FRAME] for i in range(0, len(plain), FRAME)]
    stored = Packer(plain, [(VERBATIM, len(plain))], calls=False).frames if method == PACKED else frames
    return len(frames), b''.join(struct.pack('<IHH', 0, len(small), len(frame)) + small for small, frame in zip(stored, frames))


def folders_of(files, small_first):
    """Which folders a package has, each as (method, its parts), a part being (name of the file, contents, attributes, where they lie in the file). The
    signature file has to be the first one. The large file comes in two parts. The small one lies behind it or, with small_first, in front of it in a
    folder of its own."""
    signatures, large, small = files['contentmeta.xbx'], files['one.map'], ('two.txt', files['two.txt'], 0, 0)
    begin, rest = ('one.map', large[:PART], 0, 0), ('one.map', large[PART:], CONTINUED, PART)
    first = PLAIN, [('contentmeta.xbx', signatures, 0, 0)]
    if small_first:
        return [first, (PACKED, [small]), (PACKED, [begin]), (PACKED, [rest])]
    return [first, (PACKED, [begin]), (PACKED, [rest, small])]


def list_of_files(folders):
    """The list of the files in a cabinet: an entry for each part."""
    entries = b''
    for number, (_, parts) in enumerate(folders):
        at = 0
        for name, contents, attributes, place in parts:
            entries += struct.pack('<IIHHHH', len(contents), at, number, place & 0xffff, place >> 16, attributes) + name.encode() + b'\0'
            at += len(contents)
    return entries


class Package:
    """An encrypted cabinet. files: name -> contents, of the three files in the folder that the console has sent. small_first: see folders_of. The object has
    its bytes in `data`, and in `starts` where each folder begins."""

    def __init__(self, files, small_first=False):
        folders = folders_of(files, small_first)
        entries = list_of_files(folders)
        files_at = FOLDERS_AT + FOLDER_ENTRY * len(folders)
        at, listed, contents, self.starts = files_at + len(entries), b'', b'', []
        for number, (method, parts) in enumerate(folders):
            count, plain = packed(method, b''.join(part[1] for part in parts))
            digest, secret = sealed(KEY, plain, 10 + number)               # each part of a package is encrypted with a number of its own
            listed += struct.pack('<IHH', at, count, method) + digest
            contents += secret
            self.starts.append(at)
            at += len(plain)
        folders_digest, listed = sealed(KEY, listed, 1)
        files_digest, entries = sealed(KEY, entries, 2)
        # the public head of a cabinet: its size, where the files are listed, version 1.3, how many folders and entries; flag 4 says that it has room for
        # more, 0x158 bytes behind the head and 28 behind each folder
        head = struct.pack('<4s4xI4xI4xHHHHHHHBB', b'MSCF', at, files_at, 0x103, len(folders), sum(len(parts) for _, parts in folders), 4, 0, 0,
                           0x158, 28, 0)
        digest, head = sealed(KEY, head + folders_digest + files_digest, 3)
        front = head + digest
        signed = signature_of(hashlib.sha1(struct.pack('<I', len(front)) + front).digest())
        self.data = front + bytes(4) + signed + listed + entries + contents


class ListedPackages:
    """storage: the server that has the folder. The question /made-up/NAME gets the list of three servers for a package, which are three paths of the same one
    here; only the last of them has it. breaks: name -> a list for the next requests: the number of the folder in which the connection breaks off, or None."""

    def __init__(self, services, storage, sent):
        self.storage, self.sent, self.packages, self.seen, self.breaks = storage, sent, {}, [], {}
        pages = {'/made-up/nothing': lambda: Answer(lines=[NO_PACKAGE]), '/made-up/too-large': lambda: self.servers('maps', 100000),
                 '/made-up/maps': lambda: self.servers('maps', 20), '/made-up/changed': lambda: self.servers('changed', 20)}
        for path, page in pages.items():
            services.pages[CONTENT, path] = lambda request, time, page=page: page()
        router = services.internet.hosts[address('203.0.113.1')]
        router.web[address(WEB_SERVER)] = PlainWeb(address(WEB_SERVER), self.give)

    def servers(self, name, needed):
        if name not in self.packages:
            self.packages[name] = Package(self.storage.files_in(self.sent), small_first=name == 'changed')
        links = [f'{WEB_SERVER}:80/{place}/{name}.cab'.encode() + b'\0' for place in ('one', 'two', 'three')]
        self.seen.append(('list', name))
        return Answer(struct.pack('<HHIII', 0, len(links), len(self.packages[name].data), needed, 0) + KEY + PUBLIC_KEY
                      + b''.join(struct.pack('<HH', 0, len(link)) + link for link in links))

    def give(self, request, time):
        place, name = request.path.removeprefix('/').removesuffix('.cab').split('/')
        if place != 'three':
            return Answer(status=404)
        package, begin, status = self.packages[name], 0, 200
        if 'range' in request.lines:
            begin = int(request.lines['range'].removeprefix('bytes=').removesuffix('-'))
        self.seen.append(('package', name, begin))
        if begin and name != 'changed':               # the rest is enough; else it is another file by now, and all of it comes
            status = 206
        else:
            begin = 0
        answer = Answer(package.data[begin:], status=status)
        folder = self.breaks[name].pop(0) if self.breaks.get(name) else None
        if folder is not None:
            answer.cut = break_off(package.starts[folder] + 3000 - begin).size
        return answer

    def expect(self, *seen):
        if self.seen != list(seen):
            raise Failed(f'the servers for packages have got {self.seen}')
