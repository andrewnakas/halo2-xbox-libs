"""The console for the runs of the base library, and of libraries that are built with it: the whole made-up kernel, and what the base library calls of the game
and of the sound library.

On the console the start of a program gives the drives their names and makes the heap. That part of the library needs texts of the executable, so here
`begin` does the same without it."""
import struct

from base_kernel import OWN_VARIABLES, TITLE, BaseKernel
from beside import AT, VARIABLES
from runs import Console, runs_into
from system_kernel import MEMORY_OF_THE_GAME

# numbers of which each program can have others. The original gets the same as native/xapilib/variables.cpp has
OUR_CHOICE = {'g_heap_segment_reserve': [0x40000], 'g_heap_segment_commit': [0x4000], 'g_heap_decommit_total_threshold': [0x8000],
              'g_heap_decommit_block_threshold': [0x3000], 'g_physical_protections': [2, 4, 4, 4]}


class LibraryKernel(BaseKernel):
    """The whole kernel, and what else the base library calls."""
    also = 'video_cable_kind', 'debugger_prints', 'read_time_stamp'

    # ---- the sound library

    def video_cable_kind(self):
        """Which cable leads to the television: 1 = high definition."""
        return self.setup.get('cable', 6)

    # ---- what the processor or the debugger does

    def debugger_prints(self, text):
        """Writes a text for the debugger."""
        self.tell(('note', 'for the debugger: ' + self.string(text).decode('latin-1')))

    def read_time_stamp(self):
        """The counter of the processor's clock, its low half."""
        return (self.now * 73 + 12345) & 0xffffffff


class BaseConsole(Console):
    kernel = LibraryKernel
    others = {**MEMORY_OF_THE_GAME, 'video_cable_kind': AT['video_cable_kind']}
    instructions = ((AT['QueryPerformanceCounter'], b'\x0f\x31', 'read_time_stamp', ()),      # rdtsc
                    (AT['OutputDebugStringA'], b'\xcd\x2d\xcc', 'debugger_prints', ('ecx',)))      # int 2dh, and int3 behind it
    quiet = 'debugger_prints',
    callbacks = {number: 1 for number in range(1, 20)}                   # functions of threads
    one_byte = 'RtlFreeHeap',
    without_result = ('Sleep', 'SetLastError', 'GlobalMemoryStatus', 'GetLocalTime', 'GetSystemTimeAsFileTime', 'XPhysicalProtect', 'OutputDebugStringA',
                      'XRegisterThreadNotifyRoutine', 'RaiseException', 'XMemFreeDefault', 'XapiInitAutoPowerDown', 'XAutoPowerDownResetTimer',
                      'XSaveFloatingPointStateForDpc', 'XRestoreFloatingPointStateForDpc')

    def prepare(self):
        """Gives the variables of the library their values: how many bytes the variables of a thread take and where compiled code finds them, and OUR_CHOICE."""
        memory = self.side.memory
        memory.write32(VARIABLES['g_thread_storage_size'], OWN_VARIABLES)
        memory.write32(VARIABLES['_tls_index'], -OWN_VARIABLES // 4)
        self.kernel.RtlInitializeCriticalSection(VARIABLES['g_thread_notify_lock'])
        if not self.side.sameness.functions:           # the original
            for name, values in OUR_CHOICE.items():
                memory.write(VARIABLES[name], struct.pack(f'<{len(values)}I', *values))


# ---- for the runs

RUNS = {}
READ, WRITE = 0x80000000, 0x40000000                   # access to a file
CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING = range(1, 6)
BEGIN, CURRENT, END = range(3)                         # where SetFilePointer counts from
READ_ONLY, HIDDEN, FOLDER, NORMAL, OVERLAPPED, WITH_FOLDERS = 1, 2, 0x10, 0x80, 0x40000000, 0x2000000      # attributes and flags of files
FOREVER = INVALID = FAILED = 0xffffffff
(NOT_FOUND, NO_SUCH_PATH, ACCESS_DENIED, NO_MORE_FILES, IN_USE, END_OF_FILE, WRONG_PARAMETER, DISK_FULL, FOLDER_NOT_EMPTY, EXISTS, INCOMPLETE,
 PENDING) = 2, 3, 5, 18, 32, 38, 87, 112, 145, 183, 996, 997      # errors of Win32


def begin(g):
    """Does what the start of a program does on the console: gives the drives D:, T: and U: their names, makes the folders of the title, and its heap."""
    g.kernel.links['\\??\\d:'] = '\\device\\disc'
    for drive, folder in (('t', 'data of titles'), ('u', 'saved games')):
        path = f'\\device\\disk\\{folder}\\{TITLE:08x}'
        g.kernel.folder(path)
        g.kernel.links[f'\\??\\{drive}:'] = path
    g.memory.write32(VARIABLES['g_process_heap'], g.call('HeapCreate', 0, 0x1000, 0))


run = runs_into(RUNS, begin=begin)                     # its setup: see BaseKernel, FileSystem and SystemKernel


def wide(text):
    """A text of 16-bit characters with its 0."""
    return text.encode('utf-16-le') + b'\0\0'


def text_at(g, address, count=260):
    """The text at an address."""
    return g.memory.read(address, count).split(b'\0')[0].decode('latin-1')


def wide_at(g, address, count=260):
    """The text of 16-bit characters at an address."""
    return g.memory.read(address, 2 * count).decode('utf-16-le', 'replace').split('\0')[0]


def last_error(g):
    return g.call('GetLastError')


def open_file(g, path, access=READ | WRITE, how=OPEN_ALWAYS, share=0, flags=NORMAL):
    """Opens a file and asks for the error, which says something after a success as well. Returns its handle, or INVALID."""
    file = g.call('CreateFileA', path, access, share, 0, how, flags, 0)
    last_error(g)
    return file


def write(g, file, data, overlapped=0):
    """Writes to a file. Returns how many bytes were written, or None if that has failed or goes on."""
    done = g.place([0])
    return g.memory.read32(done) if g.call('WriteFile', file, data, len(data), done, overlapped) else None


def read(g, file, size, overlapped=0):
    """Reads from a file. Returns the bytes, or None if that has failed or goes on."""
    done, buffer = g.place([0]), g.place(bytes(size))
    return g.memory.read(buffer, g.memory.read32(done)) if g.call('ReadFile', file, buffer, size, done, overlapped) else None
