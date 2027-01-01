"""A console as a program of this computer (native/build.py): its kernel is that of native/console, its driver that of
native/xnet/console, its programs those of native/xnet/programs, and its network library that of src/xnet."""
import select
import struct
import subprocess

NEVER = 0x7fffffffffffffff
MILLISECOND = 10000                         # times are in units of 100 ns, as in the kernel of the console
TIME_LIMIT = 100                            # seconds to wait for each part of an answer
ENTRY = struct.Struct('<cqI')               # the head of an entry in g_outbox: kind, time, size


def setup_record(run, role, mac, first_tick=0, noise=1, date=0, cable_in=True, chip=False, memory_refused=0, disk_delay=0, disk_refused=0):
    """s_console_setup in native/xnet/console/console.h"""
    return struct.pack('<32sqIIIHH6sHIIII', run.encode(), date, role, first_tick, noise, cable_in, chip, mac, 0, memory_refused, disk_delay, disk_refused, 0)


def read_answer(data):
    """What g_outbox has after its size: when the console wants to go on, and what it has told, a list of (kind, time, bytes)."""
    next_time, = struct.unpack_from('<q', data)
    told, at = [], 8
    while at < len(data):
        kind, time, size = ENTRY.unpack_from(data, at)
        at += ENTRY.size
        if at + size > len(data):
            raise RuntimeError(f'incomplete console entry at byte {at - ENTRY.size}')
        told.append((kind.decode(), time, bytes(data[at:at + size])))
        at += size
    return next_time, told


class NativeConsole:
    """The five orders shared by the consoles return the result of read_answer(). command: the program of a build, and in front of it what runs it."""

    def __init__(self, command):
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)

    def take(self, size):
        """Read exactly size bytes from the program."""
        data = b''
        while len(data) < size:
            if not select.select([self.process.stdout], [], [], TIME_LIMIT)[0]:
                self.process.kill()
                raise RuntimeError(f'the console calculates for {TIME_LIMIT} seconds')
            part = self.process.stdout.read(size - len(data))
            if not part:
                raise RuntimeError(f'the console ended with {self.process.wait()} after {len(data)} of {size} bytes')
            data += part
        return data

    def order(self, letter, data):
        try:
            rest = memoryview(letter + data)
            while rest:                                # a pipe may take only a part of it
                rest = rest[self.process.stdin.write(rest):]
        except BrokenPipeError:                        # still check for an answer in the output pipe
            pass
        head = self.take(4)
        return read_answer(self.take(struct.unpack('<I', head)[0]))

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
        try:
            self.process.stdin.close()
        except BrokenPipeError:                        # what it never read goes with it
            pass
        self.process.wait()
        self.process.stdout.close()
