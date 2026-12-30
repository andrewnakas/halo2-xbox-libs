"""A console with the original library, in the emulator Unicorn. Its kernel, its driver and its programs are the same as in a NativeConsole, built
a second time so that they and the original can call each other (around_the_original.py). The machine code of the original is read in place
from the executable (RETAIL_XBE), through in_c/tests/original.py; nothing of it is written anywhere.

The registers of the network chip are answered here, as registers_on_linux.cpp does for the native console.

Three things are changed in the memory of the emulator: the table of the kernel's functions leads to those of our kernel; a function of another library
for which our console has one of its own begins with a jump to that (REPLACED); and fs leads to our record of the processor."""
import hashlib
import hmac
import os
import re
import struct
import sys

import unicorn
from unicorn import x86_const as x86

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(ROOT, 'in_c', 'tests'))
import original  # noqa: E402  (in_c/tests/original.py)
import ported  # noqa: E402  (in_c/tests/ported.py)

from around_the_original import PLACE, bare_name, find_address  # noqa: E402
from native_console import read_answer  # noqa: E402

image = original.image
HEADER = 0x10000                            # the header of the executable; the memory in front of its sections is free for ours
MOST_INSTRUCTIONS = 2_000_000_000           # for one order; more means that something runs in circles


def addresses():
    """The functions of the original by name, from docs/words, methods also with their class, from docs/RENAMES.tsv, and its variables, from
    config/globals.csv."""
    found = {}
    for row in open(os.path.join(ROOT, 'docs', 'RENAMES.tsv'), encoding='utf-8').read().split('\n')[1:]:
        if '::' in row:
            address, name = row.split('\t')[:2]
            found.setdefault(name, int(address, 16))
    folder = os.path.join(ROOT, 'docs', 'words')
    for file in sorted(os.listdir(folder), key=lambda name: (name != 'xnet.txt', name)):       # of equal names that of the network library counts
        if file.endswith('.txt') and file != 'public_names.txt':
            for address, name in re.findall(r'^([0-9a-f]{6}) (\S+) \|', open(os.path.join(folder, file), encoding='utf-8').read(), re.M):
                found.setdefault(name, int(address, 16))
                found.setdefault('_' + name, int(address, 16))        # the compiler calls _alldiv by the name __alldiv
    for name, address in ported.addresses().items():
        found.setdefault(name, address)
    return found


ADDRESSES = addresses()
# the functions of the libraries for which our console stands: the kernel's, the base library, the C library, the online library
REPLACED = {int(address, 16) for library in ('imports', 'xapilib', 'libcmt', 'xonline')
            for address in re.findall(r'^([0-9a-f]{6}) ', open(os.path.join(ROOT, 'docs', 'words', library + '.txt'), encoding='utf-8').read(), re.M)}


class OriginalConsole(original.Original):
    """It has the methods of a NativeConsole. built: the program and its addresses, from build_console()."""

    def __init__(self, built):
        super().__init__()
        self.uc.mem_map(0, HEADER)          # original.py maps nothing there; no function of ours or theirs may touch it
        self.uc.mem_protect(0, HEADER, unicorn.UC_PROT_NONE)
        program, self.where = built
        self.load(program)
        self.by_name = {}
        for symbol, address in self.where.items():
            self.by_name.setdefault(bare_name(symbol), address)
        self.connect_kernel()
        self.replace_functions()
        # fs:[20] is the block of the processor
        self.write(self.THREAD + 0x20, struct.pack('<I', self.by_name['g_processor']))
        self.use_python()
        self.uc.mmio_map(0xfef00000, 0x1000, self.read_register, None, self.write_register, None)

    def read_register(self, uc, offset, size, _):
        return struct.unpack('<I', self.read(self.by_name['g_chip_registers'] + offset, 4))[0]

    def write_register(self, uc, offset, size, value, _):
        """What chip_register_written in made_up_chip.cpp does; that one cannot be called from here."""
        before = self.read_register(uc, offset, size, None)
        if offset in (0, 0x88, 0x98, 0x180):    # interrupts, both states, change of the cable: written ones clear bits
            value = before & ~value
        elif offset == 0x144:               # commands: stop is confirmed at once; a reset begins both rings anew
            if value & 0x10:
                for place in ('g_send_place', 'g_receive_place'):
                    self.write(self.by_name[place], bytes(4))
            value |= 8 if value & 4 else 0
        self.write(self.by_name['g_chip_registers'] + offset, struct.pack('<I', value))

    def load(self, path):
        """Puts the sections of a file of Windows into memory."""
        data = open(path, 'rb').read()
        head = struct.unpack_from('<I', data, 0x3c)[0]
        count, = struct.unpack_from('<H', data, head + 6)
        optional, = struct.unpack_from('<H', data, head + 20)
        size, = struct.unpack_from('<I', data, head + 24 + 56)
        self.uc.mem_map(PLACE, (size + 0xfff) & ~0xfff)
        for i in range(count):
            _, address, stored, start = struct.unpack_from('<IIII', data, head + 24 + optional + 40 * i + 8)
            self.uc.mem_write(PLACE + address, data[start:start + stored])

    def connect_kernel(self):
        """Fills the table of the kernel's functions and variables. What our kernel does not have leads to an address where nothing is."""
        self.lacking = {}
        for number, (place, name) in enumerate(image.IMPORTS.items()):
            name = re.sub(r'@\d+$', '', name).lstrip('@')
            address = self.by_name.get(name) or next((a for n, a in self.by_name.items() if re.fullmatch(name + '_[0-9a-f]{6}', n)), None)
            if address is None:
                address = 0x7f000000 + 16 * number
                self.lacking[address] = name
            self.write(place, struct.pack('<I', address))

    def replace_functions(self):
        """Lets each function outside of the network library that native/xnet/console has, too, begin with a jump to that one."""
        for symbol, address in self.where.items():
            theirs = find_address(symbol, ADDRESSES)
            if theirs in REPLACED and address >= PLACE:
                self.write(theirs, b'\xe9' + struct.pack('<i', address - theirs - 5))
        # the header of the program, which the original reads at its fixed place
        self.write(HEADER + 0x118, struct.pack('<I', self.by_name['g_certificate']))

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
                    return 0x7fffffffffffffff, told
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
