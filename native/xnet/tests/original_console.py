"""A console with the original library, in the emulator Unicorn. Its kernel, its driver and its programs are the same as in a NativeConsole, built
a second time so that they and the original can call each other (native/tests/around_the_original.py). The machine code of the original is read in place
from the executable (RETAIL_XBE), through in_c/tests/original.py; nothing of it is written anywhere.

The registers of the network chip are answered here, as made_up_chip.cpp does for the native console. In the memory of the emulator the block of
the processor is changed, too: fs leads to ours."""
import hashlib
import hmac
import struct

import unicorn

import build
from around_the_original import AroundTheOriginal, addresses, build_console, original
from native_console import NEVER, read_answer

HEADER = 0x10000                            # the header of the executable; the memory in front of its sections is free for ours
CERTIFICATE = 0x118                         # in it: the address of the certificate, which has the number and the keys of the program
# registers of the network chip, k_chip_... in xnet.h, and what the library writes to COMMAND, k_command_...
REGISTERS, INTERRUPTS, SEND_STATUS, RECEIVE_STATUS, COMMAND, CABLE_CHANGE = 0xfef00000, 0, 0x88, 0x98, 0x144, 0x180
STOP, STOPPED, RESET = 4, 8, 0x10
MOST_INSTRUCTIONS = 2_000_000_000           # for one order; more means that something runs in circles


def console_around_the_original(library):
    """Builds the console of a library for an OriginalConsole."""
    return build_console(library, addresses('xnet'), build.console_of(library, system=None))


class OriginalConsole(AroundTheOriginal, original.Original):
    """It has the methods of a NativeConsole. built: the program and its addresses, from console_around_the_original()."""
    stands_for = 'imports', 'xapilib', 'libcmt', 'xonline', 'xpp'

    def __init__(self, built):
        super().__init__()
        self.uc.mem_map(0, HEADER)          # original.py maps nothing there; no function of ours or theirs may touch it
        self.uc.mem_protect(0, HEADER, unicorn.UC_PROT_NONE)
        self.load_console(built, addresses('xnet'))
        # the header of the program, which the original reads at its fixed place
        self.write(HEADER + CERTIFICATE, struct.pack('<I', self.by_name['g_certificate']))
        # fs:[20] is the block of the processor
        self.write(self.THREAD + 0x20, struct.pack('<I', self.by_name['g_processor']))
        self.put_values()
        self.use_python()
        self.uc.mmio_map(REGISTERS, 0x1000, self.read_register, None, self.write_register, None)

    def read_register(self, uc, offset, size, _):
        return struct.unpack('<I', self.read(self.by_name['g_chip_registers'] + offset, 4))[0]

    def write_register(self, uc, offset, size, value, _):
        """What network_chip_written in made_up_chip.cpp does; that one cannot be called from here."""
        before = self.read_register(uc, offset, size, None)
        if offset in (INTERRUPTS, SEND_STATUS, RECEIVE_STATUS, CABLE_CHANGE):           # written ones clear bits
            value = before & ~value
        elif offset == COMMAND:             # a stop is confirmed at once; a reset begins both rings anew
            if value & RESET:
                for place in ('g_send_place', 'g_receive_place'):
                    self.write(self.by_name[place], bytes(4))
            value |= STOPPED if value & STOP else 0
        self.write(self.by_name['g_chip_registers'] + offset, struct.pack('<I', value))

    def put_values(self):
        """Puts the made-up keys of our console in the places of the original's own (native/xonline/console/keys.cpp). Each row of the table has the
        address of a name, that of the value, and its size."""
        row = self.by_name.get('g_made_up_values')
        while row:
            name, value, size = struct.unpack('<III', self.read(row, 12))
            if not size:
                break
            text = self.read(name, 64).split(b'\0')[0].decode()
            self.write(addresses('xnet')[text], self.read(value, size))
            row += 12

    def use_python(self):
        """Lets Python do what would take long here: digests and powers. That also compares ciphers.cpp with other versions of the same."""
        def modular_power(argument):
            result, base, exponent, modulus, count = (argument(i) for i in range(5))
            base, exponent, modulus = (int.from_bytes(self.read(a, 4 * count), 'little') for a in (base, exponent, modulus))
            self.write(result, pow(base, exponent, modulus).to_bytes(4 * count, 'little'))
            return 1

        def keyed_digest(argument):
            key, key_size, first, first_size, second, second_size, digest = (argument(i) for i in range(7))
            made = hmac.new(self.read(key, key_size), self.read(first, first_size) + self.read(second, second_size) if second_size
                            else self.read(first, first_size), hashlib.sha1)
            self.write(digest, made.digest())
        self.replace(self.by_name['XcModExp_36d206'], modular_power, pops=20)
        self.replace(self.by_name['XcHMAC_2d6f96'], keyed_digest, pops=28)

    # ---- the orders

    def order(self, name, *arguments):
        """Calls one of the functions of main.cpp, between the two that begin and end an answer."""
        for function, given in (('begin_answer', ()), (name, arguments), ('answer', ())):
            try:
                self.call(self.by_name[function], *given, limit=MOST_INSTRUCTIONS)
            except original.Fault as fault:
                at = self.register('eip')
                if at in self.lacking:
                    raise RuntimeError(f'the original asks for {self.lacking[at]}, which our kernel does not have') from None
                told = self.outbox()[1]
                if told and any(kind == 'X' for kind, _, _ in told):
                    return NEVER, told
                raise RuntimeError(f'{name}: {fault}') from None
        return self.outbox()

    def outbox(self):
        place = self.by_name['g_outbox']
        size, = struct.unpack('<I', self.read(place, 4))
        return read_answer(self.read(place + 4, size))

    def start(self, record):
        return self.order('console_start', self.place(record))

    def run(self, time):
        return self.order('console_run', struct.pack('<q', time))

    def receive(self, frame):
        self.forget()
        return self.order('console_receive', self.place(frame), len(frame))

    def cable(self, connected):
        return self.order('console_cable', int(connected))

    def data(self, piece):
        return self.order('console_data', self.place(piece or b'\0'), len(piece))

    def close(self):
        pass
