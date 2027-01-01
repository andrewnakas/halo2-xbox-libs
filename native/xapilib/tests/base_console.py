"""The console for the runs of the base library, and of libraries that are built with it: the whole made-up kernel, and what the base library calls of the game
and of the sound library."""
from base_kernel import BaseKernel
from beside import AT, MEMORY_OF_THE_GAME, VARIABLES
from runs import Console, runs_into

STORAGE = 0x94                                         # bytes for the variables of a thread, as mainCRTStartup calculates them


class LibraryKernel(BaseKernel):
    """The whole kernel, and what else the base library calls."""
    also = 'title_main', 'video_cable_kind', 'debugger_prints', 'read_time_stamp'
    caller_takes_off = 'title_main',

    # ---- the game

    def title_main(self, count, arguments, environment):
        """The game's own function, which starts when the library is ready."""
        return self.console.game['main']()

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


# the lists of functions that run at the start, at the end, and in place of XLaunchNewImageA. Each has a last entry with _end behind its name
LISTS = ('g_runtime_initializers', 'g_c_initializers', 'g_cpp_initializers', 'g_c_terminators', 'g_last_terminators', 'g_launch_hooks')

COMMIT_FOR_HEAP, LAUNCH = 20, 21                       # numbers of functions of the game: one makes memory of a heap usable, one starts another program


class BaseConsole(Console):
    kernel = LibraryKernel
    others = {**MEMORY_OF_THE_GAME, 'title_main': 0x12190,                # the game's own function
              'video_cable_kind': AT['video_cable_kind']}
    instructions = ((AT['QueryPerformanceCounter'], 'rdtsc', 'read_time_stamp', (), ('eax', 'edx')),
                    (AT['OutputDebugStringA'], 'int int3', 'debugger_prints', ('ecx',), ()))
    quiet = 'debugger_prints',
    callbacks = {**{number: 1 for number in range(1, 20)}, COMMIT_FOR_HEAP: 3, LAUNCH: 4}      # the first ones are functions of threads
    one_byte = 'RtlFreeHeap', 'RtlpCutoverTimeToSystemTime'
    without_result = ('Sleep', 'SetLastError', 'GlobalMemoryStatus', 'GetLocalTime', 'GetSystemTimeAsFileTime', 'XPhysicalProtect', 'OutputDebugStringA',
                      'XRegisterThreadNotifyRoutine', 'XCloseContentSignatures', 'RaiseException', 'XMemFreeDefault', 'XapiInitProcess', 'mainCRTStartup',
                      'XapiInitAutoPowerDown', 'XAutoPowerDownResetTimer', 'XSaveFloatingPointStateForDpc', 'XRestoreFloatingPointStateForDpc',
                      'XapiShutdownNotification', 'XapipUpdateDashIfNecessary')

    def prepare(self):
        """How many bytes the variables of a thread take and where compiled code finds them: mainCRTStartup sets this. And in the lists of the original there
        are functions of the game and of other libraries: only those stay that the build has, too."""
        memory, here = self.side.memory, {address for address, _ in self.side.variables.values()}
        memory.write32(VARIABLES['g_thread_storage_size'], STORAGE)
        memory.write32(VARIABLES['_tls_index'], -STORAGE // 4)
        if self.is_original:
            for name in LISTS:
                for address in range(VARIABLES[name] + 4, VARIABLES[name + '_end'], 4):
                    if address not in here:
                        memory.write32(address, 0)
            if VARIABLES['g_floating_point_initializer'] not in here:
                memory.write32(VARIABLES['g_floating_point_initializer'], 0)


# ---- for the runs

RUNS = {}
READ, WRITE = 0x80000000, 0x40000000                   # access to a file
CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING = range(1, 6)
BEGIN, CURRENT, END = range(3)                         # where SetFilePointer counts from
READ_ONLY, HIDDEN, FOLDER, NORMAL, OVERLAPPED, WITH_FOLDERS = 1, 2, 0x10, 0x80, 0x40000000, 0x2000000      # attributes and flags of files
FOREVER = INVALID = FAILED = 0xffffffff
(NOT_FOUND, NO_SUCH_PATH, ACCESS_DENIED, NO_MORE_FILES, IN_USE, END_OF_FILE, WRONG_PARAMETER, DISK_FULL, FOLDER_NOT_EMPTY, EXISTS, INCOMPLETE,
 PENDING) = 2, 3, 5, 18, 32, 38, 87, 112, 145, 183, 996, 997      # errors of Win32


run = runs_into(RUNS, begin=lambda g: g.call('XapiInitProcess'))      # its setup: see BaseKernel, FileSystem and SystemKernel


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
