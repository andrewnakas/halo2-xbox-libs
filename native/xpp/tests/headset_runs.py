"""Runs of the USB library: headsets, whose microphone and headphone take packets of sound."""
import random
import struct

from runs import plain_bytes
from usb_console import E_PENDING, HEADPHONE, MICROPHONE, PAD, WIDE_MICROPHONE, changes, port_of, run, start
from usb_devices import Gamepad, Headset, gamepad_with_sockets


def voice_packets(g, count, size, fill=None):
    """Packets of sound for the library. Returns them as (record, data, address of the bytes done, address of the status)."""
    found = []
    for i in range(count):
        data = g.place(fill(i, size) if fill else b'\xaa' * size)
        done = g.place([0, 0xffffffff])
        found.append((g.place([data, size, done, done + 4, 0x1000 + i, 0]), data, done, done + 4))
    return found


def open_voice(g, kind, port, hertz=16000, count=4, function=None):
    """Opens one direction of a headset. Returns the object."""
    out = g.place([0])
    result = g.call('headset_open', g.variable(kind), port, count, g.place(struct.pack('<HHI', 1, 1, hertz)), function or 0, 0x77, out)
    g.expect(f'the headset cannot be opened: {result:x}', result == 0)
    device, info, status = g.memory.read32(out), g.place([7] * 4), g.place([7])
    # Ten whole millisecond frames of 16-bit samples. The microphone supplies data and the headphone takes it.
    size = 10 * (hertz // 1000) * 2
    expected = (5, size, 0, 0) if kind == HEADPHONE else (9, 0, size, 0)
    result = g.call('c_communicator::get_info', device, info)
    g.expect(f'wrong packet sizes at {hertz} Hz', result == 0 and g.memory.words(info, 4) == expected)
    result = g.call('c_communicator::get_status', device, status)
    g.expect('not ready for the first packet', result == 0 and g.memory.read32(status) == (1 if kind == HEADPHONE else 2))
    return device


@run(number=0xfac0)
def headset(g):
    """A headset in a gamepad: microphone and headphone at the same time, with packets of 20 milliseconds, one after the other and a few that wait. Meanwhile
    the 16 bits in which the chip counts its frames start over; after each pause the library has to say in which frame the next sound begins."""
    ear = Headset()
    g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), ear))
    start(g)
    g.wait(1200)
    g.expect('it was not found', changes(g, MICROPHONE) == (1, 0) and changes(g, HEADPHONE) == (1, 0))
    came = []
    microphone = open_voice(g, MICROPHONE, 0, function=g.function(1, lambda context, packet, status: came.append((packet, status))))
    headphone = open_voice(g, HEADPHONE, 0)
    spoken = b''
    for turn in range(4):
        hears = voice_packets(g, 3, 640)
        plays = voice_packets(g, 3, 640, lambda i, size: plain_bytes(random.Random(f'{turn} {i}'), size))
        for (record, *_), (other, data, *_) in zip(hears, plays):
            g.call('c_communicator::add_packet', microphone, 0, record)
            g.call('c_communicator::add_packet', headphone, other, 0)
            spoken += g.memory.read(data, 640)
        ready = g.place([0])
        g.call('c_communicator::get_status', microphone, ready)
        g.expect('no space for a fourth packet', g.memory.read32(ready) == 2)
        g.wait(75)
        for _, _, done, status in hears + plays:
            g.expect('a packet is not done', g.memory.words(done, 2) == (640, 0))
    g.expect('the game was not told', len(came) == 12)
    g.expect('it has heard something else', ear.heard == spoken)
    extra = voice_packets(g, 6, 640)
    for i, (record, _, done, _) in enumerate(extra):
        result = g.call('c_communicator::add_packet', headphone, record, 0)
        if i < 4:
            g.expect(f'packet {i} refused', result == 0)
        else:
            # ERROR_BUSY (170) in the return value and E_FAIL in the packet.
            g.expect('wrong reply for a full queue', result == 0x800700aa and g.memory.words(done, 2) == (0, 0x80004005))
    g.call('c_communicator::get_status', headphone, ready)
    g.expect('room in a full queue', g.memory.read32(ready) == 0)
    g.call('c_communicator::flush', headphone)
    g.call('c_communicator::end_after_packets', headphone)
    g.call('c_communicator::add_reference', headphone)
    g.call('c_communicator::release', headphone)
    g.call('c_communicator::release', headphone)       # with packets that wait
    g.call('c_communicator::release', microphone)


@run
def headset_rates(g):
    """All sample rates, with packets that do not end where a transfer ends: some frames are cut in two. And frames of the microphone that come short,
    empty or too long. The game wants more headphones than microphones."""
    r = random.Random('rates')
    ear = Headset()
    g.hardware.plug(port_of(2), ear)
    start(g, **{PAD: 1, MICROPHONE: 1, WIDE_MICROPHONE: 1, HEADPHONE: 3})
    g.wait(400)
    for hertz in (8000, 11025, 16000, 22050, 24000):
        microphone, headphone = open_voice(g, MICROPHONE, 2, hertz), open_voice(g, HEADPHONE, 2, hertz)
        size = hertz // 100 * 2 + 2 * r.randrange(1, 30)
        for turn in range(3):
            ear.lost = [r.choice(('', '', '', 'short', 'empty', 'long' if hertz % 1000 else '')) for _ in range(60)]
            for (record, *_), (other, *_) in zip(voice_packets(g, 4, size), voice_packets(g, 4, size, lambda i, size: plain_bytes(r, size))):
                g.call('c_communicator::add_packet', microphone, 0, record)
                g.call('c_communicator::add_packet', headphone, other, 0)
            g.wait(80)
        g.call('c_communicator::release', headphone)
        g.call('c_communicator::release', microphone)
    out = g.place([0])
    for hertz in (48000, 16000):                       # an ordinary one is no wide one
        g.call('headset_open', g.variable(WIDE_MICROPHONE), 2, 4, g.place(struct.pack('<HHI', 1, 1, hertz)), 0, 0, out)
    g.hardware.plug(port_of(2), None)
    g.wait(20)
    g.call('headset_open', g.variable(MICROPHONE), 2, 4, 0, 0, 0, out)
    g.hardware.plug(port_of(2), Headset(wide=True))
    g.wait(500)
    microphone = open_voice(g, WIDE_MICROPHONE, 2, 48000)
    for record, *_ in voice_packets(g, 3, 960):
        g.call('c_communicator::add_packet', microphone, 0, record)
    g.wait(50)
    g.call('c_communicator::release', microphone)


@run
def headset_pulled_out(g):
    """A headset is taken out while it is in use, and the game goes on with it for a while; and one that does not take its settings."""
    hub, ear = gamepad_with_sockets(Gamepad(), Headset()), Headset()
    g.hardware.plug(port_of(0), hub)
    start(g)
    g.wait(1200)
    for time in (1, 9, 30):
        g.expect('it was not found', changes(g, HEADPHONE)[0] == 1)
        headphone, microphone = open_voice(g, HEADPHONE, 0), open_voice(g, MICROPHONE, 0)
        packets = voice_packets(g, 4, 320)
        for record, *_ in packets[:2]:
            g.call('c_communicator::add_packet', headphone, record, 0)
        for record, *_ in packets[2:]:
            g.call('c_communicator::add_packet', microphone, 0, record)
        g.wait(time)
        hub.plug(1, None)
        g.wait(60)
        for _, _, _, status in packets:
            g.expect('a packet is lost', g.memory.read32(status) != E_PENDING)
        g.call('c_communicator::add_packet', headphone, packets[0][0], 0)
        g.call('c_communicator::get_status', headphone, g.place([0]))
        g.call('c_communicator::release', headphone)
        g.call('c_communicator::release', microphone)
        g.expect('it is gone', changes(g, HEADPHONE) == (0, 1))
        hub.plug(1, ear)
        g.wait(600)
    ear.refused.add((0x41, 3))
    out = g.place([0])
    # A refused rate leaves the headset free to negotiate a different rate on the next open.
    result = g.call('headset_open', g.variable(HEADPHONE), 0, 4, g.place(struct.pack('<HHI', 1, 1, 8000)), 0, 0, out)
    g.expect('a refused rate took a slot', result >> 31 and g.memory.read8(g.variable('g_headset_open_counts')) == 0)
    ear.refused.clear()
    headphone = open_voice(g, HEADPHONE, 0, 16000)
    g.call('c_communicator::release', headphone)


@run(samples=48.02, number=0x7000)
def the_two_clocks_drift(g):
    """The clock of the sound chip is a little fast: the driver changes the frame interval register. Meanwhile their count goes beyond 0x8000, which the
    chip tells the driver by an interrupt of its own."""
    ear = Headset()
    g.hardware.plug(port_of(0), ear)
    start(g)
    g.wait(400)
    headphone = open_voice(g, HEADPHONE, 0, 8000)
    before = g.hardware.registers[0x34]
    for _ in range(20):
        for record, *_ in voice_packets(g, 4, 1600):
            g.call('c_communicator::add_packet', headphone, record, 0)
        g.wait(400)
    g.expect('the length of a frame is still the same', g.hardware.registers[0x34] != before)
    g.call('c_communicator::release', headphone)
