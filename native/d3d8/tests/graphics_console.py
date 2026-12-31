"""The console for the runs of the graphics library: the made-up chip and display, and what the library calls of the kernel, of the base library and of the
game. A port has to give the same functions: the methods of GraphicsKernel with capital letters, and those of SystemKernel (native/system/tests) that the
sources in src/d3d8 call."""
import status
from beside import AT, MEMORY_OF_THE_GAME
from chip import Chip, commands_between
from console_memory import PHYSICAL
from game_side import PLACES, SHARED, build_game_side, load_game_side
from runs import Console, Hardware
from system_kernel import TEXT, SystemKernel

DEVICE = SHARED['g_device']
# members of s_device (include/d3d8_lib.h) that the tests look at or set, by their distance from its beginning. Those from `flips` on are in its part for the driver
MEMBERS = {'put': 0, 'limit': 4, 'flags': 8, 'push_start': 0x24, 'push_end': 0x28, 'gpu_time': 0x30, 'wraps': 0x40, 'patches_waiting': 0x50, 'patches': 0x264,
           'recording': 0x764, 'recorded': 0x768, 'outside_put': 0x770, 'lights': 0x7ac, 'light_kinds': 0x7cc, 'tool_command': 0x8d4, 'tool_data': 0x8dc,
           'materials': 0xf00, 'callback': 0x19fc, 'render_target': 0x1a04, 'channel': 0x1c20, 'flips': 0x1d9c, 'swap_callback': 0x1db4,
           'alarm_callback': 0x2470, 'retrace_event': 0x1dbc, 'fence_event': 0x1dcc}
DRIVER = 0x1c28                                        # s_device::miniport
RECORDING = 4                                          # a bit of `flags`: the commands go into a resource
SURFACE_SIZE, PICTURE = 0x18, 64                        # bytes of an s_surface; and where the picture begins in memory with such a header in front
FLIPS_SIZE = 0x18                                      # bytes of `flips`: which pictures the display has shown, and which one was ordered last

# instructions that the test carries out: the function that has the first one -> its name, the function of GraphicsKernel, registers for its arguments and
# its result
INSTRUCTIONS = {'s_miniport::read_processor_clock': ('rdtsc', 'read_processor_clock', (), ('eax', 'edx')),
                'd3d_handle_interrupt': ('in', 'port_in', ('dx',), ('al',)), 's_miniport::handle_retrace': ('in', 'port_in', ('dx',), ('al',)),
                's_miniport::start': ('out', 'port_out', ('dx', 'al'), ()),
                'd3d_handle_fifo': ('int3', 'debugger_stops', (), ()), 's_miniport::run_command': ('int3', 'debugger_stops', (), ()),
                'd3d_stop_on_error': ('int3', 'debugger_stops', (), ())}
# functions that return something; what another one leaves in eax means nothing
WITH_RESULT = {'Direct3D_CreateDevice', 'D3DDevice_Release', 'D3DDevice_Reset', 'D3DDevice_Swap', 'D3DDevice_PersistDisplay', 'd3d_answer_question',
               'D3DDevice_IsBusy', 'D3DDevice_BeginPush', 'D3DDevice_MakeSpace', 'MakeRequestedSpace', 'd3d_set_fence', 'D3DDevice_CreateTexture2',
               'D3DDevice_CreatePalette2', 'D3DResource_Release', 'd3d_add_reference', 'D3DResource_IsBusy', 'D3DTexture_GetSurfaceLevel2',
               'D3DPalette_Lock2', 'D3DDevice_GetDepthStencilSurface', 'D3DDevice_GetBackBuffer2', 'D3DDevice_EndVisibilityTest',
               'D3DDevice_GetVisibilityTestResult'}
PROCESSOR_CLOCKS = 733 / 1000                          # in a nanosecond
CLOCK_RATE = 733333333                                 # of QueryPerformanceCounter
ZEROS, FOR_THE_CHIP = 0x40000000, 0x80000000           # attributes of memory; bits 24 to 27 are the logarithm of the alignment
SUPERSEDE = 0                                          # a way to open a file: FILE_SUPERSEDE, a new one in place of the old


class GraphicsKernel(SystemKernel):
    """setup: `settings`: what the console says about cable, region and allowed modes, the usual one is for an ordinary cable, America, 60 hertz."""
    also = 'read_processor_clock', 'port_in', 'port_out', 'debugger_stops'
    caller_takes_off = 'DbgPrint', 'callback'
    saved_picture = 0                                  # stays on the screen over a restart
    mode_steps = 2                                     # retraces that a change of the mode takes
    looks_at_clock = 0
    late = 0                                           # how many of the next waits for the file take too long

    def __init__(self, console, tell, **setup):
        super().__init__(console, tell, **setup)
        self.film, self.while_asleep = {}, lambda: None
        self.pictures = set()                          # addresses of memory that begins with the header of the picture in it

    # ---- memory

    def XMemAllocDefault(self, size, attributes):
        """Memory from the heap, or in one piece for the chip. Returns 0 if there is none."""
        alignment = 1 << (attributes >> 24 & 15)
        return self.new_block(size, bytes(size) if attributes & ZEROS else None, 'physical' if attributes & FOR_THE_CHIP else 'heap',
                              max(alignment, 0x10) if alignment > 2 else 0x1000)

    def XMemFreeDefault(self, address, attributes):
        """Gives it back."""
        self.free(address)

    def MmAllocateContiguousMemoryEx(self, size, lowest, highest, alignment, protection):
        """Memory in one piece, for a picture that outlives the title."""
        picture = self.new_block(size, None, 'physical', max(alignment, 0x1000))
        self.pictures.add(picture)
        return picture

    def MmFreeContiguousMemory(self, address):
        """Gives it back."""
        self.free(address)

    def MmQueryAllocationSize(self, address):
        """How many bytes such memory has, in whole pages."""
        return (self.blocks.get(address, 0) + 0xfff) & ~0xfff

    def MmPersistContiguousMemory(self, address, size, persist):
        """Whether this memory keeps its contents over a restart."""

    def MmClaimGpuInstanceMemory(self, size, padding):
        """The end of the memory belongs to the chip from now on. Returns the address behind it; `padding` gets how much lies behind that."""
        self.memory.write_size(padding, 0x10000)
        return sum(PHYSICAL) - 0x10000

    # ---- the interrupt

    def KeDisconnectInterrupt(self, interrupt):
        """From now on it is not served."""
        self.interrupts = [one for one in self.interrupts if one[0] != interrupt]
        return 1

    # ---- the display and the bus

    def AvSendTVEncoderOption(self, registers, option, value, result):
        """Sets something in the video encoder, or asks it: 6 = cable, region and modes, 9 = a black screen, 11 and 14 = its filters, 15 = which half picture
        is shown."""
        self.store(result, self.setup.get('settings', 0x400101) if option == 6 else self.console.chip.retraces & 1)

    def AvSetDisplayMode(self, registers, step, mode, form, pitch, picture):
        """Switches the display to another mode, in steps, one after each retrace. Returns the next step, 0 = done."""
        return step + 1 if step < self.mode_steps else 0

    def AvGetSavedDataAddress(self):
        """The picture that the title before has left on the screen, or 0."""
        return self.saved_picture

    def AvSetSavedDataAddress(self, address):
        """Leaves a picture on the screen for the next title."""
        self.saved_picture = address

    def HalReadWritePCISpace(self, bus, slot, place, buffer, size, write):
        """Reads or writes the settings that the bus has of the chip."""
        if not write:
            self.store(buffer, 0)

    # ---- what the processor or the debugger does

    def port_in(self, port):
        """The port tells with bit 5 which half picture is shown."""
        return (self.console.chip.retraces & 1) << 5

    def port_out(self, port, value):
        """What writing there does is not known."""

    def read_processor_clock(self):
        """The counter of the processor's clock, its low half."""
        self.console.chip.go_on(100)                   # nanoseconds
        return int(self.console.chip.time * PROCESSOR_CLOCKS) & 0xffffffff

    def debugger_stops(self):
        """Stops in the debugger. There is none here: it goes on."""

    def DbgPrint(self, text: TEXT):
        """Writes a text for the debugger."""

    # ---- what only the films need: a file, clocks and waiting

    def NtCreateFile(self, handle, access, attributes, io, size, kind, share, what, options):
        """Makes a file or opens it. `handle` gets a number for it. There is only one."""
        self.store(handle, 0x40)
        if what == SUPERSEDE:
            self.film = {}
        return status.SUCCESS

    def NtWriteFile(self, handle, event, routine, context, io, buffer, size, position):
        """Writes to this place of the file."""
        self.film[self.memory.read32(position)] = self.memory.read(buffer, size)
        return status.SUCCESS

    def NtReadFile(self, handle, event, routine, context, io, buffer, size, position):
        """Reads what was written at this place."""
        data = self.film.get(self.memory.read32(position))
        if data is None:
            return status.END_OF_FILE
        self.memory.write(buffer, data)
        return status.SUCCESS

    def NtSetInformationFile(self, handle, io, information, size, kind):
        """Here: has the file deleted when it is closed."""
        return status.SUCCESS

    def NtClose(self, handle):
        """Closes the file."""
        return status.SUCCESS

    def GetDiskFreeSpaceExA(self, path: TEXT, available, total, free):
        """How many bytes there is room for on the disk."""
        self.store_words(available, 0x10000000, 0)
        return 1

    def SetFilePointerEx(self, handle, low, high, position, method):
        """Goes to a place in the file."""
        return 1

    def SetEndOfFile(self, handle):
        """The file is as long from now on as the place in it says."""
        return 1

    def GetLastError(self):
        """The error of the last function of the base library."""
        return 0

    def WaitForSingleObject(self, handle, milliseconds):
        """Waits until the last order for the file is carried out, or so many milliseconds."""
        self.late -= 1
        return status.TIMEOUT if self.late >= 0 else status.SUCCESS

    def Sleep(self, milliseconds):
        """Lets others run. For a film that is the tool on the other computer, whose part the run plays."""
        self.while_asleep()

    def QueryPerformanceCounter(self, counter):
        """A clock, as 64 bits: here it goes on by a millisecond with each look."""
        self.looks_at_clock += 1
        self.store_words(counter, self.looks_at_clock * (CLOCK_RATE // 1000), 0)
        return 1

    def QueryPerformanceFrequency(self, frequency):
        """How often this clock ticks in a second."""
        self.store_words(frequency, CLOCK_RATE, 0)
        return 1


NAMES = tuple(sorted(GraphicsKernel.names_and_counts()))


class Graphics(Hardware):
    """The chip and the display, as the console sees them: the registers at their addresses, the memory that belongs to the chip, and the memory of the console
    once more, for writes that do not stay in the processor's cache."""
    REGISTERS, INSTANCE = 0xfd000000, 0xfd700000
    registers_at = (REGISTERS, 0x700000), (0xfd800000, 0x10000)
    memory_at = (INSTANCE, 0x100000),
    mirrors_at = 0xf0000000,
    works = True

    def read(self, address, size):
        return self.console.chip.read(address - self.REGISTERS, size)

    def write(self, address, size, value):
        self.console.chip.write(address - self.REGISTERS, size, value)

    def looked_at(self, address):
        """The library looks how far the chip is, in memory: that gives the chip time."""
        self.console.chip.pass_time()

    def frame(self):
        """The thread sleeps. Nobody else runs: the chip does all that it can, and the display goes on."""
        self.console.chip.finish()
        self.console.chip.retrace()


class GraphicsConsole(Console):
    """setup: `settings`: see GraphicsKernel; `pace` and `errors`: see Chip."""
    kernel, hardware = GraphicsKernel, Graphics
    others = {'XMemFree': MEMORY_OF_THE_GAME['XMemFree'], **{name: AT[name] for name in (
        'XMemAllocDefault', 'XMemFreeDefault', 'GetDiskFreeSpaceExA', 'SetFilePointerEx', 'SetEndOfFile', 'GetLastError', 'WaitForSingleObject', 'Sleep',
        'QueryPerformanceCounter', 'QueryPerformanceFrequency')}}
    callbacks = {number: 1 for number in range(1, 10)}
    places = PLACES
    leaves_arguments = 'd3d_answer_question', 'LazySetState'
    instructions = tuple((AT[function], *what) for function, what in INSTRUCTIONS.items())
    more_variables = SHARED
    quiet = 'read_processor_clock', 'port_in'

    def prepare(self):
        """The chip begins. Around the original the functions that the game has in line are put beside it."""
        memory = self.side.memory
        self.chip = Chip(memory, memory.place(PHYSICAL[0]), memory.place(Graphics.INSTANCE), self.log.append, self.interrupt, self.setup.get('pace'),
                         self.setup.get('errors', False))
        self.written, self.kinds = 0, {}               # how far the push buffer was looked at; the kind of object on each subchannel
        self.watched = 0                               # the place in memory with the number of the last fence
        if self.is_original:
            self.addresses = load_game_side(self.side, build_game_side(NAMES))

    def of_library(self, name, count):
        """The same; the functions that the game has in line get all arguments on the stack."""
        return (self.addresses[name], ['stack'] * count) if name in self.addresses else super().of_library(name, count)

    def records_for(self, name, values):
        """Headers and the list of segments; and the picture for the next title, which has its header in front. What the chip reads has no addresses."""
        if name == 'MmAllocateContiguousMemoryEx':
            return 's_surface..',
        return ('s_surface', 's_fence[]') if name == 'XMemAllocDefault' and not values[1] & FOR_THE_CHIP else ()

    def has_result(self, name):
        return name in WITH_RESULT

    def interrupt(self):
        """The chip interrupts the processor, in the middle of what that does."""
        self.kernel.serve_interrupts()

    # ---- what has changed

    def compared(self):
        """Without the memory in one piece: there the chip works, too, and the library writes commands with calculated floats, which are compared one by one
        (Game.compare)."""
        return [region for region in super().compared() if region[0] < PHYSICAL[0]]

    def note_changes(self, quietly=False):
        """The same, and the commands that were put into the push buffer. And whoever looks at the number of the last fence from now on gives the chip time."""
        self.note_commands()
        super().note_changes(quietly)
        place = self.member('gpu_time')
        if place != self.watched:
            for address in filter(None, (self.watched, place)):
                self.side.watch(address, 4, address == place)
            self.watched = place

    def note_commands(self):
        """Writes down what is new in the push buffer. Recorded commands are only seen when the chip reads them."""
        end = self.member('put')
        if self.member('flags') & RECORDING:
            return
        first, last = self.member('push_start') & 0xfffffff, self.member('push_end') & 0xfffffff
        if not end or not first <= self.written < last:
            self.written = first
        if end:
            for subchannel, method, repeated, values in commands_between(self.side.memory, self.written, end & 0xfffffff, range(first, last),
                                                                         self.setup.get('errors', False)):
                if method is None:
                    self.log.append(('note', f'{subchannel:x} is written, which is no command'))
                    continue
                if method == 0:
                    self.kinds[subchannel] = self.chip.kind_of(values[0])
                self.log.append(('written', self.kinds.get(subchannel, 0), method, repeated, tuple(values)))
            self.written = end & 0xfffffff

    def member(self, name):
        """A member of the device."""
        return self.side.memory.read32(DEVICE + MEMBERS[name])
