"""Runs of the USB library: memory units, small disks in the sockets of a gamepad, which the kernel asks to read and write."""
import os
import random
import re
import struct

import build
import status
from kernel_records import DEVICE_EXTENSION, IRP_STATUS, STATE
from runs import plain_bytes
from usb_console import MEMORY_UNIT, PAD, SECOND, changes, open_pad, port_of, run, start
from usb_devices import BLOCK, TOGETHER, Gamepad, MemoryUnit, gamepad_with_sockets

READ, WRITE = 2, 3                                     # what a disk is asked
GEOMETRY, PARTITION, VERIFY = 0x70000, 0x74004, 0x70014      # the public numbers of such questions: IOCTL_DISK_..
SECTOR = 0x1000                                        # bytes: what the kernel reads and writes
with open(os.path.join(build.ROOT, 'include', 'xpp_lib.h'), encoding='utf-8') as header:
    CORRUPT_MARK = re.search(r'#define k_corrupt_mark +"(\w+)"', header.read())[1].encode()          # begins a sector whose data was lost


def mounted(g, port=0, socket=0):
    """Mounts a memory unit. Returns its device object."""
    name = g.place(bytes(64))
    text = g.place(struct.pack('<HHI', 0, 60, name))
    g.expect('it cannot be mounted', g.call('memory_unit_mount', port, socket, text) == 0)
    return g.call('memory_unit_device', port, socket)


def unit(size=0x20000, seed=1):
    """A memory unit whose bytes are random but the same in each run. The first ones say that its file system is that of the console."""
    data = plain_bytes(random.Random(f'unit {seed}'), size)
    return MemoryUnit(b'FATX' + data[4:])


def ask_disk(g, code, device, size=0x40):
    out = g.place(bytes(size))
    return g.disk('IoSynchronousDeviceIoControlRequest', code, device, 0, 0, out, size, 0, 0), out


def read_disk(g, device, place, size, buffer=None):
    buffer = buffer or g.place(b'\xee' * size, align=SECTOR // 4)
    return g.disk('IoSynchronousFsdRequest', READ, device, buffer, size, g.place([place, 0])), buffer


def write_disk(g, device, place, data):
    buffer = g.place(data, align=SECTOR // 2)
    return g.disk('IoSynchronousFsdRequest', WRITE, device, buffer, len(data), g.place([place, 0]))


@run
def memory_unit(g):
    """A memory unit in a gamepad: mounted, asked how large it is, read, written in whole blocks and in parts of some."""
    disk = unit()
    kept = bytearray(disk.data)
    g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), disk))
    start(g)
    g.wait(1200)
    g.expect('it was not found', changes(g, MEMORY_UNIT) == (1, 0))
    out = g.place(bytes(16))
    g.expect('the first bytes', g.call('memory_unit_read_header', 0, 0, out, 0, 16) == 0 and g.memory.read(out, 16) == kept[:16])
    device = mounted(g)
    g.expect('the size is not known yet', read_disk(g, device, 0, SECTOR)[0] == status.INVALID_PARAMETER)
    result, out = ask_disk(g, GEOMETRY, device)
    # One track per cylinder, one erase block per track. FixedMedia is 12.
    geometry = (len(kept) // TOGETHER, 0, 12, 1, TOGETHER // SECTOR, SECTOR)
    g.expect('wrong disk geometry', result == 0 and g.memory.words(out, 6) == geometry)
    result, out = ask_disk(g, PARTITION, device)
    g.expect('its size', result == 0 and g.memory.read32(out + 8) == len(kept))
    # A partial write allows 80 ms for status even right after a capacity query, which allows 100 ms.
    unit_address = g.memory.read32(device + DEVICE_EXTENSION)
    timeout = unit_address + 0x28 + 0xc  # s_unit.transfer.timeout_10ms
    g.expect('wrong capacity timeout', g.memory.read16(timeout) == 10)
    g.expect('partial write failed', write_disk(g, device, SECTOR, kept[SECTOR:2 * SECTOR]) == 0)
    g.expect('wrong write timeout', g.memory.read16(timeout) == 8)
    r = random.Random('blocks')
    for place, count in ((0, 1), (3, 5), (8, 4), (31, 1), (0, 32)):
        result, buffer = read_disk(g, device, place * SECTOR, count * SECTOR)
        g.expect('it reads something else', result == 0 and g.memory.read(buffer, count * SECTOR) == kept[place * SECTOR:][:count * SECTOR])
    # whole ones; from the middle of one; to the middle of one; both; inside of one
    for place, count in ((4, 4), (4, 8), (6, 6), (8, 5), (1, 14), (17, 2), (2, 1), (12, 1), (15, 1)):
        data = plain_bytes(r, count * SECTOR)
        g.expect('it cannot be written', write_disk(g, device, place * SECTOR, data) == 0)
        kept[place * SECTOR:(place + count) * SECTOR] = data
        g.expect('something else was written', disk.data == kept)
    # Check the start and length separately. An empty read can start just past the last sector.
    for place, size in ((1, SECTOR), (0, SECTOR - 1), (len(kept) - SECTOR, 2 * SECTOR)):
        g.expect(f'accepted {size} bytes at {place}', read_disk(g, device, place, size)[0] == status.INVALID_PARAMETER)
    for place in (0, len(kept)):
        g.expect(f'empty read at {place} failed', read_disk(g, device, place, 0)[0] == 0)
    result = g.disk('IoSynchronousDeviceIoControlRequest', VERIFY, device, g.place([0, 0, 0x10000, 0]), 16, 0, 0, 0, 0)
    g.expect('cannot verify the first 64 KB', result == 0)
    g.expect('wrong status for an unknown request', ask_disk(g, 0x12345, device)[0] == status.INVALID_DEVICE_REQUEST)
    g.call('memory_unit_unmount', 0, 0)
    # The offset counts bytes from the start of the header. A read can end at its last byte.
    for offset in (0x100, SECTOR - 16):
        result = g.call('memory_unit_read_header', 0, 0, out, offset, 16)
        g.expect(f'wrong header at {offset}', result == 0 and g.memory.read(out, 16) == kept[offset:offset + 16])
    g.expect('there is none', g.call('memory_unit_read_header', 1, 1, out, 0, 16) != 0)


@run
def memory_units_with_faults(g):
    """A memory unit that does not do what it should: a command fails, an endpoint halts, it says nothing for a while, it is slow, or its answer belongs to
    another command. And blocks whose old contents cannot be read when only a part of them is written."""
    disk = unit()
    g.hardware.plug(port_of(1), gamepad_with_sockets(Gamepad(), None, disk))
    start(g)
    g.wait(1200)
    g.expect('it was not found', changes(g, MEMORY_UNIT) == (1 << 1 + SECOND, 0))
    device = mounted(g, 1, 1)
    disk.failures = ['data']
    result, _ = ask_disk(g, GEOMETRY, device)
    g.expect('it was not asked again', result == 0)
    for failures, good in ((['data'], True), (['command', 'halt'], True), (['silence'], True), (['data'] * 3, False), (['halt', '', 'data'], True),
                           (['late'], True), (['late'] * 3, False)):
        disk.failures = list(failures)
        result, _ = read_disk(g, device, 0x8000, 2 * SECTOR)
        g.expect(f'{failures}: {result:x}', (result == 0) == good)
    disk.failures = []
    disk.patience = 5
    g.expect('it is slow', read_disk(g, device, 0, SECTOR)[0] == 0 and write_disk(g, device, 0, bytes(TOGETHER)) == 0)
    disk.patience = 0
    # the part in front of the new data cannot be read: it is marked, and a later read fails
    for place in (0x5000, 0x9000, 0xa000):
        disk.failures = ['data'] * 3
        g.expect('it is not written', write_disk(g, device, place, b'\x11' * SECTOR) == 0)
        disk.failures = []
        g.expect('the lost part', read_disk(g, device, place & ~0x3fff, SECTOR)[0] == status.DATA_ERROR)
        g.expect('the new part', read_disk(g, device, place, SECTOR)[0] == 0)
    disk.failures = ['command'] * 3
    g.expect('it is written', write_disk(g, device, 0x5000, b'\x22' * SECTOR) != 0)
    disk.failures = []
    g.wait(500)
    g.call('memory_unit_unmount', 1, 1)


@run
def the_smallest_memory_units(g):
    """Memory units of a few blocks. The driver only counts whole groups of 32, 16 KB: from a smaller one nobody gets even the first bytes."""
    start(g)
    good = []
    for blocks in (1, 8, 31, 32, 33, 64):
        g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), unit(blocks * BLOCK)))
        g.wait(1200)
        good.append(g.call('memory_unit_read_header', 0, 0, g.place(bytes(16)), 0, 16) == 0)
        g.hardware.plug(port_of(0), None)
        g.wait(100)
    g.expect(f'they are {good}', good == [False] * 3 + [True] * 3)


@run
def more_memory_units_than_wanted(g):
    """The game wants five memory units, and the library has room for one more to be mounted, but not what the chip needs for it: it has counted too little (as
    in the original, see c_needs::add_need), and the game plays with all four gamepads. So the sixth one is refused, until another one is given back."""
    for slot in range(4):
        g.hardware.plug(port_of(slot), gamepad_with_sockets(Gamepad(), unit(seed=2 * slot), unit(seed=2 * slot + 1)))
    start(g, **{PAD: 4, MEMORY_UNIT: 5})
    g.wait(3000)
    for slot in range(4):
        open_pad(g, slot)
    text = g.place(struct.pack('<HHI', 0, 60, g.place(bytes(64))))
    places = [(port, socket) for port in range(4) for socket in range(2)]
    g.expect('five cannot be mounted', not any(g.call('memory_unit_mount', *place, text) for place in places[:5]))
    g.expect('the sixth one is there', g.call('memory_unit_mount', *places[5], text) != 0)
    g.call('memory_unit_unmount', *places[0])
    g.expect('there is still no room', g.call('memory_unit_mount', *places[5], text) == 0)
    for place in places[1:6]:
        g.call('memory_unit_unmount', *place)


@run(protection=2)
def memory_unit_reads_into_protected_memory(g):
    """A read that has to change the caller's memory although that is protected: a sector that was lost."""
    disk = unit()
    disk.data[SECTOR:SECTOR + len(CORRUPT_MARK) + 2] = CORRUPT_MARK + bytes(2)
    g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), disk))
    start(g)
    g.wait(1200)
    device = mounted(g)
    ask_disk(g, GEOMETRY, device)
    g.expect('it was not lost', read_disk(g, device, 0, 3 * SECTOR)[0] == status.DATA_ERROR)


@run
def two_memory_units_at_once(g):
    """Two threads of the kernel write to two memory units at the same time, parts of blocks, for which the library has only one place in memory."""
    disks = [unit(seed=1), unit(seed=2)]
    g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), *disks))
    start(g)
    g.wait(1500)
    g.expect('not both were found', changes(g, MEMORY_UNIT) == (1 | 1 << SECOND, 0))
    devices = [mounted(g, 0, 0), mounted(g, 0, 1)]
    for device in devices:
        ask_disk(g, GEOMETRY, device)
    out, used_by_the_title = g.place(bytes(16)), g.variable('g_mounted_units')      # a bit for each socket: XMountMU sets it
    g.memory.write32(used_by_the_title, 3)
    for which in range(2):
        g.expect('the first bytes', g.call('memory_unit_read_header', 0, which, out, 0, 16) == 0 and g.memory.read(out, 16) == disks[which].data[:16])
    g.memory.write32(used_by_the_title, 0)
    r = random.Random('two')
    kept = [bytearray(disk.data) for disk in disks]
    for turn in range(6):
        waiting = []
        for which, device in enumerate(devices):
            for _ in range(r.choice((1, 2))):          # the second one waits in the queue of its device
                place, count = r.randrange(24), r.randrange(1, 7)
                data = plain_bytes(r, count * SECTOR)
                kept[which][place * SECTOR:(place + count) * SECTOR] = data
                waiting.append(g.kernel.request(WRITE, device, g.place(data), struct.pack('<IIII', len(data), 0, place * SECTOR, 0)))
        g.wait(400)
        for irp, event in waiting:
            g.expect('it is not done', g.memory.read32(event + STATE) == 1 and g.memory.read32(irp + IRP_STATUS) == 0)
            g.kernel.free(irp)
        g.expect('something else was written', [disk.data for disk in disks] == kept)
    for which in range(2):
        g.call('memory_unit_unmount', 0, which)


@run
def memory_unit_pulled_out(g):
    """A memory unit is taken out while it writes, while it only is mounted, and while it is not even that. And the console is about to restart."""
    disk = unit()
    hub = gamepad_with_sockets(Gamepad(), disk)
    g.hardware.plug(port_of(0), hub)
    start(g)
    g.wait(1200)
    for time in (1, 2, 4, 7, 11, 0):
        g.expect('it was not found', changes(g, MEMORY_UNIT)[0] == 1)
        device = mounted(g)
        if time:
            ask_disk(g, GEOMETRY, device)
            data = g.place(bytes(8 * SECTOR))
            irp, event = g.kernel.request(WRITE, device, data, struct.pack('<IIII', 8 * SECTOR, 0, 2 * SECTOR, 0))
            g.wait(time)
        hub.plug(1, None)
        g.wait(500)
        if time:
            g.expect('it goes on', g.memory.read32(event + STATE) == 1 and g.memory.read32(irp + IRP_STATUS) == status.DEVICE_NOT_CONNECTED)
            g.kernel.free(irp)
        g.expect('it reads', read_disk(g, device, 0, SECTOR)[0] == status.DEVICE_NOT_CONNECTED)
        g.call('memory_unit_unmount', 0, 0)
        g.expect('it can be mounted', g.call('memory_unit_mount', 0, 0, g.place([60 << 16, g.place(bytes(64))])) == status.DEVICE_NOT_CONNECTED)
        hub.plug(1, disk)
        g.wait(700)
    hub.plug(1, None)
    g.wait(300)
    hub.plug(1, disk)
    g.wait(700)
    device = mounted(g)
    ask_disk(g, GEOMETRY, device)
    g.kernel.shuts_down = True
    g.expect('it still writes', write_disk(g, device, 0, bytes(SECTOR)) != 0)
    for record in list(g.kernel.shutdown):
        g.console.invoke(g.memory.read32(record), record)
    g.wait(5)
