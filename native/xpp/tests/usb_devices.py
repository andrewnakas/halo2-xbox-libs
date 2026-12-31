"""Made-up USB devices: a hub, a gamepad, a memory unit and a headset. Each answers as the public standards for its kind say. Where the library does not look
at an answer, the numbers are made up.

A device gets packets from the chip (usb_chip.py): take() for one that comes from the console, give() for one that the console asks for. Both return
NOTHING_YET if the device is not ready (NAK), so the chip asks again, and HALTED for what it does not understand (STALL)."""
import struct

NOTHING_YET, HALTED = object(), object()
CONNECTED, ENABLED, RESETTING, POWERED, SLOW = 1, 2, 0x10, 0x100, 0x200      # how a port is, of a hub or of the chip; the same bits 16 higher: what has changed
BLOCK, BLOCKS_AT_ONCE = 512, 32                        # of a memory unit: bytes of a block, and how many it only writes together
TOGETHER = BLOCK * BLOCKS_AT_ONCE
GAMEPAD_KIND, HEADSET_CLASS = 0x21, 0xe1               # made up, as in native/xpp/variables.cpp: k_our_gamepad_kind and k_our_headset_class
RESET_TIME = 10                                        # milliseconds that the reset of a port takes
TO_CONSOLE = 0x80                                      # in the first byte of an order: the data goes to the console
# standard orders
GET_STATUS, CLEAR_FEATURE, SET_FEATURE, SET_ADDRESS, GET_DESCRIPTOR, SET_CONFIGURATION = 0, 1, 3, 5, 6, 9
# the first two bytes of an order: who is asked, the device, an endpoint, a hub or a port of it, and what is asked. Here stands what they mean
ORDERS = {
    (0, SET_ADDRESS): 'take the address {value}', (0, SET_CONFIGURATION): 'use configuration {value}', (0x80, GET_DESCRIPTOR): 'send descriptor {kind}',
    (2, CLEAR_FEATURE): 'endpoint {index:x} is no longer halted',
    # input devices, whose reports the standard for these (HID) has
    (0xc1, GET_DESCRIPTOR): 'send descriptor {kind}', (0xc1, 1): 'which bits do you use in report {kind}?', (0xa1, 1): 'send report {kind}',
    (0x21, 9): 'here is report {kind}',
    # memory units, headsets
    (0x21, 0xff): 'be ready for a new command', (0x41, 3): 'setting {index} is {value:x}',
    # hubs and their ports
    (0xa0, GET_DESCRIPTOR): 'send descriptor {kind}', (0xa0, GET_STATUS): 'how are you?', (0x20, CLEAR_FEATURE): 'clear {value}',
    (0xa3, GET_STATUS): 'how is port {index}?', (0x23, SET_FEATURE): 'port {index}: set {value}', (0x23, CLEAR_FEATURE): 'port {index}: clear {value}'}
DESCRIPTORS = {1: 'of the device', 2: 'of the configuration', 0x29: 'of the hub', 0x42: 'of the input device'}
REPORTS = {1: 'of the buttons', 2: 'of the motors'}


def words_of_packet(device, address, number, way, data, mark):
    """A packet as text."""
    if way == 'order':
        kind, order, value, index, length = struct.unpack('<BBHHH', data)
        names = REPORTS if kind in (0xa1, 0x21, 0xc1) and order in (1, 9) else DESCRIPTORS
        text = ORDERS.get((kind, order), 'order {kind_of:x} {order:x}, value {value:x}, index {index:x}').format(
            value=value, index=index, kind=names.get(value >> 8, f'{value:x}'), kind_of=kind, order=order)
        way = f'order: {text}' + (f', up to {length} bytes' if kind & TO_CONSOLE else '')
    return f'packet: device {address}, endpoint {number}, DATA{mark}, {way}: {data.hex(" ")}'


REFUSED, NEVER = 'refused', 'never'                     # what happens to a bad order


class BadOrder:
    """One order to these devices goes wrong, the one after the first `count` of them all: it is REFUSED or NEVER answered."""

    def __init__(self, count, what, *devices):
        self.count, self.what = count, what
        for device in devices:
            device.bad_order = self

    def comes(self):
        """Says what goes wrong with this order, or None."""
        self.count -= 1
        return self.what if self.count == -1 else None


class Device:
    """A device without a use. Its kinds say what they are in `descriptor`, `configuration` and `orders`, and what moves through their endpoints."""
    name, slow = 'a device', False
    packet = 8                                         # bytes: the largest packet of the control endpoint
    class_code = 0                                     # of the whole device
    configuration = b''

    def __init__(self):
        self.silent = False                            # answers nothing any more, as a broken one
        self.refused = set()                           # orders that it does not understand
        self.slow_orders = set()                       # orders to which it never has the answer ready
        self.bad_order = self.what_is_wrong = None     # see BadOrder, and what that says of the last order
        self.reset()

    def reset(self):
        """The device begins anew, without an address."""
        self.address, self.configured = 0, 0
        self.order, self.answer, self.received = None, b'', b''
        self.halted = set()                            # addresses of endpoints
        self.marks = {}                                # address of an endpoint -> which of DATA0 and DATA1 comes next

    def find(self, address):
        """The device with this address: this one, or one behind it."""
        return self if self.address == address and not self.silent else None

    def pass_time(self):
        """A millisecond passes."""

    @property
    def descriptor(self):
        return struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x110, self.class_code, 0, 0, self.packet, 0x1234, 0x5678, 0x100, 0, 0, 0, 1)

    # ---- the control endpoint: an order, its data, and an empty packet the other way at the end

    def orders(self, kind, order, value, index, length):
        """Carries out an order. Returns the data for the console, b'' if there is none, or HALTED."""
        if (kind, order) == (0, SET_ADDRESS):
            self.new_address = value
            return b''
        if (kind, order) == (0, SET_CONFIGURATION):
            self.configured = value
            self.halted.clear()
            self.marks.clear()
            return b''
        if (kind, order) == (0x80, GET_DESCRIPTOR) and value >> 8 in (1, 2):
            return self.descriptor if value >> 8 == 1 else self.configuration
        if (kind, order) == (2, CLEAR_FEATURE):
            self.halted.discard(index)
            self.marks[index] = 0
            return b''
        return HALTED

    def order_with_data(self, kind, order, value, index, data):
        """Carries out an order whose data has arrived."""
        return b''

    def take(self, number, data, mark, is_order):
        """A packet from the console for an endpoint. mark: 0 for DATA0, 1 for DATA1. Returns None if it is taken, else NOTHING_YET or HALTED."""
        if number:
            return self.checked(number, mark, lambda: self.take_data(number, data))
        if is_order:
            self.order = struct.unpack('<BBHHH', data)
            self.received = b''
            self.what_is_wrong = self.bad_order and self.bad_order.comes()
            if self.order[:2] in self.refused or self.what_is_wrong == REFUSED:
                self.answer = HALTED
            elif self.order[0] & TO_CONSOLE or not self.order[4]:
                self.answer = self.orders(*self.order)
                if self.answer is not HALTED:
                    self.answer = self.answer[:self.order[4]]
            else:
                self.answer = b''
            return None
        if self.answer is HALTED:
            return HALTED
        if self.order[0] & TO_CONSOLE:                 # the empty packet at the end
            return None
        self.received += data
        return None

    def give(self, number, most, mark):
        """The console asks an endpoint for a packet. Returns its bytes, at most so many, or NOTHING_YET or HALTED."""
        if number:
            return self.checked(number | TO_CONSOLE, mark, lambda: self.give_data(number, most))
        if self.answer is HALTED:
            return HALTED
        if self.order[:2] in self.slow_orders or self.what_is_wrong == NEVER:
            return NOTHING_YET
        if self.order[0] & TO_CONSOLE:
            data, self.answer = self.answer[:most], self.answer[most:]
            return data
        if self.order[4]:                              # the empty packet at the end
            self.order_with_data(*self.order[:4], self.received)
        if self.order[:2] == (0, SET_ADDRESS):
            self.address = self.new_address
        return b''

    def checked(self, endpoint, mark, move):
        """A packet of another endpoint, with the mark that has to come next."""
        if endpoint in self.halted:
            return HALTED
        if mark != self.marks.get(endpoint, 0):
            raise AssertionError(f'{self.name}, endpoint {endpoint:x}: the packet has the wrong one of the marks DATA0 and DATA1')
        answer = move()
        if answer is HALTED:
            self.halted.add(endpoint)
        elif answer is not NOTHING_YET:
            self.marks[endpoint] = mark ^ 1
        return answer

    def take_data(self, number, data):
        """What take does for an endpoint besides endpoint 0."""
        return HALTED

    def give_data(self, number, most):
        """What give does for one."""
        return HALTED


def configuration(*parts, interfaces=1):
    """The descriptor of a configuration, with those of its interfaces and endpoints."""
    rest = b''.join(parts)
    return struct.pack('<BBHBBBBB', 9, 2, 9 + len(rest), interfaces, 1, 0, 0x80, 50) + rest


def interface(number, endpoints, class_code, subclass=0, protocol=0):
    return bytes([9, 4, number, 0, endpoints, class_code, subclass, protocol, 0])


def endpoint(address, kind, size, interval=0):
    """kind: 1 = for sound, 2 = bulk, 3 = asked again and again."""
    return struct.pack('<BBBBHB', 7, 5, address, kind, size, interval)


class Gamepad(Device):
    """A gamepad, by itself. It sends a report when a button or a stick has changed.

    A report: 0, its size, a bit for each digital button, 0, a byte for each of the eight analog buttons, then the two sticks, x and y as 16 bits each."""
    name = 'a gamepad'
    configuration = configuration(interface(0, 2, 0x58, 0x42), endpoint(0x82, 3, 32, 4), endpoint(0x02, 3, 32, 4))
    sizes = 20, 6                                      # bytes of a report from it, and of one to it

    def __init__(self, kind=GAMEPAD_KIND):
        super().__init__()
        self.kind = kind                               # as in s_input_type::id
        self.digital, self.analog, self.sticks = 0, [0] * 8, [0] * 4
        self.motors = 0, 0
        self.waiting = []                              # reports that the console has not fetched yet
        self.errors = 0                                # how many of the next questions for a report halt the endpoint

    def report(self):
        return struct.pack('<BBBB8B4h', 0, self.sizes[0], self.digital, 0, *self.analog, *self.sticks)

    def press(self, digital=None, sticks=None, **analog):
        """The player does something. analog: number of a button, such as b0, and how far it is pressed, 0 to 255."""
        self.digital = self.digital if digital is None else digital
        self.sticks = self.sticks if sticks is None else list(sticks)
        for name, value in analog.items():
            self.analog[int(name[1:])] = value
        self.waiting.append(self.report())

    def orders(self, kind, order, value, index, length):
        if (kind, order, value) == (0xc1, GET_DESCRIPTOR, 0x4200):
            return struct.pack('<BBHBBBBHHHH', 16, 0x42, 0x100, self.kind, 2, *self.sizes, 0xffff, 0xffff, 0xffff, 0xffff)
        if (kind, order) == (0xc1, 1):                 # which bits it uses
            size = self.sizes[0 if value >> 8 == 1 else 1]
            return bytes([0, size]) + b'\xff' * (size - 2)
        if (kind, order, value) == (0xa1, 1, 0x100):
            return self.report()
        return super().orders(kind, order, value, index, length)

    def order_with_data(self, kind, order, value, index, data):
        if (kind, order, value) == (0x21, 9, 0x200) and len(data) == 6:
            self.motors = struct.unpack_from('<HH', data, 2)

    def give_data(self, number, most):
        if self.errors:
            self.errors -= 1
            return HALTED
        return self.waiting.pop(0) if self.waiting else NOTHING_YET

    def take_data(self, number, data):
        self.motors = struct.unpack_from('<HH', data, 2)
        return None


class MemoryUnit(Device):
    """A memory unit: a disk that gets SCSI commands in the wrapper of USB's mass storage, a command, its data, an answer."""
    name = 'a memory unit'
    configuration = configuration(interface(0, 2, 8, 0x42, 0x50), endpoint(0x81, 2, 64), endpoint(0x02, 2, 64))

    def __init__(self, contents):
        """contents: its bytes, a whole number of blocks."""
        super().__init__()
        self.data = bytearray(contents)
        # what goes wrong with the next commands, one after the other: '' for nothing; 'command' or 'halt': it halts at the command or at its data; 'data': it
        # says that the command has failed; 'silence': no answer; 'late': an answer that belongs to another command
        self.failures = []
        self.patience = 0                              # frames that it takes before it answers

    def reset(self):
        super().reset()
        self.command, self.output, self.expected, self.status, self.pause = None, b'', 0, b'', 0

    def orders(self, kind, order, value, index, length):
        if (kind, order) == (0x21, 0xff):              # be ready for a new command
            self.command, self.output, self.expected, self.status = None, b'', 0, b''
            return b''
        return super().orders(kind, order, value, index, length)

    def pass_time(self):
        self.pause = max(self.pause - 1, 0)

    def take_data(self, number, data):
        if self.command is None:
            signature, tag, length, _, _, size = struct.unpack_from('<4sIIBBB', data)
            if signature != b'USBC' or len(data) != 31:
                return HALTED
            code, _, first, _, count = struct.unpack_from('>BBIBH', data, 15)
            self.failure = self.failures.pop(0) if self.failures else ''
            tag += self.failure == 'late'              # no command has this number: the library takes an even one, an address
            self.command, self.status, self.pause = code, struct.pack('<4sIIB', b'USBS', tag, 0, 1 if self.failure == 'data' else 0), self.patience
            self.place = first * BLOCK
            if code == 0x25:                           # how large are you?
                self.output = struct.pack('>IHH', len(self.data) // BLOCK - 1, BLOCKS_AT_ONCE, BLOCK)
            elif code == 0x28:                         # read
                self.output = bytes(self.data[self.place:self.place + count * BLOCK])
            elif code == 0x2a:                         # write
                self.expected = length
            return HALTED if self.failure == 'command' else None
        if not self.expected or self.failure == 'halt':
            return HALTED
        self.data[self.place:self.place + len(data)] = data
        self.place += len(data)
        self.expected -= len(data)
        return None

    def give_data(self, number, most):
        if self.command is None or self.pause or self.failure == 'silence':
            return NOTHING_YET
        if self.failure == 'halt':
            self.failure = ''
            return HALTED
        if self.output:
            data, self.output = self.output[:most], self.output[most:]
            return data
        if self.expected:
            return NOTHING_YET
        status, self.command = self.status, None
        return status


class Headset(Device):
    """A headset: a microphone and a headphone, each an interface with an endpoint for sound. What it hears comes from a function of the sample's number."""
    name = 'a headset'

    def __init__(self, voice=lambda sample: sample * 37 % 20001 - 10000, wide=False):
        self.configuration = configuration(interface(0, 1, HEADSET_CLASS, int(wide)), endpoint(0x81, 1, 100, 1), interface(1, 1, HEADSET_CLASS), endpoint(0x02, 1, 100, 1),
                                           interfaces=2)
        super().__init__()
        self.voice, self.heard, self.spoken = voice, b'', 0
        self.settings = {}
        self.lost = []                                 # what happens to the next frames of the microphone: 'short', 'empty' or '' for nothing

    def orders(self, kind, order, value, index, length):
        if (kind, order) == (0x41, 3):
            self.settings[index & 0xff] = value
            return b''
        return super().orders(kind, order, value, index, length)

    def give_sound(self, number, size):
        """The voice of a frame."""
        fate = self.lost.pop(0) if self.lost else ''
        samples = {'short': size // 4, 'empty': 0, 'long': size // 2 + 1}.get(fate, size // 2)
        data = struct.pack(f'<{samples}h', *(self.voice(self.spoken + i) for i in range(samples)))
        self.spoken += samples
        return data

    def take_sound(self, number, data):
        self.heard += data


class Hub(Device):
    """A hub. In a gamepad there is one, too: the gamepad itself is behind its first port, and the two sockets are the others."""
    name, class_code = 'a hub', 9
    configuration = configuration(interface(0, 1, 9), endpoint(0x81, 3, 1, 16))
    ENABLE, RESET, POWER = 1, 4, 8                     # numbers of what an order sets or clears at a port

    def __init__(self, *devices, count=3, name=None):
        """devices: what is behind its ports from the start, None for nothing."""
        self.name = name or self.name
        self.ports = [*devices, *[None] * (count - len(devices))]
        self.own_changes = 0                           # of the hub itself: 1 = its power, 2 = too much current
        self.errors = 0                                # how many of the next questions for changes halt the endpoint
        super().__init__()

    def reset(self):
        super().reset()
        self.status = [0] * len(self.ports)            # the low half how a port is, the high one what has changed
        self.resets = {}

    def find(self, address):
        if self.silent:
            return None
        behind = (port.find(address) for port, status in zip(self.ports, self.status) if port and status & ENABLED)
        return super().find(address) or next(filter(None, behind), None)

    def changes(self, port, bits, changed):
        """A port has these bits from now on. changed: which of them the console is told of."""
        self.status[port] = self.status[port] & (0xffff0000 | POWERED) | bits | changed << 16

    def bits(self, port):
        """How a port is that has power."""
        return CONNECTED | (SLOW if self.ports[port].slow else 0) if self.ports[port] else 0

    def plug(self, port, device):
        """Plugs a device into a port, from 0 on, or takes out what is there."""
        self.ports[port] = device
        self.resets.pop(port, None)
        if self.status[port] & POWERED:
            self.changes(port, self.bits(port), CONNECTED)

    def pass_time(self):
        for port, left in list(self.resets.items()):
            self.resets[port] = left - 1
            if left == 1:
                del self.resets[port]
                self.ports[port].reset()
                self.changes(port, self.bits(port) | ENABLED, RESETTING)
        for device in self.ports:
            if device:
                device.pass_time()

    def orders(self, kind, order, value, index, length):
        port = index - 1
        if (kind, order) == (0xa0, GET_DESCRIPTOR):
            return bytes([9, 0x29, len(self.ports), 0, 0, 50, 0, 0, 0xff])
        if (kind, order) == (0xa0, GET_STATUS):
            return struct.pack('<HH', 0, self.own_changes)
        if (kind, order) == (0x20, CLEAR_FEATURE):
            self.own_changes &= ~(1 << value)
            return b''
        if (kind, order) == (0xa3, GET_STATUS):
            return struct.pack('<I', self.status[port])
        if (kind, order, value) == (0x23, SET_FEATURE, self.POWER):
            self.status[port] |= POWERED
            if self.ports[port]:
                self.changes(port, self.bits(port), CONNECTED)
            return b''
        if (kind, order, value) == (0x23, SET_FEATURE, self.RESET):
            if self.ports[port]:
                self.resets[port] = RESET_TIME
            return b''
        if (kind, order) == (0x23, CLEAR_FEATURE):
            self.status[port] &= ~(ENABLED if value == self.ENABLE else 1 << value if value >= 16 else 0)      # from 16 on: a change was noticed
            return b''
        return super().orders(kind, order, value, index, length)

    def give_data(self, number, most):
        if self.errors:
            self.errors -= 1
            return HALTED
        changed = bool(self.own_changes) + sum(2 << port for port, status in enumerate(self.status) if status >> 16)
        return bytes([changed]) if changed else NOTHING_YET


def gamepad_with_sockets(gamepad, *sockets):
    """A gamepad as it is sold: a hub with the gamepad itself and two sockets."""
    return Hub(gamepad, *sockets, name='a gamepad with two sockets')
