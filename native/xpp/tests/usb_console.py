"""The console for the runs of the USB library: the made-up USB chip, and what the library calls of others: of the base library, of the sound library and of
the game."""
import re
import struct

from beside import AT, MEMORY_OF_THE_GAME, VARIABLES, addresses
from console_memory import GAME, HEAP, PHYSICAL
from runs import Console, Runs, runs_into
from system_kernel import BYTE, SystemKernel
from usb_chip import BULK_HEAD, CONTROL_HEAD, REGISTERS, SHARED, UsbChip
from usb_devices import GAMEPAD_KIND, HEADSET_CLASS

# Numbers of which each program can have others. The original gets the same as native/xpp/variables.cpp has: the name of a variable -> pairs of a place in it and
# the bytes there
OUR_CHOICE = {
    'g_start_page_left': [(0, struct.pack('<I', 0xf00))],
    'g_input_need': [(0, bytes([0, 0, 0, 1, 0, 2, 14, 0, 0, 0]))], 'g_memory_unit_need': [(0, bytes([2, 0, 0, 1, 2, 0, 0, 48, 0, 0]))],
    'g_communicator_need': [(0, bytes([1, 0, 2, 1, 0, 0, 0, 0, 2, 4]))],
    'g_gamepad_input_type': [(0, bytes([GAMEPAD_KIND]))], 'g_gamepad_polling': [(1, bytes([4]))],
    'g_headset_driver': [(1, bytes([HEADSET_CLASS]))], 'g_headset_driver_2': [(1, bytes([HEADSET_CLASS + 1]))]}
# the lists of drivers and of kinds of input devices; a 0 stands for none
OUR_LISTS = {
    'g_drivers_begin': ('g_input_driver', 'g_hid_driver', 'g_memory_unit_usb_driver', 'g_headset_driver', 'g_headset_driver_2', 'g_hub_driver'),
    'g_input_types_begin': ('g_gamepad_input_type', 0)}


class UsbKernel(SystemKernel):
    """The kernel, and what else the USB library calls."""
    also = 'sound_packet_begin', 'sound_packet_finish', 'usb_has_allocated'
    stack_record, extension_record = 's_io_stack', 's_unit'
    last_error = 0

    # ---- memory

    def usb_has_allocated(self, address, size, tag):
        """Only with 64 bits: the library has got memory from its own usb_allocate_at_start. Says what it puts there, by the four letters of the tag."""
        records, owner = self.memory.by_name, tag.to_bytes(4, 'little')
        if owner == b'XID_':                           # the types of input devices, records for open devices, and those for the devices that are put in
            devices = self.memory.read16(self.console.side.variables['g_input_device_count'][0])
            inputs, types = divmod(size - devices * records['s_input_device'][2], records['s_input'][2])
            parts = (None, types), ('s_input', inputs), ('s_input_device', devices)
        elif owner == b'USBD' and size == records['s_controller'][2] + records['s_host'][2]:
            parts = ('s_controller', 1), ('s_host', 1)
        else:
            record = {b'USBD': 'c_node', b'USBH': 's_hub', b'MU__': 's_unit_socket'}[owner]
            parts = (record, size // records[record][2]),
        self.memory.holds_parts(address, parts)

    def IoCreateDevice(self, driver, extension_size, name, kind, exclusive: BYTE, device):
        """The same as for all libraries. This one has its s_unit behind the device object."""
        return super().IoCreateDevice(driver, self.memory.size_of('s_unit', extension_size), name, kind, exclusive, device)

    # ---- the base library

    def SetLastError(self, error):
        """Keeps an error for GetLastError of this thread."""
        self.last_error = error

    def XAutoPowerDownResetTimer(self):
        """Somebody plays: the console does not switch itself off for the next six hours."""

    # ---- the sound library

    def sound_packet_begin(self, packet):
        """A packet of sound is under way: its status becomes E_PENDING, if somebody wants to know it."""
        status = struct.unpack('<6I', self.console.side.read(packet, 24))[3]
        if status:
            self.memory.write32(status, E_PENDING)

    def sound_packet_finish(self, packet, done, callback, context, status):
        """A packet of sound is done: tells the game how much of it, and how that has ended, by its function or an event."""
        _, _, completed, result, own_context, _ = struct.unpack('<6I', self.console.side.read(packet, 24))
        if completed:
            self.memory.write32(completed, done)
        if result:
            self.memory.write32(result, status)
        if callback:
            self.console.invoke(callback, context, own_context, status)


class UsbConsole(Console):
    kernel, hardware = UsbKernel, UsbChip
    others = {name: AT[name] for name in ('SetLastError', 'XAutoPowerDownResetTimer', 'sound_packet_begin', 'sound_packet_finish')}
    others.update(MEMORY_OF_THE_GAME)
    callbacks = {1: 3, 2: 3}                           # what a microphone or a headphone calls for a packet that is done
    addresses = {f'c_communicator::{name}': address for name, address in addresses(only='xpp').items()}
    first = 0x40a04a, 0x41130f, 0x41133f               # these fill the driver object of the memory units, the microphones and the headphones
    without_result = 'XInitDevices', 'XInputClose', 'memory_unit_unmount'
    quiet = 'usb_has_allocated',

    def prepare(self):
        """Gives the original our choice, and makes the lock for the memory units, as a program has to."""
        self.kernel.RtlInitializeCriticalSection(VARIABLES['g_mount_lock'])
        if self.is_original:
            for name, places in OUR_CHOICE.items():
                for place, value in places:
                    self.side.memory.write(VARIABLES[name] + place, value)
            for name, entries in OUR_LISTS.items():
                self.side.memory.write(VARIABLES[name], struct.pack(f'<{len(entries)}I', *(VARIABLES.get(entry, 0) for entry in entries)))
        if self.side.is_whole:
            self.log.append(WITH_64_BITS)
            self.side.memory.lengthen('s_feedback', 0x40)       # as many bytes as a device takes: none has a longer report

    def records_for(self, name, values):
        """The packets of a voice stream, or the streams."""
        return ('s_voice_stream[]', 's_packet_entry[]') if name == 'ExAllocatePoolWithTag' and values[1] == int.from_bytes(b'hawk', 'little') else ()


# ---- how the builds with 64 bits are compared

WITH_64_BITS = 'note', 'addresses have 64 bits'        # the first entry of the list of such a build
OF_THE_LIBRARY = 0x4c494252                            # stands for each address in memory that the library has for itself
REQUEST = 0x10, 0x40                                   # from here up to there the library keeps its s_request in an s_feedback of the game
# functions of the kernel that ask for memory, lock it or say where it lies for a chip. The records are longer, and a buffer in one begins at another place in
# its page: so how much memory it is, and how many pages, differs
ABOUT_MEMORY = 'ExAllocatePoolWithTag', 'MmAllocateContiguousMemory', 'MmLockUnlockBufferPages', 'MmLockUnlockPhysicalPage', 'MmGetPhysicalAddress'
SIZES = {'IoCreateDevice': 1}                          # the number of the argument that says how long a record is
COMMAND, ITS_STATUS = b'USBC'.hex(' '), b'USBS'.hex(' ')      # with these letters begins a command for a memory unit, and the answer
TAG = re.compile(f'(: (?:{COMMAND}|{ITS_STATUS}))((?: [0-9a-f]{{2}}){{4}})')      # then follows a number that the library chooses


def as_seen_from_outside(log, sizes):
    """Filter both logs for a 64-bit comparison. Larger records change allocations and the number of descriptors per page.
    Skip the kernel calls in ABOUT_MEMORY and the size arguments in sizes. Replace internal addresses with a common marker."""
    def value(number):
        return OF_THE_LIBRARY if isinstance(number, int) and (HEAP[0] <= number < GAME or PHYSICAL[0] <= number < sum(PHYSICAL)) else number
    orders = set()                                     # every feedback record passed to XInputSetState so far
    for entry in log:
        kind, *rest = entry
        # Compare only game memory. Skip the driver's request in each feedback record, even after the request ends.
        if kind == 'memory' and GAME <= rest[0] < PHYSICAL[0]:
            for at in range(0, len(rest[1]), 4):
                if not any(REQUEST[0] <= rest[0] + at - record < REQUEST[1] for record in orders):
                    yield kind, rest[0] + at, value(int.from_bytes(rest[1][at:at + 4], 'little')).to_bytes(4, 'little')
        elif kind == 'kernel':
            name, values = rest
            if name in sizes:
                values = values[:sizes[name]] + values[sizes[name] + 1:]
            if name not in ABOUT_MEMORY:
                yield kind, name, tuple(map(value, values))
        elif kind == 'call':
            if rest[0] == 'XInputSetState':
                orders.add(rest[1][1])
            yield kind, rest[0], tuple(map(value, rest[1]))
        elif kind == 'result':
            yield kind, value(rest[0])
        elif kind == 'register' and rest[0] - REGISTERS in (SHARED, CONTROL_HEAD, BULK_HEAD):
            yield kind, rest[0], bool(rest[1])         # where the lists begin
        elif entry == WITH_64_BITS:
            pass
        elif kind == 'note':
            yield kind, TAG.sub(r'\1 ..', rest[0])
        elif kind != 'memory':
            yield entry


class UsbRuns(Runs):
    """The runs with the USB library in them. sizes: see as_seen_from_outside."""
    sizes = SIZES

    def compare(self, ours, theirs):
        if WITH_64_BITS in ours[:1] + theirs[:1]:      # a list is empty if the program has ended before the run began
            ours, theirs = (list(as_seen_from_outside(log, self.sizes)) for log in (ours, theirs))
        return super().compare(ours, theirs)


# ---- for the runs

RUNS = {}
run = runs_into(RUNS)                                  # its setup: see UsbChip and SystemKernel
# the kinds of devices, as the game names them
PAD, MEMORY_UNIT = 'XDEVICE_TYPE_GAMEPAD_TABLE', 'XDEVICE_TYPE_MEMORY_UNIT_TABLE'
MICROPHONE, HEADPHONE = 'XDEVICE_TYPE_VOICE_MICROPHONE_TABLE', 'XDEVICE_TYPE_VOICE_HEADPHONE_TABLE'
WIDE_MICROPHONE = 'g_wide_microphone_type'
NOT_CONNECTED, IN_PROGRESS, SHARING = 1167, 997, 32    # errors of Win32
SECOND = 16                                            # is added to a slot for the second socket of a gamepad
E_PENDING = 0x8000000a                                 # of a packet of sound: it is not done


def start(g, **wanted):
    """Starts USB, by default for all that the ports have room for: four gamepads, eight memory units, four headsets."""
    wanted = wanted or {PAD: 4, MEMORY_UNIT: 8, MICROPHONE: 4, HEADPHONE: 4}
    g.call('XInitDevices', len(wanted), g.place([value for name, count in wanted.items() for value in (g.variable(name), count)]))


def changes(g, kind=PAD):
    """What the game is told about a kind of device: (put in, taken out), a bit for each slot."""
    out = g.place([0, 0])
    g.call('XGetDeviceChanges', g.variable(kind), out, out + 4)
    return g.memory.words(out, 2)


def port_of(slot):
    """The port of the chip for a port of the console: the two pairs change places."""
    return slot ^ 2


def open_pad(g, slot=0, polling=0):
    handle = g.call('XInputOpen', g.variable(PAD), slot, 0, polling)
    g.expect('the gamepad cannot be opened', handle != 0)
    return handle


def state_of(g, handle, state=None):
    """What the game reads: (error, number of the report, the 18 bytes of the buttons and sticks)."""
    state = state or g.place([0] * 6)
    error = g.call('XInputGetState', handle, state)
    return error, g.memory.read32(state), g.memory.read(state + 4, 18)


def set_motors(g, handle, left, right, event=0):
    """The game sets the speeds of the motors. Returns the address of the record, whose first dword tells the end."""
    record = g.place(struct.pack('<II', 0, event) + bytes(0x3a) + struct.pack('<HH', left, right) + bytes(8))
    result = g.call('XInputSetState', handle, record)
    return record, result
