"""Signature files, which say what the bytes of files have to be that a title has got in addition to those on its disc, and the state of the network cable."""
import hashlib
import random
import struct

from base_console import INVALID, BaseConsole, LibraryKernel
from beside import VARIABLES
from runs import Runs, runs_into
from saved_game_runs import found_content

RUNS = {}
FOLDER = 'T:\\$C\\1234006400000005'
OFFER = 0x1234006400000005
OF_PART, MADE_HERE, NUMBER_LATER = 1, 2, 0xffffffff    # flags of a signature; the file says later which number it gets


class CableKernel(LibraryKernel):
    cable = 0

    def PhyInitialize(self, force, more):
        """Sets up the part of the network chip that serves the cable."""
        self.cable_ready = True
        return 0

    def PhyGetLinkState(self, again):
        """What is known of the cable: 1 = there is a connection, 2 or 4 = its speed, 8 or 10 = in both directions at once or in one at a time."""
        return self.cable


class OnlineConsole(BaseConsole):
    kernel = CableKernel


run = runs_into(RUNS, begin=lambda g: g.call('XapiInitProcess'))


def begin(g, description=b''):
    g.call('CreateDirectoryA', 'T:\\$C', 0)
    g.call('CreateDirectoryA', FOLDER, 0)
    g.expect('it cannot be begun', g.call('XcsCreateSignatureFile', FOLDER + '\\ContentMeta.xbx', FOLDER) == 1)
    done = g.call('XcsSetSignatureFileInformationEx', 0x12340064, OFFER & 0xffffffff, OFFER >> 32, 1, 0, description, len(description))
    g.expect('the head', done == 1)


def end(g):
    """Writes the file. Returns its bytes."""
    g.expect('it cannot be written', g.call('XcsWriteSignatureFile') == 1)
    return g.kernel.file(f'\\??\\{FOLDER}\\ContentMeta.xbx')


def signature_of(file, name, offset=0):
    """Looks a part of a file up in a signature file, as a reader does: goes down the tree of names, then takes the signature by its number. Returns the size of
    the file, that of the part, and the signature."""
    place, size = struct.unpack_from('<II', file, 0x50)
    files = file[place:place + size]
    assert hashlib.sha1(files).digest() == file[0x58:0x6c], 'the digest of the section'
    hashes, given, tree = struct.unpack_from('<III', files)
    at = 0
    while True:
        left, right, parts, length, whole = struct.unpack_from('<HHHHI', files, tree + at)
        numbers = tree + at + 12 + 8 * parts
        found = files[numbers + 2 * parts:numbers + 2 * parts + length].decode('latin-1')
        if found.lower() == name.lower():
            break
        at = left if name.lower() < found.lower() else right
        if not at:
            return None
    for part in range(parts):
        start, size = struct.unpack_from('<II', files, tree + at + 12 + 8 * part)
        if start == offset:
            number, = struct.unpack_from('<H', files, numbers + 2 * part)
            if number >= given:
                return whole, size, files[12 + 20 * (number - given):][:20]
            length, place = struct.unpack_from('<II', files, 12 + 20 * hashes + 8 * number)
            return whole, size, files[12 + 20 * hashes + place:][:length]


NAMES = ('zebra.map', 'alpha.map', 'Middle.map', 'sub\\one.dat', 'sub\\two.dat', 'last', 'beta.txt')


@run
def given(g):
    """Each file of the folder comes with a signature that the caller has computed already."""
    begin(g)
    contents = {name: name.encode() * 40 for name in NAMES}
    for name, data in contents.items():
        digest = hashlib.sha1(data).digest()
        g.expect('it is not taken', g.call('XcsRegisterSignatureWithData', NUMBER_LATER, OF_PART, digest, 20, name, 0, len(data), data, len(data)) == 1)
    file = end(g)
    for name, data in contents.items():
        found = signature_of(file, name)
        g.expect(f'{name}: {found}', found == (len(data), len(data), hashlib.sha1(data).digest()))
    g.expect('there is another file', signature_of(file, 'gamma.txt') is None)
    g.expect('it can be written twice', g.call('CreateFileA', FOLDER + '\\ContentMeta.xbx', 0x80000000, 0, 0, 3, 0x80, 0) != INVALID)


@run
def files_of_the_disk(g):
    """Many files, more than the tables have room for at first. The library reads each from the disk by itself, in pieces if it is long. Nothing in the original
    tells it the folder in which they are, so that no game can use this; the run writes the folder into the library's variable."""
    begin(g)
    g.memory.write(VARIABLES['g_signature_file_folder'], FOLDER.encode() + b'\0')
    r = random.Random(2)
    contents = {f'level {i:02}\\part.map': r.randbytes(r.choice((1, 300, 0x2000, 0x2001, 30000))) for i in range(70)}
    for name, data in contents.items():
        g.kernel.file(f'\\??\\{FOLDER}\\{name}', data)
        start = len(data) // 2
        for offset in {0, start}:
            g.expect('it is not taken', g.call('XcsRegisterSignatureWithData', NUMBER_LATER, OF_PART | MADE_HERE, 0, 0, name, offset, 0, 0, 0) == 1)
    g.expect('a file that is not there is taken', g.call('XcsRegisterSignatureWithData', NUMBER_LATER, OF_PART | MADE_HERE, 0, 0, 'no.map', 0, 0, 0, 0) == 0)
    file = end(g)
    for name, data in contents.items():
        for offset in {0, len(data) // 2}:
            part = data[offset:]
            g.expect(f'{name} from {offset} on', signature_of(file, name, offset) == (len(data), len(part), hashlib.sha1(part).digest()))


@run
def content_of_ones_own(g):
    """The title makes content by itself: writes the files and their signatures, signs that for this console, and finds and loads it again."""
    names = '[Default]\r\nName=Made here\r\n'.encode('utf-16')
    begin(g, description=names)
    g.call('XcsRegisterSignatureWithData', NUMBER_LATER, OF_PART | MADE_HERE, 0, 0, 'a.map', 0, 5, b'maps!', 5)
    g.kernel.file(f'\\??\\{FOLDER}\\a.map', b'maps!')
    end(g)
    g.expect('it is ready already', found_content(g) == {})
    g.expect('it cannot be signed', g.call('XInstallContentSignaturesEx', 0, 0, FOLDER, 3) == 1)
    g.expect('it is not found', found_content(g) == {'Made here': OFFER})
    loaded = g.call('XLoadContentSignaturesEx', 0, FOLDER)
    g.expect('it is not good', loaded != 0)
    files = g.memory.read32(loaded + 0xc)
    g.expect('another digest', g.memory.read(files + 12, 20) == hashlib.sha1(b'maps!').digest())
    g.call('XCloseContentSignatures', loaded)


@run
def cable(g):
    """The state of the network cable. Without a network library this sets up the chip before it asks."""
    for state in (0, 0x0b, 0x12):                      # nothing, a connection, a speed without a connection
        g.kernel.cable, g.kernel.cable_ready = state, False
        g.expect(f'with {state:x}', g.call('XNetGetEthernetLinkStatus') == (state if state & 1 else 0) and g.kernel.cable_ready)
    g.memory.write32(VARIABLES['g_network_stack'], g.place([0]))
    g.kernel.cable_ready = False
    g.expect('it sets the chip up under the library', g.call('XNetGetEthernetLinkStatus') == 0 and not g.kernel.cable_ready)


TESTS = Runs('xonlines', RUNS, OnlineConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('signature_file.cpp', 'signature_file_link_tree(tree, middle + 1, end)', 'signature_file_link_tree(tree, middle + 2, end)',
     'a reader does not find every file'),
    ('signature_file.cpp', 'entry->parts[i].offset = part->offset;', 'entry->parts[i].offset = 0;', 'each part of a file begins at its beginning'),
    ('network_cable.cpp', 'g_network_stack == 0 && current_processor()->network_driver == 0', 'current_processor()->network_driver == 0',
     'the chip is set up while the network library uses it'),
    ('signature_file.cpp', 'if (SetFilePointer(handle, offset, 0, FILE_BEGIN)', 'if (SetFilePointer(handle, 0, 0, FILE_BEGIN)',
     'the signature of the second half of a file is made of its first half'),
    ('signature_file.cpp', '\ttable->count = place + 1;\n', '', 'after a file that could not be read one number is left out'),
    ('signature_file.cpp', '\tg_signature_file_given_count = 0;\n', '', 'the second signature file counts the signatures of the first one, too'),
    ('signature_file.cpp', 'memcpy(table->entries, old, capacity * sizeof(void *));', 'memcpy(table->entries, old, capacity * sizeof(void *) / 2);',
     'a table forgets half of its entries when it grows'),
]
