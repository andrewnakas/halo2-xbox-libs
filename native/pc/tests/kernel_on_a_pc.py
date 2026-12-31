"""The kernel of native/pc in the place of the made-up one: has what the runs of native/system ask of a kernel in Python. They look into its files, change its
settings, and let it have no memory; here all that goes to the program with the real kernel, or into the folder with its drives."""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import types

import build
from base_console import STORAGE  # native/xapilib/tests
from base_kernel import OTHER_TITLES, SETTINGS, TITLE, made_up_key  # native/system/tests
from beside import VARIABLES  # native/tests
from console_memory import GAME, Memory
from kernel_records import CERTIFICATE_OTHER_TITLES, CERTIFICATE_RATING, CERTIFICATE_REGION, CERTIFICATE_VERSION, EXECUTABLE_CERTIFICATE
from runs import Restart
from system_kernel import PAGE, Thread

PROGRAM = 'pc_steps'
CERTIFICATE_TITLE = 8                                  # s_certificate::title_id, and behind it the name
READ_ONLY = 1
# In front of what belongs to the game is memory that the made-up kernel would give out: here nobody else uses it, so the test puts there what it hands to the
# program besides, a page for each purpose
RECORD, NAME, IMAGE, BYTES = (GAME - (i + 1) * PAGE for i in range(4))
# variables of the library that a run reads or writes itself, at the address that they have in the original
NAMED_BY_RUNS = ('g_signature_file_folder', 'g_online_signature_begin_call', 'g_online_signature_add_call', 'g_online_signature_end_call', 'g_network_stack',
                 'g_heap_debug_flags', 'g_new_handler', 'g_malloc_calls_new_handler')
ALL_MEMORY = 0x4000                                    # pages: k_console_pages in parts.h
RESTARTS = 3                                           # the exit code k_exit_restarts in start.cpp
GIVES_UP = 'STOPPED: the program cannot go on (KeBugCheck)'           # the last line of the log of a program that ends by itself


def symbols_of(program):
    """The addresses of the variables and functions of a program: name -> address. In a program for Windows each name has a line in front."""
    found = subprocess.run(['nm', program], capture_output=True, text=True, check=True).stdout
    line = '_' if program.endswith('.exe') else ''
    return {name: int(address, 16) for address, name in re.findall(rf'^([0-9a-f]+) \w {line}(\S+)$', found, re.M)}


class WholeMemory(Memory):
    """All memory of the program. What the test shares with it is read directly, the rest through messages."""

    def __init__(self, console, symbols):
        self.console, self.shared = console, console.side.memory
        self.places = {VARIABLES[name]: symbols[name] for name in NAMED_BY_RUNS}
        self.bytes = self.shared.bytes

    def place(self, address, size=1):
        return self.shared.place(address, size)

    def read(self, address, size):
        address = self.places.get(address, address)
        return self.shared.read(address, size) if self.place(address, size) is not None else self.console.side.read(address, size) if size else b''

    def write(self, address, data):
        address = self.places.get(address, address)
        if self.place(address, len(data)) is not None:
            self.shared.write(address, data)
        else:
            for at in range(0, len(data), PAGE):
                part = bytes(data[at:at + PAGE])
                self.shared.write(BYTES, part)
                self.console.quietly('write_memory', address + at, BYTES, len(part))

    def words(self, address, count):
        return struct.unpack(f'<{count}I', self.read(address, 4 * count))

    def read32(self, address):
        return self.words(address, 1)[0]

    def write32(self, address, value):
        self.write(address, struct.pack('<I', value & 0xffffffff))

    def read16(self, address):
        return struct.unpack('<H', self.read(address, 2))[0]

    def write16(self, address, value):
        self.write(address, struct.pack('<H', value & 0xffff))

    def read8(self, address):
        return self.read(address, 1)[0]

    def write8(self, address, value):
        self.write(address, bytes([value & 0xff]))


class Links:
    """The drive letters, which the program has: a name such as \\??\\T: -> what it stands for."""

    def __init__(self, kernel):
        self.memory, self.call = kernel.memory, kernel.console.quietly

    def string(self, place, text):
        """Puts a counted string into a page. Returns its address."""
        data = text.encode('latin-1')
        self.memory.write(place, struct.pack('<HHI', len(data), len(data) + 1, place + 8) + data + b'\0')
        return place

    def __getitem__(self, name):
        attributes, handle, target, room = RECORD, RECORD + 0x20, RECORD + 0x30, RECORD + 0x40
        self.memory.write(attributes, struct.pack('<III', 0, self.string(NAME, name), 0))
        if self.call('NtOpenSymbolicLinkObject', handle, attributes):
            raise KeyError(name)
        self.memory.write(target, struct.pack('<HHI', 0, PAGE // 2, room))
        self.call('NtQuerySymbolicLinkObject', self.memory.read32(handle), target, 0)
        self.call('NtClose', self.memory.read32(handle))
        return self.memory.read(room, self.memory.read16(target)).decode('latin-1')

    def __setitem__(self, name, target):
        self.call('IoCreateSymbolicLink', self.string(NAME, name), self.string(RECORD, target))

    def __delitem__(self, name):
        self.call('IoDeleteSymbolicLink', self.string(NAME, name))


class Settings(dict):
    """The settings by their numbers. None stands for one that cannot be read."""

    def __init__(self, kernel, values):
        super().__init__()
        self.memory, self.call = kernel.memory, kernel.console.quietly
        self.update(values)

    def __setitem__(self, index, value):
        super().__setitem__(index, value)
        self.memory.write(RECORD, value or b'')
        self.call('ExSaveNonVolatileSetting', index, 4 if len(value or b'') == 4 else 3, RECORD, len(value or b''))

    def update(self, values):
        for index, value in values.items():
            self[index] = value


class Volumes(dict):
    """The partitions. Those of a PC have only one thing that a run can change: whether they are there."""

    def __init__(self, folder):
        self.folder = folder

    def __getitem__(self, name):
        return types.SimpleNamespace()

    def __delitem__(self, name):
        shutil.rmtree(os.path.join(self.folder, name.lower().split('\\')[-1]))


def on_a_pc(made_up):
    """Stands for the class `made_up`, a kernel in Python, where the program has a real one. What that class answers for besides the kernel, such as the
    game's own function, it answers for here, too."""

    class KernelOnAPC(made_up):
        also = (*made_up.also, 'kernel_log')

        def __init__(self, console, tell, **setup):
            self.console, self.tell, self.setup, self.folder = console, tell, setup, setup['folder']
            program = next(word for word in console.side.process.args if os.path.basename(word).startswith(PROGRAM))
            self.symbols = symbols_of(program)
            self.keeps_room = not program.endswith('.exe')           # for a file that becomes longer: Wine makes a hole in it instead
            self.memory = console.side.memory = WholeMemory(console, self.symbols)
            self.threads, self.running, self.last_time = {}, Thread(0, 0), 0      # threads: address of the record -> Thread
            self.rooms_left, self.blocks, self.highest = None, {}, {'heap': 0}
            self.links, self.volumes = Links(self), Volumes(self.folder)
            self.settings = Settings(self, {**SETTINGS, **setup.get('settings', {})})
            self.set_up(setup)

        def set_up(self, setup):
            """Makes the console and the header of the program what the run wants, as BaseKernel.make_executable and make_variables do."""
            write, write32, symbols = self.memory.write, self.memory.write32, self.symbols
            for place, value in setup.get('executable', {}).items():
                write32(symbols['g_executable'] + place, value)
            certificate = self.memory.read32(symbols['g_executable'] + EXECUTABLE_CERTIFICATE)
            write(certificate + CERTIFICATE_TITLE, struct.pack('<I', setup.get('title', TITLE)) + 'Made-up title\0'.encode('utf-16-le'))
            write(certificate + CERTIFICATE_OTHER_TITLES, struct.pack('<2I', *OTHER_TITLES))
            for place, value in ((CERTIFICATE_REGION, 7), (CERTIFICATE_RATING, 3), (CERTIFICATE_VERSION, 5)):
                write32(certificate + place, value)
            write32(symbols['HalDiskCachePartitionCount'], setup.get('cache_partitions', 3))
            path = setup.get('image', '\\Device\\Cdrom0\\default.xbe').encode()
            write(IMAGE, path + b'\0')
            write(symbols['XeImageFileName'], struct.pack('<HHI', len(path), len(path) + 1, IMAGE))
            write32(symbols['g_thread_storage_size'], STORAGE)
            for name, size in (('XboxHDKey', 16), ('XboxSignatureKey', 16), ('XboxAlternateSignatureKeys', 256)):
                write(symbols[name], made_up_key(name, size))

        def note_thread(self):
            """An event has come: finds out which thread runs. For the messages all of them have the number 0, because the kernel changes between them by
            itself."""
            record = self.memory.read32(self.symbols['g_running_thread'])
            self.running = self.threads.setdefault(record, Thread(0, record))

        def kernel_log(self, text):
            """A line of the log. It can be the last thing that the program does."""
            self.last_time = self.now
            self.tell(('note', self.console.side.text(text).decode('latin-1').removeprefix('not on a PC: ')))

        # ---- what the runs look at and change

        @property
        def rooms(self):
            """As in SystemKernel how many times there still is memory; the program only knows none and enough. A game that is itself the source of memory for
            a heap has that from here, from new_block and free."""
            return self.rooms_left

        @rooms.setter
        def rooms(self, value):
            self.rooms_left = value
            if value in (0, None) and self.console.runs():
                self.console.quietly('set_memory_left', ALL_MEMORY if value is None else 0)

        @property
        def now(self):
            if not self.console.runs():
                return self.last_time
            self.console.quietly('KeQuerySystemTime', RECORD)
            return struct.unpack('<Q', self.memory.read(RECORD, 8))[0]

        @now.setter
        def now(self, value):
            self.memory.write(RECORD, struct.pack('<Q', value))
            self.console.quietly('NtSetSystemTime', RECORD, 0)

        def outlives(self):
            """What a restart leaves: the folder with the drives, and the page for the next program, which is a file there when the program has ended."""
            page = os.path.join(self.folder, 'launch_data.bytes')
            if self.console.runs():
                address = self.memory.read32(self.symbols['LaunchDataPage'])
                return {'folder': self.folder, 'page': self.memory.read(address, PAGE) if address else None}
            return {'folder': self.folder, 'page': open(page, 'rb').read() if os.path.exists(page) else None}

        def path_on_pc(self, path):
            """The path of the PC for one of the console, whose names may have other capital letters there."""
            if path.startswith('\\??\\'):
                path = self.links[path[:6]] + path[6:]
            names = [name for name in path.split('\\') if name and name.lower() not in ('device', 'harddisk0')]
            found = os.path.join(self.folder, names[0].lower())
            for name in names[1:]:
                same = [other for other in (os.listdir(found) if os.path.isdir(found) else ()) if other.lower() == name.lower()]
                found = os.path.join(found, *(same or [name]))
            return found

        def file(self, path, data=None, attributes=0):
            """As FileSystem.file: what is in a file or a folder, or None if nothing is there. With `data` a new file."""
            where = self.path_on_pc(path)
            if data is None:
                return (sorted(map(str.lower, os.listdir(where))) if os.path.isdir(where) else open(where, 'rb').read() if os.path.exists(where) else None)
            os.makedirs(os.path.dirname(where), exist_ok=True)
            if os.path.exists(where):
                os.remove(where)
            with open(where, 'wb') as file:
                file.write(data)
            if attributes & READ_ONLY:
                os.chmod(where, 0o444)
            return data

    return KernelOnAPC


def console_on_a_pc(made_up):
    """The console of the runs `made_up`, with the kernel of a PC."""

    class ConsoleOnAPC(made_up):
        kernel = on_a_pc(made_up.kernel)

        def __init__(self, command, reference, log=None, folder=None, **setup):
            """folder: with the drives of the console before a restart. The rest is as in Console. The name of a new one has that of a partition in it, which must
            not matter."""
            folder = folder or tempfile.mkdtemp(prefix='of_partition0_and_others-', dir=build.OUT)
            super().__init__(['env', 'FOLDER_OF_THE_CONSOLE=' + folder, *command], reference, log, folder=folder, **setup)

        def prepare(self):
            """Nothing is left to do: see KernelOnAPC.set_up."""

        def compared(self):
            """Of the memory only that of the game: what the library and the kernel keep has other addresses here."""
            return [(GAME, self.placed)]

        def note_changes(self, quietly=False):
            """Says besides that everything up to here is written down: here test_pc_steps.py compares the memory."""
            super().note_changes(quietly)
            self.log.append(('looked at',))

        def runs(self):
            """Whether the program has not ended."""
            return self.side.process.poll() is None

        def event(self):
            try:
                event = super().event()
            except RuntimeError as error:              # the program has ended
                if f'ended with {RESTARTS}' in str(error) or GIVES_UP in str(error):
                    raise Restart from error
                raise
            self.kernel.note_thread()
            return event

        def quietly(self, name, *arguments):
            """Calls a function of the program on the thread that waits for the test, and writes nothing down."""
            self.side.begin(self.side.thread, name, arguments)
            kind, _, *what = self.side.event()
            assert kind == 'done', (name, what)
            return what[0]

        def pass_time(self, milliseconds):
            """The first thread of the game does nothing for a while."""
            self.side.begin(0, 'rest_for', [milliseconds])
            self.go_on()

    return ConsoleOnAPC
