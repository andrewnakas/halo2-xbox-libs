"""Runs of the USB library: gamepads that are plugged in, used and taken out, other devices, hubs, and how USB starts."""
import random
import struct

from kernel_records import STATE
from usb_console import (HEADPHONE, IN_PROGRESS, MEMORY_UNIT, MICROPHONE, NOT_CONNECTED, PAD, SECOND, SHARING, changes, open_pad, port_of, run,
                         set_motors, start, state_of)
from usb_devices import TOGETHER, Device, Gamepad, Headset, Hub, MemoryUnit, RefusedOrder, configuration, endpoint, gamepad_with_sockets, interface


@run
def one_pad(g):
    """A gamepad is there from the start: it is found and opened. The player presses the first button before the game reads the state."""
    pad = Gamepad()
    g.hardware.plug(port_of(0), pad)
    start(g)
    g.wait(300)
    g.expect('the game does not see the gamepad', changes(g) == (1, 0))
    handle = open_pad(g)
    g.wait(20)
    pad.press(b0=200)
    g.wait(20)
    error, number, data = state_of(g, handle)
    g.expect('the button is not pressed', error == 0 and number == 1 and data[2] == 200)
    # Only analog buttons below 32 are filtered. Reading the same report twice keeps its number.
    pad.press(digital=0x80, b0=31, b1=32, b2=33, b7=255, sticks=(-32768, 32767, -1, 1))
    g.wait(20)
    expected = bytes([0x80, 0, 0, 32, 33, 0, 0, 0, 0, 255]) + bytes.fromhex('00 80 ff 7f ff ff 01 00')
    for _ in range(2):
        g.expect('wrong button, stick or report number', state_of(g, handle) == (0, 2, expected))
    g.call('XInputClose', handle)


@run
def refused_first_report(g):
    """If GET_REPORT stalls, the pad opens with its type's initial state until the first poll succeeds."""
    pad = Gamepad()
    pad.refused.add((0xa1, 1))
    g.hardware.plug(port_of(0), pad)
    start(g)
    g.wait(300)
    initial = b'\x04\0\x7f' + bytes(15)
    # Give s_input_type::in a packed s_report with our own button presses.
    report = g.place(struct.pack('<BI', len(initial), g.place(initial)))
    g.memory.write32(g.variable('g_gamepad_input_type') + 8, report)
    handle = open_pad(g)
    g.expect('wrong fallback state', state_of(g, handle) == (0, 0, initial))
    pad.press(digital=8)
    g.wait(20)
    g.expect('first poll did not replace the fallback', state_of(g, handle) == (0, 1, b'\x08' + bytes(17)))
    # Clearing a halted interrupt endpoint restarts polling with DATA0.
    pad.errors = 1
    pad.press(digital=2)
    g.wait(50)
    g.expect('no report after the halt', state_of(g, handle) == (0, 2, b'\x02' + bytes(17)))
    g.call('XInputClose', handle)


@run
def hub_startup(g):
    """A hub that refuses SET_CONFIGURATION must never get a request for its hub descriptor."""
    hub = gamepad_with_sockets(Gamepad())
    hub.refused.add((0, 9))
    g.hardware.plug(port_of(0), hub)
    start(g)
    g.wait(900)
    notes = [entry[1] for entry in g.log if entry[0] == 'note']
    g.expect('no configuration request', any('use configuration 1' in text for text in notes))
    g.expect('requested a descriptor after refusal', not any('send descriptor of the hub' in text for text in notes))
    g.hardware.plug(port_of(0), None)
    g.wait(100)
    # Removing an empty hub cancels the wait for its first change report.
    g.hardware.plug(port_of(0), Hub())
    pending = g.variable('g_new_hub')
    for _ in range(60):
        g.wait(5)
        if g.memory.read32(pending):
            break
    g.expect('no new hub', g.memory.read32(pending) != 0)
    g.hardware.plug(port_of(0), None)
    g.wait(50)
    g.expect('still waiting for a removed hub', g.memory.read32(pending) == 0)


@run
def hub_removed(g):
    """Removing a hub disconnects all three children, including the second memory unit socket."""
    hub = gamepad_with_sockets(Gamepad(), Headset(), MemoryUnit(bytes(TOGETHER)))
    g.hardware.plug(port_of(2), hub)
    start(g)
    g.wait(1500)
    # Once the hub reports a change the driver no longer waits for its first report.
    g.expect('still waiting for the hub', g.memory.read32(g.variable('g_new_hub')) == 0)
    devices = [(PAD, 4), (MICROPHONE, 4), (HEADPHONE, 4), (MEMORY_UNIT, 4 << SECOND)]
    for kind, mask in devices:
        g.expect(f'missing {kind}', changes(g, kind) == (mask, 0))
    g.hardware.plug(port_of(2), None)
    g.wait(60)
    for kind, mask in devices:
        g.expect(f'still connected to {kind}', changes(g, kind) == (0, mask))


@run
def pads_come_and_go(g):
    """All four ports: two gamepads from the start, two that come at the same moment later, one that is exchanged for another."""
    pads = [gamepad_with_sockets(Gamepad()) for _ in range(5)]
    g.hardware.plug(port_of(0), pads[0])
    g.hardware.plug(port_of(3), pads[1])
    start(g)
    g.wait(900)
    g.expect('two gamepads', changes(g) == (0b1001, 0))
    g.hardware.plug(port_of(1), pads[2])
    g.hardware.plug(port_of(2), pads[3])
    g.wait(30)
    g.expect('too early', changes(g) == (0, 0))
    g.wait(1000)
    g.expect('two more', changes(g) == (0b0110, 0))
    handles = [open_pad(g, slot) for slot in range(4)]
    for slot, pad in enumerate((pads[0], pads[2], pads[3], pads[1])):
        pad.ports[0].press(digital=1 << slot, sticks=(slot * 1000, -5, 0, 32767))
    g.wait(12)
    for slot, handle in enumerate(handles):
        g.expect(f'gamepad {slot}', state_of(g, handle)[2][0] == 1 << slot)
    g.hardware.plug(port_of(1), None)
    g.wait(2)
    g.expect('it is gone', state_of(g, handles[1])[0] == NOT_CONNECTED)
    g.hardware.plug(port_of(1), pads[4])
    g.wait(900)
    g.expect('it was exchanged', changes(g) == (0b0010, 0b0010))
    previous = g.place([0, 0])
    g.call('input_get_devices', g.variable(PAD), previous, previous + 4)
    g.call('XInputClose', handles[1])
    again = open_pad(g, 1)
    pads[4].ports[0].press(b7=255)
    g.wait(20)
    g.expect('the new one', state_of(g, again)[2][9] == 255)
    for handle in (again, handles[0], handles[2], handles[3]):
        g.call('XInputClose', handle)


@run
def many_reports(g):
    """A player at work: heavy and light changes, one or several between two looks of the game, and buttons that are hardly touched."""
    r = random.Random('reports')
    pads = [Gamepad(), Gamepad()]
    g.hardware.plug(port_of(0), pads[0])
    g.hardware.plug(port_of(1), pads[1])
    start(g)
    g.wait(400)
    changes(g)
    handles = [open_pad(g, 0), open_pad(g, 1, g.place(bytes([1, 4, 0, 0])))]      # the second one is asked every 4 ms
    states = [g.place([0] * 6), g.place([0] * 6)]
    for turn in range(150):
        for pad in pads:
            for _ in range(r.choice((0, 0, 1, 1, 1, 3))):
                kind = r.randrange(4)
                if kind == 0:                          # a stick trembles
                    pad.press(sticks=[value + r.randrange(-3, 4) for value in (0, 0, 0, 0)])
                elif kind == 1:                        # a button is hardly touched, or left
                    pad.press(**{f'b{r.randrange(8)}': r.randrange(0x40)})
                elif kind == 2:
                    pad.press(digital=r.getrandbits(8))
                else:
                    pad.press(digital=r.getrandbits(8), sticks=[r.randrange(-32768, 32768) for _ in range(4)],
                              **{f'b{i}': r.choice((0, 255, r.randrange(256))) for i in range(8)})
        g.wait(16)
        for handle, state in zip(handles, states):
            state_of(g, handle, state)


@run
def motors(g):
    """The motors: one order after the other, with and without an event, and one that the gamepad does not answer in time to a game that looks each picture."""
    pad = Gamepad()
    g.hardware.plug(port_of(2), pad)
    start(g)
    g.wait(300)
    changes(g)
    handle = open_pad(g, 2)
    record, result = set_motors(g, handle, 0x4000, 0xffff)
    g.expect('it takes no time', result == IN_PROGRESS)
    g.wait(5)
    g.expect('the motors do not run', g.memory.read32(record) == 0 and pad.motors == (0x4000, 0xffff))
    event, thing = g.kernel.new_event()
    record, _ = set_motors(g, handle, 1, 2, event)
    g.wait(5)
    g.expect('the event is not signaled', g.memory.read32(thing + STATE) == 1 and pad.motors == (1, 2))
    for speed in range(0, 0xffff, 0x3333):             # one does not wait for the other
        set_motors(g, handle, speed, 0xffff - speed)
    g.wait(8)
    set_motors(g, handle, 0, 0, 0x777)                 # a handle of nothing
    g.wait(5)
    pad.refused.add((0x21, 9))
    record, _ = set_motors(g, handle, 5, 5)
    g.wait(5)
    g.expect('an error', g.memory.read32(record) not in (0, IN_PROGRESS))
    pad.refused.clear()
    record, _ = set_motors(g, handle, 7, 7)
    g.hardware.plug(port_of(2), None)                  # and it is gone
    g.wait(5)
    g.expect('it is gone', g.memory.read32(record) not in (0, IN_PROGRESS))
    record, result = set_motors(g, handle, 7, 7)
    g.expect('it is still gone', result == NOT_CONNECTED)
    g.call('XInputClose', handle)


@run
def motors_by_an_endpoint_of_their_own(g):
    """The game asks for an endpoint of its own for the motors, and one order halts that."""
    pad = Gamepad()
    g.hardware.plug(port_of(0), pad)
    start(g)
    g.wait(300)
    handle = open_pad(g, 0, g.place(bytes([3, 8, 4, 0])))
    set_motors(g, handle, 100, 200)
    g.wait(20)
    g.expect('the motors do not run', pad.motors == (100, 200))
    pad.halted.add(2)
    record, _ = set_motors(g, handle, 300, 400)
    g.wait(20)
    g.expect('no error', g.memory.read32(record) not in (0, IN_PROGRESS))
    set_motors(g, handle, 500, 600)
    g.wait(20)
    g.expect('it does not go on', pad.motors == (500, 600))
    pad.press(b3=99)
    g.wait(20)
    g.expect('the reports do not go on', state_of(g, handle)[2][5] == 99)
    g.call('XInputClose', handle)
    handle = open_pad(g)                               # DATA0 or DATA1: the library remembers which one is next
    pad.press(b3=98)
    g.wait(20)
    g.expect('it is opened again', state_of(g, handle)[2][5] == 98)


@run
def pulled_out_at_any_moment(g):
    """A gamepad is taken out while it is found: after each number of milliseconds, in the middle of an order, too. Another one that waits for its turn is
    not harmed, and none is left behind."""
    start(g)
    for time in [*range(1, 40, 6), *range(98, 160, 3), 200]:
        g.hardware.plug(port_of(0), Gamepad())
        g.wait(time)
        g.hardware.plug(port_of(0), None)
        g.wait(40)
        g.expect('it is still there', changes(g)[1] == 0)
    first, second = gamepad_with_sockets(Gamepad()), Gamepad()
    g.hardware.plug(port_of(0), first)
    g.wait(3)
    g.hardware.plug(port_of(1), second)
    g.hardware.plug(port_of(2), Gamepad())
    g.wait(130)
    g.hardware.plug(port_of(2), None)                  # it has not had its turn
    g.hardware.plug(port_of(0), None)
    g.wait(400)
    g.expect('the second one', changes(g) == (0b0010, 0))


@run
def an_order_is_refused(g):
    """A gamepad with a memory unit and a headset in its sockets is plugged in again and again. Each time these devices or their hub refuse a later one of the
    orders that they get. Afterwards a good gamepad is still found."""
    start(g)
    for count in range(40):
        devices = Gamepad(), MemoryUnit(bytes(0x4000)), Headset()
        hub = gamepad_with_sockets(*devices)
        bad = RefusedOrder(count, hub, *devices)
        g.hardware.plug(port_of(0), hub)
        g.wait(700)
        g.expect(f'order {count + 1} did not come', bad.count < 0)
        for _ in range(2):
            for kind in PAD, MEMORY_UNIT, MICROPHONE, HEADPHONE:
                changes(g, kind)
            if g.hardware.devices[port_of(0)]:
                g.hardware.plug(port_of(0), None)
                g.wait(40)
    g.hardware.plug(port_of(0), Gamepad())
    g.wait(400)
    g.expect('no other gamepad is found', changes(g) == (1, 0))


@run
def pulled_out_with_a_report(g):
    """A gamepad in use is taken out: while a report moves, while the game closes it, while it is asked for its first report, and while another thread waits."""
    pad = Gamepad()
    start(g)
    for moment in range(4):
        g.hardware.plug(port_of(0), gamepad_with_sockets(pad))
        g.wait(700)
        g.expect('it is there', changes(g)[0] == 1)
        if moment == 2:                                # it no longer answers when the game opens it
            pad.silent = True
            g.call('XInputOpen', g.variable(PAD), 0, 0, 0)
            pad.silent = False
            g.hardware.plug(port_of(0), None)
            g.wait(200)
            changes(g)
            continue
        handle = open_pad(g)
        for i in range(moment + 1):
            pad.press(b1=100 + i)
        g.wait(7 + moment)
        g.hardware.plug(port_of(0), None)
        if moment != 1:
            g.wait(1)
            g.expect('the game is not told', state_of(g, handle)[0] == NOT_CONNECTED or moment == 3)
        g.call('XInputClose', handle)
        g.wait(3)
        g.expect('it is gone', changes(g) == (0, 1))


@run
def what_the_game_asks_wrongly(g):
    """A slot without a gamepad, a gamepad that is open already, more gamepads than wanted; and what a gamepad says of its buttons."""
    pads = [Gamepad(), Gamepad()]
    g.hardware.plug(port_of(0), pads[0])
    start(g, **{PAD: 1})
    g.wait(300)
    g.expect('nothing is there', g.call('XInputOpen', g.variable(PAD), 1, 0, 0) == 0 and g.kernel.last_error == NOT_CONNECTED)
    handle = open_pad(g)
    g.expect('it is open already', g.call('XInputOpen', g.variable(PAD), 0, 0, 0) == 0 and g.kernel.last_error == SHARING)
    g.expect('it is in the second socket of itself', g.call('XInputOpen', g.variable(PAD), 0, 1, 0) == 0 and g.kernel.last_error == NOT_CONNECTED)
    g.hardware.plug(port_of(1), pads[1])
    g.wait(300)
    g.expect('only one was wanted', g.call('XInputOpen', g.variable(PAD), 1, 0, 0) == 0)
    g.expect('no such kind', g.call('XInputOpen', g.variable(MEMORY_UNIT), 0, 0, 0) == 0)
    out = g.place(bytes(0x20))
    g.expect('its buttons', g.call('XInputGetCapabilities', handle, out) == 0 and g.memory.read(out + 3, 4) == b'\xff' * 4)
    pads[0].refused.add((0xc1, 1))
    g.expect('it does not say', g.call('XInputGetCapabilities', handle, out) != 0)
    pads[0].refused.clear()
    pads[0].silent = True
    g.expect('it says nothing', g.call('XInputGetCapabilities', handle, out) != 0)
    g.hardware.plug(port_of(0), None)
    g.wait(100)
    g.expect('it says something from far away', g.call('XInputGetCapabilities', handle, out) == NOT_CONNECTED)
    g.call('XInputClose', handle)


@run
def other_devices(g):
    """What the game has no use for: a keyboard, a mouse, a hub behind a hub, something without a driver, a device that refuses or says nothing. After them
    a gamepad is still found."""
    class Other(Device):
        def __init__(self, name, *parts, slow=False, refuses=()):
            self.name, self.slow, self.configuration = name, slow, configuration(*parts)
            super().__init__()
            self.refused.update(refuses)

        def orders(self, kind, order, value, index, length):
            return b'' if (kind, order) in ((0x21, 11), (0x21, 10)) else super().orders(kind, order, value, index, length)
    start(g, **{PAD: 4})
    silent = Gamepad()
    silent.silent = True
    for device, time in ((Other('a keyboard', interface(0, 1, 3, 1, 1), endpoint(0x81, 3, 8, 10), slow=True), 900),
                         (Other('a mouse', interface(0, 1, 3, 1, 2), endpoint(0x81, 3, 4, 10), slow=True), 900),
                         (Other('a printer', interface(0, 1, 7), endpoint(0x02, 2, 64)), 900),
                         (Hub(Hub(Gamepad())), 1600),
                         (Other('a device that takes no address', interface(0, 0, 7), refuses=[(0, 5)]), 1800),
                         (Other('a device that hides its configuration', interface(0, 0, 7), refuses=[(0x80, 6)]), 1200),
                         (silent, 2500), (gamepad_with_sockets(Gamepad()), 700)):
        g.hardware.plug(port_of(3), device)
        g.wait(time)
        found = changes(g)
        g.hardware.plug(port_of(3), None)
        g.wait(30)
        changes(g)
    g.expect('the last one is a gamepad', found == (0b1000, 0))


@run(asleep=True)
def hubs_with_faults(g):
    """A chip that sleeps at the start. Then hubs: the endpoint for changes halts once, and so often that the hub is reset; the power of the hub itself has
    changed; it does not say how a port is; it does not end a halt; and a gamepad that never says what it is."""
    pad = Gamepad()
    hub = gamepad_with_sockets(pad)
    g.hardware.plug(port_of(0), hub)
    start(g)
    g.wait(900)
    g.expect('it was not found', changes(g) == (1, 0))
    # Three consecutive stalls are retried. The fourth triggers the reset checked below.
    hub.errors = 3
    g.wait(120)
    g.expect('premature hub reset', not hub.errors and changes(g) == (0, 0))
    hub.own_changes = 3
    hub.plug(0, None)
    g.wait(100)
    g.expect('it is gone', changes(g) == (0, 1) and hub.own_changes == 0)
    hub.plug(0, pad)
    g.wait(300)
    g.expect('it is back', changes(g) == (1, 0))
    for harm in (lambda: setattr(hub, 'errors', 4), lambda: hub.refused.add((0xa3, 0)) or hub.plug(1, Headset()),
                 lambda: hub.refused.add((2, 1)) or setattr(hub, 'errors', 1)):
        harm()
        g.wait(250)
        hub.refused.clear()
        g.wait(1500)
        g.expect('the hub was not reset', changes(g) == (1, 1))
    pad.slow_orders.add((0xc1, 6))
    hub.plug(0, None)
    g.wait(50)
    changes(g)
    hub.plug(0, pad)
    g.wait(5400)
    g.expect('it says what it is', changes(g) == (0, 0))


# ---- how USB starts

@run
def without_a_list(g):
    """A game that does not say what it wants: there is memory for everything."""
    g.hardware.plug(port_of(0), gamepad_with_sockets(Gamepad(), MemoryUnit(bytes(TOGETHER)), Headset()))
    g.call('XInitDevices', 0, 0)
    g.wait(1500)
    g.expect('not all were found', [changes(g, kind)[0] for kind in (PAD, MEMORY_UNIT, MICROPHONE, HEADPHONE)] == [1, 1, 0, 0])


@run(flags=1)
def with_a_hub_inside(g):
    """The first kind of the console, where a hub is built in: all four ports are behind it."""
    pads = [gamepad_with_sockets(Gamepad(), None, MemoryUnit(bytes(TOGETHER))), Gamepad()]
    inside = Hub(count=4, name='the hub inside of the console')
    g.hardware.plug(0, inside)
    start(g)
    g.wait(400)
    inside.plug(port_of(0), pads[0])
    inside.plug(port_of(3), pads[1])
    g.wait(1500)
    g.expect('not both were found', changes(g) == (0b1001, 0) and changes(g, MEMORY_UNIT) == (1 << SECOND, 0))
    handle = open_pad(g, 3)
    pads[1].press(digital=3)
    g.wait(20)
    g.expect('the button is not pressed', state_of(g, handle)[2][0] == 3)
    inside.plug(port_of(3), None)
    g.wait(60)
    g.expect('it is gone', changes(g) == (0, 0b1000))
    g.call('XInputClose', handle)


@run(revision=0xa1)
def without_usb(g):
    """A console whose chip has no USB."""
    start(g)
    g.wait(20)
    g.expect('something was found', changes(g) == (0, 0))


@run(firmware=True, number=0x7f80)
def the_firmware_gives_the_chip_up(g):
    """The firmware has the chip at first; and the 16 bits in which the chip counts its frames turn over, first the highest one, then all."""
    pad = Gamepad()
    g.hardware.plug(port_of(0), pad)
    start(g)
    g.wait(300)
    handle = open_pad(g)
    g.hardware.registers[0x3c] = 0xffc0
    for i in range(12):
        pad.press(b0=100 + i)
        g.wait(20)
        g.expect('a report is missing', state_of(g, handle)[2][2] == 100 + i)
    g.call('XInputClose', handle)
