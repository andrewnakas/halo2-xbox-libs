"""A made-up USB host controller. The driver talks to it through its registers and through lists in memory, as the public standard OHCI (Open Host Controller
Interface) says, and it serves them as the standard says, a frame each millisecond. What is plugged in at its ports is in usb_devices.py.

A list is a chain of endpoints. Each endpoint has a chain of descriptors, and each descriptor asks for one packet or, for sound, for up to eight. What the
chip is done with it takes out of the chain of the endpoint and puts in front of the list of finished descriptors, which the driver gets with an
interrupt.

What it does is written down as notes: each packet that has moved something, and what an ordinary driver never does, such as a packet with the wrong one of
the two marks DATA0 and DATA1. Packets for which a device has nothing to say (NAK) are left out, because there is one every few milliseconds."""
from console_memory import PHYSICAL
from runs import Hardware
from system_kernel import Trouble
from usb_devices import CONNECTED, ENABLED, HALTED, NOTHING_YET, RESET_TIME, RESETTING, SLOW, words_of_packet

REGISTERS, SOUND, SOUND_CLOCK = 0xfed00000, 0xfe802000, 0xc      # where the registers lie, and those of the sound chip, of which one is a clock
# the registers in the order of the standard, all of them
(REVISION, CONTROL, COMMAND, STATUS, ENABLE, DISABLE, SHARED, PERIOD_CURRENT, CONTROL_HEAD, CONTROL_CURRENT, BULK_HEAD, BULK_CURRENT, DONE_HEAD,
 FRAME_INTERVAL, FRAME_REMAINING, FRAME_NUMBER, PERIODIC_START, SLOW_LIMIT, ROOT_A, ROOT_B, ROOT_STATUS) = range(0, 0x54, 4)
ROOT_PORT, PORTS = 0x54, 4
# bits of these registers
PERIODIC_LIST, SOUND_LIST, CONTROL_LIST, BULK_LIST, STATE, OPERATIONAL, FIRMWARE_HAS_IT = 4, 8, 0x10, 0x20, 0xc0, 0x80, 0x100
RESET, CONTROL_FILLED, BULK_FILLED, TAKE_OVER = 1, 2, 4, 8
DONE, FRAME_BEGINS, NUMBER_TURNS, PORTS_CHANGED, ALL = 2, 4, 0x20, 0x40, 0x80000000
INTERRUPTS = 0x7f                                      # all bits of STATUS
PORT_DISABLE = 1                                       # written to a port: switch it off. RESETTING is the order for a reset
FRAME_LENGTH = 0x2edf                                  # FRAME_INTERVAL after a reset: 12,000 bit times less one, a millisecond
SHARED_NUMBER, SHARED_DONE = 0x80, 0x84                # places in the memory that the chip shares with the driver: behind the lists of 32 frames
# bits of a descriptor for a packet: a packet that is too short is no error; the mark is in the next bit, and not in the endpoint
MAY_BE_SHORT, HAS_MARK = 0x40000, 0x2000000
FLAGS = 0xf                                            # the lowest bits of an address in a list are not part of it
SOUND_DESCRIPTOR_SIZE = 32                             # a descriptor for sound lies at a multiple of its size
HALT, NEXT_MARK = 1, 2                                 # flags in the head of an endpoint's chain
NO_HURRY = 7                                           # frames until finished descriptors are handed over: this number stands for never
# how a descriptor has ended
GOOD, STALL, NO_ANSWER, TOO_MUCH, TOO_LITTLE = 0, 4, 5, 8, 9
SETUP, OUT, IN = 0, 1, 2                               # which way a packet goes: an order, data for the device, data for the console
BYTES_IN_FRAME = 1200                                  # what fits into a frame besides the sound, about


def seen(address):
    """Where the processor finds what the chip knows by this address. All lists lie in memory in one piece, see SystemKernel.physical."""
    return address + PHYSICAL[0]


class Endpoint:
    """An endpoint's record in a list, as the driver has written it: s_endpoint in include/xpp_lib.h."""

    def __init__(self, memory, address):
        if address & FLAGS or memory.place(seen(address), 16) is None:
            raise Trouble(f'a list leads to {address:08x}, where no endpoint is')
        self.place = seen(address)
        control, tail, head, self.next = memory.words(self.place, 4)
        self.device, self.number = control & 0x7f, control >> 7 & 0xf
        self.direction = {1: OUT, 2: IN}.get(control >> 11 & 3)      # None: each descriptor says it
        self.is_sound, self.most = bool(control & 0x8000), control >> 16 & 0x7ff      # bytes in a packet
        self.first, self.mark, self.halted = head & ~FLAGS, bool(head & NEXT_MARK), bool(head & HALT)      # its first descriptor
        self.ready = not control & 0x4000 and not self.halted and self.first != tail & ~FLAGS      # the bit: the driver has it left out


class UsbChip(Hardware):
    """The chip, with what is plugged in at its four ports. setup: `samples`: how many samples the sound chip plays in a frame, 48 if its clock and that of the
    frames agree. `firmware`: the firmware has the chip at the start, and `asleep`: it is suspended. `number`: that of the first frame."""
    registers_at = (REGISTERS, 0x1000), (SOUND, 0x1000)
    works = True

    def __init__(self, console):
        super().__init__(console)
        self.registers = {place: 0 for place in range(0, 0x64, 4)}
        self.registers.update({REVISION: 0x10, FRAME_INTERVAL: FRAME_LENGTH, ROOT_A: 0x1000200 | PORTS, FRAME_NUMBER: console.setup.get('number', 0)})
        if console.setup.get('firmware'):
            self.registers[CONTROL] = FIRMWARE_HAS_IT
        elif console.setup.get('asleep'):
            self.registers[CONTROL] = STATE
        self.resets = {}                               # port -> how many frames its reset still takes
        self.devices = [None] * PORTS
        self.wait_for_done = NO_HURRY                  # frames until the finished descriptors are handed over
        self.frames = 0                                # since the start

    def note(self, text):
        self.console.log.append(('note', text))

    # ---- the registers

    def read(self, address, size):
        """What the driver reads from a register, or from the clock of the sound chip, which counts samples."""
        if address >= REGISTERS and size == 4 and address - REGISTERS in self.registers:
            place = address - REGISTERS
            return self.registers[ENABLE if place == DISABLE else place]
        if address == SOUND + SOUND_CLOCK and size == 4:
            return int(self.frames * self.console.setup.get('samples', 48)) & 0xffffffff
        raise Trouble(f'the driver reads {size} bytes at {address:08x}, where nothing is')

    def write(self, address, size, value):
        if address < REGISTERS or size != 4 or address - REGISTERS not in self.registers:
            raise Trouble(f'the driver writes {size} bytes to {address:08x}, where nothing is')
        self.write_register(address - REGISTERS, value)

    def write_register(self, place, value):
        """Does what a value in a register means."""
        r = self.registers
        if place >= ROOT_PORT and value & 0xffff:
            value &= 0xffff                            # with an order to a port the driver leaves to chance what is in the high half
        self.console.log.append(('register', REGISTERS + place, value, 4))
        if place == COMMAND:
            r[COMMAND] |= value & (CONTROL_FILLED | BULK_FILLED)
            if value & RESET:
                r.update({CONTROL: 0, STATUS: 0, ENABLE: 0, FRAME_INTERVAL: FRAME_LENGTH, COMMAND: 0})
            if value & TAKE_OVER:
                r[CONTROL] &= ~FIRMWARE_HAS_IT
        elif place == STATUS:
            r[STATUS] &= ~value
        elif place == ENABLE:
            r[ENABLE] |= value
        elif place == DISABLE:
            r[ENABLE] &= ~value
        elif place == ROOT_STATUS:
            r[ROOT_STATUS] &= ~(value & 0xffff0000)
        elif place >= ROOT_PORT:
            self.order_port((place - ROOT_PORT) // 4, value)
        elif place not in (REVISION, FRAME_REMAINING, FRAME_NUMBER, PERIOD_CURRENT):
            r[place] = value
            if place == CONTROL_HEAD and value:
                # s_endpoint::interval of a new control endpoint: nothing reads it, and the driver leaves to chance what is there
                self.console.side.memory.write8(seen(value) + 0x13, 0)

    def interrupts(self):
        enabled = self.registers[ENABLE]
        return bool(enabled & ALL and enabled & self.registers[STATUS] & INTERRUPTS)

    # ---- the ports

    def order_port(self, port, value):
        """The driver writes to the register of a port: takes back what has changed, switches the port off or resets it."""
        place = ROOT_PORT + 4 * port
        self.registers[place] &= ~(value & 0xffff0000)
        if value & PORT_DISABLE:
            self.registers[place] &= ~ENABLED
        if value & RESETTING and self.registers[place] & CONNECTED:
            self.registers[place] |= RESETTING
            self.resets[port] = RESET_TIME

    def port_changes(self, port, bits, changed):
        """A port has these bits from now on. changed: which of them the driver is told of."""
        self.registers[ROOT_PORT + 4 * port] = self.registers[ROOT_PORT + 4 * port] & 0xffff0000 | bits | changed << 16
        self.registers[STATUS] |= PORTS_CHANGED

    def plug(self, port, device):
        """Plugs a device into a port of the console, 0 to 3, or takes out what is there if `device` is None."""
        self.note(f'port {port + 1}: ' + (f'{device.name} is plugged in' if device else f'{self.devices[port].name} is taken out'))
        self.devices[port] = device
        self.resets.pop(port, None)
        self.port_changes(port, CONNECTED | (SLOW if device.slow else 0) if device else 0, CONNECTED)

    def find(self, address):
        """The device that answers to an address, or None."""
        for port, device in enumerate(self.devices):
            if device and self.registers[ROOT_PORT + 4 * port] & ENABLED:
                found = device.find(address)
                if found:
                    return found
        return None

    # ---- a frame

    def frame(self):
        self.frames += 1
        self.pass_time_at_ports()
        if self.registers[CONTROL] & STATE != OPERATIONAL:
            return
        memory, shared = self.console.side.memory, seen(self.registers[SHARED])
        number = self.count_frame(memory, shared)
        self.hand_over_done(memory, shared)
        if self.registers[CONTROL] & PERIODIC_LIST:
            self.serve_periodic(memory, memory.read32(shared + 4 * (number % 32)), number)
        self.serve_others(memory)

    def pass_time_at_ports(self):
        """The resets of ports come to their end, and the devices notice the time."""
        for port, left in list(self.resets.items()):
            self.resets[port] = left - 1
            if left == 1:
                del self.resets[port]
                self.devices[port].reset()
                self.port_changes(port, CONNECTED | ENABLED | (SLOW if self.devices[port].slow else 0), RESETTING)
        for device in self.devices:
            if device:
                device.pass_time()

    def count_frame(self, memory, shared):
        """A frame begins. Returns its number, 16 bits."""
        r = self.registers
        number = r[FRAME_NUMBER] + 1 & 0xffff
        if (number ^ r[FRAME_NUMBER]) & 0x8000:
            r[STATUS] |= NUMBER_TURNS
        r[FRAME_NUMBER] = number
        memory.write16(shared + SHARED_NUMBER, number)
        r[STATUS] |= FRAME_BEGINS
        return number

    def hand_over_done(self, memory, shared):
        """Gives the driver the list of finished descriptors, if it is time for that and the driver is done with the last one."""
        r = self.registers
        if r[DONE_HEAD] and self.wait_for_done == 0 and not r[STATUS] & DONE:
            # the lowest bit tells that something else has happened, too
            memory.write32(shared + SHARED_DONE, r[DONE_HEAD] | bool(r[STATUS] & r[ENABLE] & INTERRUPTS & ~DONE))
            r[DONE_HEAD], self.wait_for_done = 0, NO_HURRY
            r[STATUS] |= DONE
        elif self.wait_for_done not in (0, NO_HURRY):
            self.wait_for_done -= 1

    @staticmethod
    def endpoints(memory, address):
        """The endpoints of the list that begins at an address."""
        for _ in range(200):                           # so many are never there
            if not address:
                return
            endpoint = Endpoint(memory, address)
            yield endpoint
            address = endpoint.next
        raise Trouble('a list of endpoints has no end')

    def serve_periodic(self, memory, address, number):
        """The endpoints that have a fixed share of this frame, each once."""
        for endpoint in self.endpoints(memory, address):
            if endpoint.ready and not endpoint.is_sound:
                self.move_packet(memory, endpoint)
            elif endpoint.ready and self.registers[CONTROL] & SOUND_LIST:
                self.move_sound(memory, endpoint, number)

    def serve_others(self, memory):
        """The control endpoints and the bulk endpoints get what is left of the frame: up to three control packets, then one bulk packet, and so on."""
        r, left = self.registers, BYTES_IN_FRAME
        lists = [(CONTROL_LIST, CONTROL_FILLED, CONTROL_HEAD, 3), (BULK_LIST, BULK_FILLED, BULK_HEAD, 1)]
        going = [entry for entry in lists if r[CONTROL] & entry[0] and r[COMMAND] & entry[1]]
        while going and left > 0:
            for entry in list(going):
                _, filled, head, turns = entry
                moved = 0
                for _ in range(turns):
                    size = self.serve_list_once(memory, r[head])
                    if size is None:
                        break
                    moved += size + 13                 # what a packet takes besides its data
                left -= moved
                if not moved:
                    going.remove(entry)
                    if not any(endpoint.ready for endpoint in self.endpoints(memory, r[head])):
                        r[COMMAND] &= ~filled

    def serve_list_once(self, memory, address):
        """One packet of each endpoint that has one. Returns how many bytes have moved, or None if there was nothing to do or no device was ready."""
        sizes = [self.move_packet(memory, endpoint) for endpoint in list(self.endpoints(memory, address)) if endpoint.ready]
        sizes = [size for size in sizes if size is not None]
        return sum(sizes) if sizes else None

    # ---- packets

    def pieces(self, first, end):
        """The pieces of a buffer that lies in at most two pages, by the physical addresses of its first and its last byte."""
        if (first ^ end) & ~0xfff:
            return [(first, 0x1000 - (first & 0xfff)), (end & ~0xfff, (end & 0xfff) + 1)]
        return [(first, end - first + 1)]

    def take(self, memory, first, end):
        """The bytes of a buffer."""
        return b''.join(memory.read(self.console.kernel.virtual(at), size) for at, size in self.pieces(first, end))

    def put(self, memory, first, end, data):
        """Writes them."""
        for at, size in self.pieces(first, end):
            memory.write(self.console.kernel.virtual(at), data[:size])
            data = data[size:]

    def finish(self, memory, endpoint, condition, mark):
        """The chip is done with the first descriptor of an endpoint. After an error the endpoint is halted. mark: the next one, DATA0 or DATA1."""
        place = seen(endpoint.first)
        control, _, following, _ = memory.words(place, 4)
        memory.write32(endpoint.place + 8, following & ~FLAGS | (HALT if condition != GOOD else 0) | (NEXT_MARK if mark else 0))
        memory.write32(place, control & 0x0fffffff | condition << 28)
        memory.write32(place + 8, self.registers[DONE_HEAD])
        self.registers[DONE_HEAD] = endpoint.first
        delay = control >> 21 & 7 if condition == GOOD else 0      # how many frames the driver can wait for it
        self.wait_for_done = min(self.wait_for_done, delay)

    def move_packet(self, memory, endpoint):
        """Moves the packet of the first descriptor of an endpoint. Returns how many bytes that were, or None if the device was not ready."""
        place = seen(endpoint.first)
        word, buffer, _, end = memory.words(place, 4)
        direction = word >> 19 & 3 if endpoint.direction is None else endpoint.direction
        mark = word >> 24 & 1 if word & HAS_MARK else int(endpoint.mark)
        size = sum(piece for _, piece in self.pieces(buffer, end)) if buffer else 0
        if size > endpoint.most:
            raise Trouble(f'a descriptor asks for {size} bytes, more than a packet has')
        device, data = self.find(endpoint.device), b''
        if not device:
            answer = NO_ANSWER
        elif direction == IN:
            answer = data = device.give(endpoint.number, endpoint.most, mark)
        else:
            data = self.take(memory, buffer, end) if size else b''
            answer = device.take(endpoint.number, data, mark, direction == SETUP)
        if answer is NOTHING_YET:
            return None
        if answer in (HALTED, NO_ANSWER):
            self.note(f'packet: device {endpoint.device}, endpoint {endpoint.number}: ' + ('halted' if answer is HALTED else 'no answer'))
            self.finish(memory, endpoint, STALL if answer is HALTED else NO_ANSWER, mark)
            return 0
        condition, moved = GOOD, min(len(data), size)
        if direction == IN:
            if moved:
                self.put(memory, buffer, self.last_of(buffer, end, moved), data[:size])
            if len(data) != size and (len(data) > size or not word & MAY_BE_SHORT):
                condition = TOO_MUCH if len(data) > size else TOO_LITTLE
        way = {SETUP: 'order', OUT: 'to the device', IN: 'to the console'}[direction]
        self.note(words_of_packet(device, endpoint.device, endpoint.number, way, data, mark))
        memory.write32(place + 4, 0 if moved == size else self.behind(buffer, end, moved))
        self.finish(memory, endpoint, condition, mark ^ 1)
        return moved

    def last_of(self, buffer, end, size):
        """The address of the last one of the first `size` bytes of a buffer."""
        return self.behind(buffer, end, size - 1)

    @staticmethod
    def behind(buffer, end, size):
        """The address of the byte after the first `size` ones."""
        if (buffer & 0xfff) + size > 0xfff and (buffer ^ end) & ~0xfff:
            return (end & ~0xfff) + (buffer & 0xfff) + size - 0x1000
        return buffer + size

    def move_sound(self, memory, endpoint, frame):
        """Moves the packet of this frame of an endpoint for sound, if one is due. Nothing is sent again."""
        while True:
            if endpoint.first % SOUND_DESCRIPTOR_SIZE:
                raise Trouble(f'a descriptor for sound lies at {endpoint.first:08x}, where the chip does not find it')
            place = seen(endpoint.first)
            word, page, _, end = memory.words(place, 4)
            index, last = frame - (word & 0xffff) & 0xffff, word >> 24 & 7      # the descriptor has a packet for each of several frames
            if index & 0x8000:
                return                                 # its time has not come
            if index <= last:
                break
            self.note(f'sound for frame {word & 0xffff} comes too late')
            self.finish(memory, endpoint, TOO_MUCH, 0)
            memory.write32(endpoint.place + 8, memory.read32(endpoint.place + 8) & ~HALT)
            endpoint = Endpoint(memory, endpoint.place - PHYSICAL[0])
            if not endpoint.ready:
                return
        slot = place + 0x10 + 2 * index                # where the packet begins; its result comes there, too
        begins = memory.read16(slot) & 0x1fff
        ends = (memory.read16(slot + 2) & 0x1fff) - 1 if index < last else end & 0xfff | (0x1000 if (page ^ end) & ~0xfff else 0)
        first, final = ((end if offset & 0x1000 else page) & ~0xfff | offset & 0xfff for offset in (begins, ends))
        size, device = ends - begins + 1, self.find(endpoint.device)
        if not device:
            memory.write16(slot, NO_ANSWER << 12)
        elif endpoint.direction == IN:
            data = device.give_sound(endpoint.number, size)
            if data[:size]:
                self.put(memory, first, self.last_of(first, final, min(size, len(data))), data[:size])
            condition = TOO_MUCH if len(data) > size else TOO_LITTLE if len(data) < size else GOOD
            memory.write16(slot, condition << 12 | min(size, len(data)))
        else:
            device.take_sound(endpoint.number, self.take(memory, first, final) if size else b'')
            memory.write16(slot, 0)
        if index == last:
            self.finish(memory, endpoint, GOOD, 0)
