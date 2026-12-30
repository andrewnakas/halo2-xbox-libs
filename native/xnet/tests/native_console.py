"""A console as a program of this computer (native/xnet/build.py): its kernel, its driver and its programs are those of native/xnet/console, its
network library is that of src/xnet."""
import struct
import subprocess

NEVER = 0x7fffffffffffffff
MILLISECOND = 10000                         # times are in units of 100 ns, as in the kernel of the console


def setup_record(run, role, mac, first_tick=0, noise=1, date=0, cable_in=True, chip=False):
    """s_console_setup in native/xnet/console/console.h"""
    return struct.pack('<32sqIIIHH6sH', run.encode(), date, role, first_tick, noise, cable_in, chip, mac, 0)


def read_answer(data):
    """What g_outbox has after its size: when the console wants to go on, and what it has told, a list of (kind, time, bytes)."""
    next_time, = struct.unpack_from('<q', data)
    told, at = [], 8
    while at < len(data):
        kind, time, size = struct.unpack_from('<cqI', data, at)
        told.append((kind.decode(), time, bytes(data[at + 13:at + 13 + size])))
        at += 13 + size
    return next_time, told


class NativeConsole:
    """All consoles have these methods. Each returns read_answer()."""

    def __init__(self, program):
        self.process = subprocess.Popen([program], stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def order(self, letter, data):
        self.process.stdin.write(letter + data)
        self.process.stdin.flush()
        head = self.process.stdout.read(4)
        if len(head) < 4:
            raise RuntimeError(f'the console has ended with {self.process.wait()}')
        return read_answer(self.process.stdout.read(struct.unpack('<I', head)[0]))

    def start(self, record):
        return self.order(b'S', record)

    def run(self, time):
        return self.order(b'R', struct.pack('<q', time))

    def receive(self, frame):
        return self.order(b'F', struct.pack('<I', len(frame)) + frame)

    def cable(self, connected):
        return self.order(b'C', struct.pack('<I', connected))

    def data(self, piece):
        """Gives the program that runs something."""
        return self.order(b'D', struct.pack('<I', len(piece)) + piece)

    def close(self):
        self.process.stdin.close()
        self.process.wait()
        self.process.stdout.close()
