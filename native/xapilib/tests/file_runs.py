"""Runs of the base library: files, folders, searches and disks."""
import struct

from base_console import (BEGIN, CREATE_ALWAYS, CREATE_NEW, CURRENT, DISK_FULL, END, END_OF_FILE, EXISTS, FAILED, FOLDER, FOLDER_NOT_EMPTY, HIDDEN, IN_USE,
                          INCOMPLETE, INVALID, NO_MORE_FILES, NO_SUCH_PATH, NOT_FOUND, OPEN_EXISTING, OVERLAPPED, PENDING, READ, READ_ONLY, TRUNCATE_EXISTING,
                          WITH_FOLDERS, WRITE, WRONG_PARAMETER, ACCESS_DENIED, last_error, open_file, read, run, text_at, write)
from kernel_records import EXECUTABLE_FLAGS

FILE_EXISTS, NEGATIVE_SEEK = 80, 131                   # errors of Win32
DELETE_ON_CLOSE, OTHER_METHOD = 0x4000000, 3           # a flag of a file; a method that SetFilePointer does not know: it counts as CURRENT
WANTS_DRIVE, WANTS_IT_EMPTY, CLUSTERS_OF_32_KB = 1, 2, 1 << 30      # flags in the header of a program: about drive Z:
DATA_PARTITION = '\\device\\harddisk0\\partition1'


@run
def files(g):
    """A file is made, written, read from several places, made longer and shorter, and emptied."""
    file = open_file(g, 'T:\\notes.txt', how=CREATE_NEW)
    g.expect('a new file was there already', last_error(g) == 0)
    g.expect('not all was written', write(g, file, b'The first line\r\nThe second line\r\n') == 33)
    for distance, method, text in ((4, BEGIN, b'first line'), (2, CURRENT, b'The second'), (-6, END, b'line\r\n'), (0, END, b'')):
        g.call('SetFilePointer', file, distance, 0, method)
        g.expect(f'{text} was not read', read(g, file, len(text) or 10) == text)
    g.expect('it goes to before the beginning', g.call('SetFilePointer', file, -1, 0, BEGIN) == FAILED and last_error(g) == NEGATIVE_SEEK)
    # half of a position is given by its address
    high = g.place([0])
    g.expect('the position', g.call('SetFilePointer', file, 10, high, BEGIN) == 10 and g.memory.read32(high) == 0)
    g.expect('the position with 64 bits', g.call('SetFilePointerEx', file, 5, 0, high, CURRENT) == 1 and g.memory.read32(high) == 15)
    g.expect('it was not cut off', g.call('SetEndOfFile', file) == 1 and g.call('GetFileSize', file, high) == 15)
    g.call('SetFilePointer', file, 100, 0, BEGIN)
    write(g, file, b'far behind')
    g.expect('the size', g.call('GetFileSizeEx', file, high) == 1 and g.memory.read32(high) == 110)
    g.wait(5000)
    write(g, file, b'later')
    times = [g.place(bytes(8)) for _ in range(3)]
    known = g.call('GetFileTime', file, *times)
    made, _, written = (struct.unpack('<Q', g.memory.read(time, 8))[0] for time in times)
    g.expect('it has no times', known == 1 and written >= made > 0)
    g.expect('it is not on the disk', g.call('FlushFileBuffers', file) == 1)
    g.expect('two may write to it', open_file(g, 'T:\\notes.txt') == INVALID and last_error(g) == IN_USE)
    g.expect('it cannot be closed', g.call('CloseHandle', file) == 1)
    # opened once more, in each of the ways
    g.expect('it is new', open_file(g, 'T:\\notes.txt', how=CREATE_NEW) == INVALID and last_error(g) == FILE_EXISTS)
    file = open_file(g, 'T:\\NOTES.TXT', READ, OPEN_EXISTING)
    g.expect('it has another content', read(g, file, 14) == b'The first line' and last_error(g) == 0)
    g.call('CloseHandle', file)
    g.expect('it was emptied without a right to write', open_file(g, 'T:\\notes.txt', READ, TRUNCATE_EXISTING) == INVALID and last_error(g) == WRONG_PARAMETER)
    file = open_file(g, 'T:\\notes.txt', WRITE, TRUNCATE_EXISTING)
    g.expect('it is not empty', g.call('GetFileSize', file, 0) == 0)
    g.call('CloseHandle', file)
    file = open_file(g, 'T:\\notes.txt', how=CREATE_ALWAYS)
    g.expect('it was not there', file != INVALID and last_error(g) == EXISTS)
    g.call('CloseHandle', file)
    for path, error in (('T:\\missing.txt', NOT_FOUND), ('T:\\no\\such\\folder.txt', NO_SUCH_PATH), ('Q:\\file.txt', NO_SUCH_PATH)):
        g.expect(f'{path} is there', open_file(g, path, READ, OPEN_EXISTING) == INVALID and last_error(g) == error)
    g.expect('a closed file is closed', g.call('CloseHandle', file) == 0)
    # opened for overlapped work, but the drive is done at once
    file, record = open_file(g, 'T:\\notes.txt', flags=OVERLAPPED), g.place([0] * 5)
    g.expect('the work goes on', write(g, file, b'at once', record) == 7 and read(g, file, 7, record) == b'at once')
    g.expect('it goes on without a place for the number', g.call('WriteFile', file, b'at once', 7, 0, record) == 1)
    g.call('CloseHandle', file)


@run(delay=5)
def overlapped(g):
    """A file is read and written while the game goes on."""
    file, event = open_file(g, 'T:\\big.dat', flags=OVERLAPPED), g.call('CreateEventA', 0, 1, 0, 0)
    record, moved = g.place([0, 0, 0, 0, event]), g.place([0])
    g.expect('it takes no time', write(g, file, bytes(range(200)), record) is None and last_error(g) == PENDING)
    g.expect('it is done at once', g.call('GetOverlappedResult', file, record, moved, 0) == 0 and last_error(g) == INCOMPLETE)
    g.wait(3)
    g.expect('it never ends', g.call('GetOverlappedResult', file, record, moved, 1) == 1 and g.memory.read32(moved) == 200)
    # without an event the file itself says when it is done; the position stands in the record
    record = g.place([0, 0, 150, 0, 0])
    done, buffer = g.place([0]), g.place(bytes(100))
    g.expect('it takes no time', g.call('ReadFile', file, buffer, 100, done, record) == 0 and last_error(g) == PENDING)
    g.wait(10)
    g.expect('it still runs', g.call('GetOverlappedResult', file, record, moved, 0) == 1 and g.memory.read32(moved) == 50)
    g.expect('it has read something else', g.memory.read(buffer, 50) == bytes(range(150, 200)))
    record = g.place([0, 0, 1000, 0, event])
    g.expect('there is something after the end', read(g, file, 10, record) is None and last_error(g) == END_OF_FILE)
    g.call('CloseHandle', file)


@run(delay=5)
def files_in_other_ways(g):
    """What the ordinary use of a file has not: one that is opened for overlapped work and used without a record, so that the library waits; places far away or
    in front of the beginning; a file that deletes itself; and a name that ends like a folder."""
    file = open_file(g, 'T:\\big.dat', flags=OVERLAPPED)
    g.expect('the library does not wait', write(g, file, bytes(range(100))) == 100 and read(g, file, 10) in (None, bytes(range(10))))
    g.call('CloseHandle', file)
    file, high = open_file(g, 'T:\\big.dat'), g.place([0])
    for distance, method in (50, END), (-150, END), (0, OTHER_METHOD), (1 << 32, BEGIN), (-1, CURRENT), (0xffffffff, BEGIN):
        low, more = distance & 0xffffffff, distance >> 32 & 0xffffffff
        g.memory.write32(high, more)
        g.call('SetFilePointer', file, low, high, method)
        last_error(g)
        g.call('SetFilePointerEx', file, low, more, high, method)
        last_error(g)
    g.call('SetFilePointerEx', file, 0, 1, 0, BEGIN)       # behind 4 GB, where SetFilePointer needs a place for the upper half
    g.call('SetFilePointer', file, 0, 0, CURRENT)
    last_error(g)
    g.call('CloseHandle', file)
    file = open_file(g, 'T:\\for a moment.dat', flags=DELETE_ON_CLOSE)
    g.expect('it is not there', g.kernel.file('\\??\\T:\\for a moment.dat') == b'')
    g.call('CloseHandle', file)
    g.expect('it was not deleted', g.kernel.file('\\??\\T:\\for a moment.dat') is None)
    g.expect('a file has the name of a folder', open_file(g, 'T:\\maps\\', READ, OPEN_EXISTING) == INVALID and last_error(g) in (NOT_FOUND, NO_SUCH_PATH))
    g.expect('it finds nothing in particular', g.call('FindFirstFileA', 'T:\\', g.place(bytes(0x140))) == INVALID)
    last_error(g)


@run
def folders(g):
    """Folders are made and deleted, and attributes set."""
    g.expect('it was there', g.call('CreateDirectoryA', 'T:\\maps', 0) == 1)
    g.expect('it was not there', g.call('CreateDirectoryA', 'T:\\maps', 0) == 0 and last_error(g) == EXISTS)
    g.expect('there is a folder in none', g.call('CreateDirectoryA', 'T:\\no\\maps', 0) == 0 and last_error(g) == NO_SUCH_PATH)
    file = open_file(g, 'T:\\maps\\one.map')
    write(g, file, b'x' * 5000)
    g.call('CloseHandle', file)
    g.expect('it is not empty', g.call('RemoveDirectoryA', 'T:\\maps') == 0 and last_error(g) == FOLDER_NOT_EMPTY)
    g.expect('it is no folder', g.call('GetFileAttributesA', 'T:\\maps') == FOLDER)
    g.expect('it is there', g.call('GetFileAttributesA', 'T:\\maps\\two.map') == FAILED and last_error(g) == NOT_FOUND)
    g.expect('a folder is opened like a file', open_file(g, 'T:\\maps', READ, OPEN_EXISTING) == INVALID)
    g.expect('it is opened like a file by the name of a folder', open_file(g, 'T:\\maps\\', READ, OPEN_EXISTING) == INVALID and last_error(g) == NO_SUCH_PATH)
    folder = open_file(g, 'T:\\maps', READ, OPEN_EXISTING, flags=WITH_FOLDERS)
    g.expect('a folder cannot be opened', folder != INVALID and g.call('CloseHandle', folder) == 1)
    # attributes
    g.expect('it keeps its attributes', g.call('SetFileAttributesA', 'T:\\maps\\one.map', READ_ONLY | HIDDEN) == 1)
    record = g.place(bytes(0x24))
    g.expect('it has no attributes', g.call('GetFileAttributesExA', 'T:\\maps\\one.map', 0, record) == 1)
    g.expect('attributes and size', struct.unpack('<9I', g.memory.read(record, 0x24))[::8] == (READ_ONLY | HIDDEN, 5000))
    g.expect('it can be deleted', g.call('DeleteFileA', 'T:\\maps\\one.map') == 0 and last_error(g) == ACCESS_DENIED)
    g.expect('it can be written', open_file(g, 'T:\\maps\\one.map', WRITE, OPEN_EXISTING) == INVALID and last_error(g) == ACCESS_DENIED)
    g.call('SetFileAttributesA', 'T:\\maps\\one.map', 0)
    g.expect('it cannot be deleted', g.call('DeleteFileA', 'T:\\maps\\one.map') == 1)
    g.expect('the empty folder stays', g.call('RemoveDirectoryA', 'T:\\maps') == 1)
    g.expect('it is deleted twice', g.call('DeleteFileA', 'T:\\maps\\one.map') == 0 and last_error(g) == NO_SUCH_PATH)


@run
def whole_folders(g):
    """A folder is deleted with all that is in it, but nothing more after the first file that is still open."""
    for path in ('a.txt', 'below\\b.txt', 'below\\c.txt', 'below\\deeper\\d.txt', 'z.txt'):
        g.kernel.file('\\??\\T:\\old\\' + path, path.encode(), attributes=READ_ONLY)
    for path in ('a.txt', 'b.txt', 'c.txt'):
        g.kernel.file('\\??\\T:\\new\\' + path, b'')
    open_file(g, 'T:\\new\\b.txt', READ, OPEN_EXISTING)
    g.expect('it was not deleted', g.call('XapiNukeDirectory', '\\??\\T:\\old', 0) == 0 and g.kernel.file('\\??\\T:\\old') is None)
    g.expect('it was deleted', g.call('XapiNukeDirectory', '\\??\\T:\\new', 0) != 0 and g.kernel.file('\\??\\T:\\new') == ['b.txt', 'c.txt'])
    g.expect('it was there', g.call('XapiNukeDirectory', '\\??\\T:\\old', 0) != 0)


def search(g, pattern):
    """Searches a folder. Returns what is found: name -> (attributes, size)."""
    record, found = g.place(bytes(0x140)), {}
    handle = g.call('FindFirstFileA', pattern, record)
    if handle == INVALID:
        return found
    more = True
    while more:
        found[text_at(g, record + 0x2c)] = g.memory.read32(record), g.memory.read32(record + 0x20)
        more = g.call('FindNextFileA', handle, record)
    g.expect('the search has failed', last_error(g) == NO_MORE_FILES)
    g.call('CloseHandle', handle)
    return found


@run
def searches(g):
    """The game looks for files in a folder."""
    for name, size in (('b.dat', 10), ('a.txt', 0), ('A2.TXT', 70000), ('no ending', 1)):
        g.kernel.file('\\??\\T:\\data\\' + name, bytes(size))
    g.kernel.file('\\??\\T:\\data\\folder\\inside.txt', b'')
    every = search(g, 'T:\\data\\*')
    g.expect(f'found {every}', every == {'b.dat': (0x80, 10), 'a.txt': (0x80, 0), 'A2.TXT': (0x80, 70000), 'no ending': (0x80, 1), 'folder': (FOLDER, 0)})
    g.expect('the texts', set(search(g, 'T:\\data\\*.txt')) == {'a.txt', 'A2.TXT'})
    g.expect('all of them', set(search(g, 'T:\\data\\*.*')) == set(every))
    g.expect('one letter', set(search(g, 'T:\\data\\?.*')) == {'a.txt', 'b.dat'})
    g.expect('one name', set(search(g, 'T:\\data\\folder')) == {'folder'})
    g.expect('there is a picture', not search(g, 'T:\\data\\*.bmp') and last_error(g) == NOT_FOUND)
    g.expect('there is such a folder', not search(g, 'T:\\nothing\\*') and last_error(g) == NOT_FOUND)


@run
def space(g):
    """The room on a disk, until it is full."""
    volume = g.kernel.volumes[DATA_PARTITION]
    results = [g.place(bytes(8)) for _ in range(3)]
    g.expect('the room is not known', g.call('GetDiskFreeSpaceExA', 'T:\\', *results) == 1)
    total, free = (struct.unpack('<Q', g.memory.read(address, 8))[0] for address in results[1:])
    g.expect('the room', (total, free) == (volume.clusters << 14, volume.clusters - volume.used() << 14))
    g.expect('the size of a cluster', g.call('XGetDiskClusterSizeA', 'U:\\') == 0x4000)
    g.expect('there is such a drive', g.call('GetDiskFreeSpaceExA', 'Q:\\', *results) == 0 and g.call('XGetDiskClusterSizeA', 'Q:\\') == 0)
    volume.clusters = volume.used() + 2
    file = open_file(g, 'T:\\large.dat')
    g.expect('one part does not fit', write(g, file, bytes(0x8000)) == 0x8000)
    g.expect('the other part fits', write(g, file, bytes(0x1000)) is None and last_error(g) == DISK_FULL)
    g.expect('it has another size', g.call('GetFileSize', file, 0) == 0x8000)
    g.expect('a folder still fits', g.call('CreateDirectoryA', 'T:\\more', 0) == 0 and last_error(g) == DISK_FULL)


def contents_of_z(g):
    return g.kernel.file('\\??\\Z:\\temporary.dat')


@run
def utility_drive(g):
    """The drive for temporary files keeps what is on it for as long as no other title needs the room."""
    g.expect('it is there without being asked for', open_file(g, 'Z:\\temporary.dat') == INVALID)
    g.expect('there is a second one before the first', g.call('XMountSecondaryUtilityDrive') == 0 and g.call('XFormatUtilityDrive') == 0 and last_error(g) == NOT_FOUND)
    g.expect('no drive', g.call('XMountUtilityDrive', 0) == 1)
    file = open_file(g, 'Z:\\temporary.dat')
    write(g, file, b'from the first start')
    g.call('CloseHandle', file)
    g.restart(executable={EXECUTABLE_FLAGS: WANTS_DRIVE})      # this time the program's header asks for the drive
    g.call('XapiInitProcess')
    g.expect('it was emptied', contents_of_z(g) == b'from the first start')
    g.expect('it cannot be formatted', g.call('XFormatUtilityDrive') == 1 and contents_of_z(g) is None)
    g.expect('no second drive', g.call('XMountSecondaryUtilityDrive') == 1)
    first, second = (g.kernel.links[f'\\??\\{letter}:'] for letter in 'zn')
    g.expect('both are one', first != second)
    # three other titles come, for three partitions
    for number in range(3):
        g.restart(title=0x12340100 + number)
        g.call('XapiInitProcess')
        g.expect('no drive', g.call('XMountUtilityDrive', 0) == 1)
        file = open_file(g, 'Z:\\temporary.dat')
        write(g, file, b'of another title')
        g.call('CloseHandle', file)
    g.restart()
    g.call('XapiInitProcess')
    g.expect('the content is still there', g.call('XMountUtilityDrive', 0) == 1 and contents_of_z(g) is None)


@run(cache_partitions=2, executable={EXECUTABLE_FLAGS: WANTS_DRIVE | WANTS_IT_EMPTY | CLUSTERS_OF_32_KB})
def utility_drive_formatted(g):
    """A title wants the drive emptied at each start, with clusters twice as large."""
    g.expect('the clusters', g.call('XGetDiskClusterSizeA', 'Z:\\') == 0x8000)
    write(g, open_file(g, 'Z:\\temporary.dat'), b'gone soon')
    g.expect('no second drive', g.call('XMountSecondaryUtilityDrive') == 1 and g.call('XGetDiskClusterSizeA', 'N:\\') == 0x8000)
    g.restart()
    g.call('XapiInitProcess')
    g.expect('it was kept', contents_of_z(g) is None)


@run(executable={EXECUTABLE_FLAGS: WANTS_DRIVE})
def fewer_partitions(g):
    """The list on the disk gives a title a partition that the disk no longer has: it gets the last one, and does not find what it had."""
    write(g, open_file(g, 'Z:\\temporary.dat'), b'on the third one')
    before = g.kernel.links['\\??\\z:']
    g.restart(cache_partitions=2)
    g.call('XapiInitProcess')
    after = g.kernel.links['\\??\\z:']
    g.expect(f'from {before} to {after}', before.endswith('5') and after.endswith('4') and contents_of_z(g) is None)
