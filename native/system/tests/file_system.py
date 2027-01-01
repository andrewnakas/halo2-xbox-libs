"""The files of the made-up kernel: volumes in memory, and the functions of the kernel for them. Like SystemKernel, of which this is a part, each method that
begins with a capital letter stands for the function with its name.

Names. A path of the kernel begins with \\Device\\ or with \\??\\. Behind \\??\\ stand the drive letters: each is a link to another path. With a
backslash after the name of a partition the path leads to the root folder of its file system, without one to the partition itself, whose bytes can be read and
written."""
import fnmatch
import struct
import zlib

import status
from system_kernel import BYTE, MILLISECOND, STATE

DOS_DEVICES = 0xfffffffd                               # stands for the folder \??\ where the handle of a folder is wanted
SUPERSEDE, OPEN, CREATE, OPEN_IF, OVERWRITE, OVERWRITE_IF = range(6)      # what NtCreateFile does if the file is there, and if it is not
OPENED, CREATED, OVERWRITTEN = 1, 2, 3                 # what it has done
FOLDER, NO_FOLDER, SYNCHRONOUS, DELETE_ON_CLOSE = 1, 0x40, 0x30, 0x1000      # options
READ_ONLY, DIRECTORY, NORMAL = 1, 0x10, 0x80           # attributes of files
READS, WRITES, DELETES = 0x80000000 | 0x10000000 | 1, 0x40000000 | 0x10000000 | 2 | 4, 0x10000      # rights to read, to write and to delete
# numbers of NtQueryInformationFile and NtSetInformationFile
BASIC, DISPOSITION, POSITION, ALLOCATION, END, NETWORK_OPEN = 4, 13, 14, 19, 20, 34
GEOMETRY, PARTITION = 0x70000, 0x74004                 # numbers of NtDeviceIoControlFile
SECTOR = 512


class Node:
    """A file or a folder."""

    def __init__(self, name, attributes, now, data=None):
        self.name, self.attributes = name, attributes
        self.created = self.used = self.written = now
        self.children = {} if data is None else None   # of a folder: small letters of the name -> node
        self.data = data                               # of a file
        self.parent, self.opened = None, []

    def add(self, node):
        """Puts a file or a folder into this folder. Returns it."""
        self.children[node.name.lower()] = node
        node.parent = self
        return node

    def times(self):
        """The four times of a record of the kernel: made, used, written, changed."""
        return struct.pack('<4Q', self.created, self.used, self.written, self.written)


class Volume:
    """A partition with a file system. clusters: how many it has, of so many bytes each."""

    def __init__(self, clusters, cluster_size, now, read_only=False):
        self.clusters, self.cluster_size, self.read_only = clusters, cluster_size, read_only
        self.root = Node('', DIRECTORY, now)

    def clusters_for(self, size):
        """How many clusters so many bytes take."""
        return -(-size // self.cluster_size)

    def used(self, node=None):
        """How many clusters a file or a folder takes with all that is in it, without `node` the whole volume."""
        node = node or self.root
        if node.children is None:
            return self.clusters_for(len(node.data))
        return 1 + sum(self.used(child) for child in node.children.values())


class Partition:
    """The bytes of a partition or of a whole disk: only those that were written, and zeros elsewhere."""

    def __init__(self, size):
        self.size, self.sectors = size, {}

    def read(self, place, size):
        return b''.join(self.sectors.get(sector, bytes(SECTOR)) for sector in range(place // SECTOR, (place + size) // SECTOR))

    def write(self, place, data):
        for i in range(0, len(data), SECTOR):
            self.sectors[(place + i) // SECTOR] = bytes(data[i:i + SECTOR])


class Opened:
    """What a handle for a file stands for."""

    def __init__(self, path, node, volume, partition, access, share, options):
        self.path, self.node, self.volume, self.partition = path, node, volume, partition
        self.access, self.share, self.options = access, share, options
        self.position, self.delete = 0, bool(options & DELETE_ON_CLOSE)
        self.pattern, self.names = None, None          # of a search in a folder: what is looked for, and what is left of that
        self.record = 0                                # address of the kernel's record, for which threads can wait


def forbids(share, access):
    """Whether somebody who has opened a file and shares it in this way forbids another one this access."""
    return any(access & rights and not share & bit for rights, bit in ((READS, 1), (WRITES, 2), (DELETES, 4)))


class FileSystem:
    """Part of a kernel. setup: `delay`: milliseconds that an overlapped read or write takes, 0 = none."""

    def prepare_files(self):
        """Makes the disks of a new console: the data of the titles, the system, the disc, and three partitions for temporary files. After a restart the disks
        are those from before."""
        self.links = {}                                # small letters of a name -> path
        if self.setup.get('disks'):
            self.volumes, self.partitions = self.setup['disks']
            return
        self.volumes = {}                              # small letters of the name of a partition -> Volume
        self.partitions = {}                           # the same -> Partition
        data = self.volumes['\\device\\harddisk0\\partition1'] = Volume(10000, 0x4000, self.now)
        for name in ('TDATA', 'UDATA'):
            data.root.add(Node(name, DIRECTORY, self.now))
        self.volumes['\\device\\harddisk0\\partition2'] = Volume(1000, 0x4000, self.now)
        self.volumes['\\device\\cdrom0'] = Volume(100000, 0x800, self.now, read_only=True)
        self.partitions['\\device\\harddisk0\\partition0'] = Partition(1 << 33)
        for number in (3, 4, 5):
            self.partitions[f'\\device\\harddisk0\\partition{number}'] = Partition(0x2ee00000)

    # ---- for the runs

    def file(self, path, data=None, attributes=NORMAL):
        """A file by its path: its bytes, or None if there is none. With `data` it is made, and the folders on the way to it."""
        volume, _, names, _ = self.find_volume(path)
        node = volume.root
        for name in names[:-1]:
            node = node.children.get(name.lower()) or node.add(Node(name, DIRECTORY, self.now))
        if data is not None:
            node.add(Node(names[-1], attributes, self.now, bytearray(data)))
            return data
        found = node.children.get(names[-1].lower())
        return None if found is None else bytes(found.data) if found.data is not None else sorted(found.children)

    # ---- names

    def full_path(self, attributes):
        """The whole path of an OBJECT_ATTRIBUTES record."""
        root, string, _ = struct.unpack('<III', self.console.side.read(attributes, 12))
        name = self.string(string).decode('latin-1')
        if root == DOS_DEVICES:
            return '\\??\\' + name
        if root:
            return self.opened(root).path.rstrip('\\') + '\\' + name
        return name

    def follow_links(self, path):
        """The path without drive letters: a link can lead to another one."""
        for _ in range(8):
            small = path.lower()
            link = next((name for name in self.links if small == name or small.startswith(name + '\\')), None)
            if link is None:
                return path
            path = self.links[link] + path[len(link):]
        return path

    def find_volume(self, path):
        """Returns the volume, partition, remaining names and resolved path. A newly recognized volume comes back with None for the partition."""
        path = self.follow_links(path)
        small = path.lower()
        for name, volume in self.volumes.items():
            if small.startswith(name + '\\') or small == name:
                return volume, self.partitions.get(name), [part for part in path[len(name):].split('\\') if part], path
        for name, partition in self.partitions.items():
            if small == name:
                return None, partition, [], path
            if small.startswith(name + '\\'):
                volume = self.recognize(name)
                return volume, None if volume else partition, [part for part in path[len(name):].split('\\') if part], path
        return None, None, [], path

    def recognize(self, name):
        """Looks whether a partition has been formatted, and has a volume for it from then on."""
        partition = self.partitions[name]
        magic, _, sectors = struct.unpack_from('<4sII', partition.read(0, SECTOR))
        if magic != b'FATX':
            return None
        self.volumes[name] = Volume(partition.size // (sectors * SECTOR), sectors * SECTOR, self.now)
        return self.volumes[name]

    def open_path(self, path):
        """Finds a path. Returns the status, the volume, the partition, the folder in which the last name stands, that name, and the node if it is there."""
        volume, partition, names, path = self.find_volume(path)
        if partition and not names and not path.endswith('\\'):
            return status.SUCCESS, None, partition, None, '', None, path
        if volume is None:
            return (status.UNRECOGNIZED_VOLUME if partition else status.OBJECT_PATH_NOT_FOUND), None, None, None, '', None, path
        node = volume.root
        for name in names[:-1]:
            node = node.children.get(name.lower())
            if node is None or node.children is None:
                return status.OBJECT_PATH_NOT_FOUND, volume, None, None, '', None, path
        if not names:
            return status.SUCCESS, volume, None, None, '', volume.root, path
        return status.SUCCESS, volume, None, node, names[-1], node.children.get(names[-1].lower()), path

    # ---- opening and closing

    def NtCreateFile(self, handle, access, attributes, io, allocation, file_attributes, share, disposition, options):
        """Opens a file or a folder, or makes it. `handle` gets its number, `io` the status and what was done."""
        path = self.full_path(attributes)
        result, volume, partition, folder, name, node, full = self.open_path(path)
        self.tell(('note', f'opens {path}, ' + ('open', 'open', 'make', 'open or make', 'empty', 'empty or make')[disposition]))
        done = OPENED
        if result == status.SUCCESS and partition is None:
            if node:
                result = self.why_not_open(node, access, share, disposition, options)
                if result == status.SUCCESS and disposition in (SUPERSEDE, OVERWRITE, OVERWRITE_IF):
                    node.data[:] = b''
                    node.written, done = self.now, OVERWRITTEN
            else:
                result = self.why_not_make(volume, disposition)
                if result == status.SUCCESS:
                    node, done = self.make_node(folder, name, file_attributes, options & FOLDER), CREATED
        if result != status.SUCCESS:
            return result
        opened = Opened(full, node, volume, partition, access, share, options)
        if node:
            node.opened.append(opened)
        self.store(handle, self.new_handle(opened))
        self.store_words(io, status.SUCCESS, done)
        return status.SUCCESS

    @staticmethod
    def why_not_open(node, access, share, disposition, options):
        """Whether a file or a folder that is there can be opened in this way, as a status."""
        if disposition == CREATE:
            return status.OBJECT_NAME_COLLISION
        if node.children is not None:
            return status.FILE_IS_A_DIRECTORY if options & NO_FOLDER else status.SUCCESS
        if options & FOLDER:
            return status.NOT_A_DIRECTORY
        if access & WRITES and node.attributes & READ_ONLY:
            return status.ACCESS_DENIED
        if any(forbids(other.share, access) or forbids(share, other.access) for other in node.opened):
            return status.SHARING_VIOLATION
        return status.SUCCESS

    @staticmethod
    def why_not_make(volume, disposition):
        """Whether a file or a folder that is not there can be made, as a status."""
        if disposition in (OPEN, OVERWRITE):
            return status.OBJECT_NAME_NOT_FOUND
        if volume.read_only:
            return status.ACCESS_DENIED
        return status.DISK_FULL if volume.used() + 1 > volume.clusters else status.SUCCESS

    def make_node(self, folder, name, attributes, is_folder):
        """Makes an empty file or folder in a folder. NORMAL says that a file has no other attribute."""
        attributes &= 0x7fff & ~NORMAL                 # the higher bits are options of the call, no attributes
        node = Node(name, attributes | DIRECTORY, self.now) if is_folder else Node(name, attributes or NORMAL, self.now, bytearray())
        folder.add(node)
        folder.written = self.now
        return node

    def NtOpenFile(self, handle, access, attributes, io, share, options):
        """Opens a file or a folder that is there."""
        return self.NtCreateFile(handle, access, attributes, io, 0, 0, share, OPEN, options)

    def close_file(self, opened):
        """The last handle for an opened file is closed. If it is to be deleted that happens when nobody else has it open."""
        node = opened.node
        if node:
            node.opened.remove(opened)
            node.deleted = getattr(node, 'deleted', False) or opened.delete
            if node.deleted and not node.opened and node.parent:
                node.parent.children.pop(node.name.lower(), None)
                self.tell(('note', f'{opened.path} is deleted'))

    def opened(self, handle):
        """What a handle stands for, or None if it is none for a file."""
        thing = self.things.get(self.handles.get(handle))
        return thing if isinstance(thing, Opened) else None

    # ---- reading and writing

    def transfer(self, handle, event, io, buffer, size, offset, move):
        """Has `move`, read_bytes or write_bytes, carry out a call of NtReadFile or NtWriteFile: now, or later for overlapped calls with a delay.
        A read at or past the end completes at once. Returns the status."""
        opened = self.opened(handle)
        if opened is None:
            return status.INVALID_HANDLE
        if not opened.access & (WRITES if move == self.write_bytes else READS):
            return status.ACCESS_DENIED
        at_once = opened.options & SYNCHRONOUS
        place = opened.position if offset == 0 else struct.unpack('<q', self.console.side.read(offset, 8))[0]
        event = self.handles.get(event & ~3)           # the kernel does not look at the lowest two bits of a handle

        def signal(record, state):
            if record:
                self.memory.write32(record + STATE, state)

        def later():
            self.store_words(io, *move(opened, place, buffer, size))
            signal(opened.record, 1)
            signal(event, 1)

        def at_the_end():                              # a read there is not worth to wait for: it ends at once
            return move == self.read_bytes and place >= len(opened.node.data)

        if not at_once and self.setup.get('delay') and not at_the_end():
            signal(opened.record, 0)
            signal(event, 0)
            self.later.append((self.now + self.setup['delay'] * MILLISECOND, later))
            return status.PENDING
        result, moved = move(opened, place, buffer, size)
        if result in (status.SUCCESS, status.END_OF_FILE):
            self.store_words(io, result, moved)
            if at_once:
                opened.position = place + moved
            signal(event, 1)
        return result

    def read_bytes(self, opened, place, buffer, size):
        """Reads from a file or a partition. Returns the status and how many bytes."""
        if opened.partition:
            self.memory.write(buffer, opened.partition.read(place, size))
            return status.SUCCESS, size
        data = opened.node.data
        if place >= len(data) and size:
            return status.END_OF_FILE, 0
        self.memory.write(buffer, data[place:place + size])
        opened.node.used = self.now
        return status.SUCCESS, min(size, len(data) - place)

    def write_bytes(self, opened, place, buffer, size):
        """Writes to a file or a partition. Returns the status and how many bytes."""
        new = self.console.side.read(buffer, size)
        if opened.partition:
            opened.partition.write(place, new)
        else:
            data, volume = opened.node.data, opened.volume
            grows = volume.clusters_for(max(place + size, len(data))) - volume.clusters_for(len(data))
            if volume.used() + grows > volume.clusters:
                return status.DISK_FULL, 0
            data.extend(bytes(max(place - len(data), 0)))
            data[place:place + size] = new
            opened.node.written = self.now
        self.tell_bytes(opened, place, new)
        return status.SUCCESS, size

    def tell_bytes(self, opened, place, data):
        """Notes what was written: the first bytes, and a check sum of all if there are more."""
        few = data[:48].hex(' ') + (f' .., check sum {zlib.crc32(data):08x}' if len(data) > 48 else '')
        self.tell(('note', f'{opened.path} gets {len(data)} bytes at {place}: {few}'))

    def NtReadFile(self, handle, event, routine, context, io, buffer, size, offset):
        """Reads from a file. `io` gets the status and the number of bytes. Without an offset it uses the file position. Only synchronous calls
        advance it. If the file was opened for overlapped calls it may return STATUS_PENDING; at the end the event is set then, or without one
        the file itself counts as signaled."""
        return self.transfer(handle, event, io, buffer, size, offset, self.read_bytes)

    def NtWriteFile(self, handle, event, routine, context, io, buffer, size, offset):
        """Writes to a file, in the same way."""
        return self.transfer(handle, event, io, buffer, size, offset, self.write_bytes)

    def NtFlushBuffersFile(self, handle, io):
        """Checks the file handle. Writes already go to the in-memory disk."""
        return status.SUCCESS if self.opened(handle) else status.INVALID_HANDLE

    # ---- what is known of a file

    def network_open(self, node, volume):
        """The record of the kernel with the times, the size and the attributes of a file."""
        size = len(node.data) if node.data is not None else 0
        allocated = volume.clusters_for(size) * volume.cluster_size
        return node.times() + struct.pack('<QQI', allocated, size, node.attributes) + bytes(4)

    def NtQueryInformationFile(self, handle, io, information, size, kind):
        """Tells the position (14) or times, size and attributes (34) of an open file."""
        opened = self.opened(handle)
        if opened is None:
            return status.INVALID_HANDLE
        if kind == POSITION:
            self.memory.write(information, struct.pack('<Q', opened.position))
        elif kind == NETWORK_OPEN:
            self.memory.write(information, self.network_open(opened.node, opened.volume))
        else:
            return status.INVALID_PARAMETER
        self.store_words(io, status.SUCCESS, size)
        return status.SUCCESS

    def NtSetInformationFile(self, handle, io, information, size, kind):
        """Changes something of an open file: times and attributes (4), whether it is deleted when it is closed (13), the position (14), and
        where it ends (20). A request to reserve space (19) succeeds without changing the file."""
        opened = self.opened(handle)
        if opened is None:
            return status.INVALID_HANDLE
        data, node = self.console.side.read(information, size), opened.node
        if kind == BASIC:
            created, used, written, _, attributes = struct.unpack_from('<4QI', data)
            node.created, node.used, node.written = created or node.created, used or node.used, written or node.written
            if attributes:
                node.attributes = (attributes & ~NORMAL or NORMAL) if node.children is None else attributes & ~NORMAL | DIRECTORY
            self.tell(('note', f'{opened.path} has the attributes {node.attributes:x} and the time {node.written} now'))
        elif kind == DISPOSITION:
            if data[0] and node.children:
                return status.DIRECTORY_NOT_EMPTY
            if data[0] and node.attributes & READ_ONLY:
                return status.CANNOT_DELETE
            opened.delete = bool(data[0])
        elif kind == POSITION:
            opened.position = struct.unpack_from('<Q', data)[0]
        elif kind == END:
            end = struct.unpack_from('<Q', data)[0]
            node.data[:] = node.data[:end].ljust(end, b'\0')
            self.tell(('note', f'{opened.path} ends at {end}'))
        elif kind != ALLOCATION:
            return status.INVALID_PARAMETER
        self.store_words(io, status.SUCCESS, 0)
        return status.SUCCESS

    def NtQueryFullAttributesFile(self, attributes, information):
        """Tells times, size and attributes of a file by its name."""
        result, volume, _, _, _, node, _ = self.open_path(self.full_path(attributes))
        if result == status.SUCCESS and node is None:
            result = status.OBJECT_NAME_NOT_FOUND
        if result == status.SUCCESS:
            self.memory.write(information, self.network_open(node, volume))
        return result

    def NtQueryDirectoryFile(self, handle, event, routine, context, io, buffer, size, kind, pattern, restart: BYTE):
        """Tells the next entry of a folder whose name fits the pattern, which counts from the first call. Returns STATUS_NO_SUCH_FILE if there is none at all,
        STATUS_NO_MORE_FILES at the end."""
        opened = self.opened(handle)
        if opened is None or opened.node.children is None:
            return status.INVALID_HANDLE
        first = opened.names is None
        if first or restart:
            if first:
                opened.pattern = self.string(pattern).decode('latin-1').lower() if pattern else ''
            opened.names = sorted(name for name in opened.node.children if not opened.pattern or fnmatch.fnmatchcase(name, opened.pattern))
        while opened.names:
            node = opened.node.children.get(opened.names.pop(0))
            if node:
                name = node.name.encode('latin-1')
                size = len(node.data) if node.data is not None else 0
                record = struct.pack('<II', 0, 0) + node.times() + struct.pack('<QQII', size, size, node.attributes, len(name)) + name
                self.memory.write(buffer, record)
                self.store_words(io, status.SUCCESS, len(record))
                return status.SUCCESS
        return status.NO_SUCH_FILE if first else status.NO_MORE_FILES

    # ---- volumes and partitions

    def NtQueryVolumeInformationFile(self, handle, io, information, size, kind):
        """Tells (3) how many clusters a volume has, how many are free, how many sectors a cluster has, and how many bytes a sector."""
        opened = self.opened(handle)
        if opened is None:
            return status.INVALID_HANDLE
        volume = opened.volume
        self.memory.write(information, struct.pack('<QQII', volume.clusters, volume.clusters - volume.used(), volume.cluster_size // SECTOR, SECTOR))
        self.store_words(io, status.SUCCESS, 24)
        return status.SUCCESS

    def NtDeviceIoControlFile(self, handle, event, routine, context, io, code, source, source_size, target, target_size):
        """Asks the driver of a disk something: the geometry, or how large a partition is."""
        opened = self.opened(handle)
        if opened is None or not opened.partition:
            return status.INVALID_HANDLE
        size = opened.partition.size
        if code == GEOMETRY:
            self.memory.write(target, struct.pack('<QIIII', size // (SECTOR * 63 * 255), 12, 255, 63, SECTOR))
        elif code == PARTITION:
            self.memory.write(target, struct.pack('<QQIIBBBB', 0, size, 0, 3, 0, 0, 1, 0))
        else:
            return status.INVALID_DEVICE_REQUEST
        self.store_words(io, status.SUCCESS, target_size)
        return status.SUCCESS

    def NtFsControlFile(self, handle, event, routine, context, io, code, source, source_size, target, target_size):
        """Asks a file system something: to forget what it knows of a volume (90020), because that was formatted."""
        opened = self.opened(handle)
        self.volumes.pop(opened.path.lower(), None)
        return status.SUCCESS

    # ---- links

    def IoCreateSymbolicLink(self, name, target):
        """Makes a name, such as \\??\\T:, stand for a path. Fails if it stands for one already."""
        link, path = self.string(name).decode('latin-1'), self.string(target).decode('latin-1')
        self.tell(('note', f'{link} stands for {path}'))
        if link.lower() in self.links:
            return status.OBJECT_NAME_COLLISION
        self.links[link.lower()] = path.rstrip('\\')
        return status.SUCCESS

    def IoDeleteSymbolicLink(self, name):
        """Forgets such a name."""
        link = self.string(name).decode('latin-1')
        self.tell(('note', f'{link} stands for nothing any more'))
        return status.SUCCESS if self.links.pop(link.lower(), None) else status.OBJECT_NAME_NOT_FOUND

    def NtOpenSymbolicLinkObject(self, handle, attributes):
        """Opens such a name, to ask what it stands for."""
        path = self.full_path(attributes).lower()
        if path not in self.links:
            return status.OBJECT_NAME_NOT_FOUND
        self.store(handle, self.new_handle(('link', path)))
        return status.SUCCESS

    def NtQuerySymbolicLinkObject(self, handle, string, length):
        """Tells what it stands for. Fails if there is not enough room."""
        target = self.links[self.things[self.handles[handle]][1]].encode('latin-1')
        _, room, buffer = struct.unpack('<HHI', self.console.side.read(string, 8))
        if len(target) > room:
            return status.BUFFER_TOO_SMALL
        self.memory.write(buffer, target)
        self.memory.write16(string, len(target))
        if length:
            self.store(length, len(target))
        return status.SUCCESS
