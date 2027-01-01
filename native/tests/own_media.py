"""Read the native media drivers' replies in order. Each check describes its own expected values."""
import math
import struct

from beside import block, number
from own_answers import answer


class Difference(Exception):
    pass


def check(test):
    def run(program):
        try:
            test(program)
        except Difference as error:
            return str(error)
        return ''
    return run


def equal(name, actual, expected, tolerance=0):
    if actual == expected:
        return
    if isinstance(expected, int):
        raise Difference(f'{name} expected {expected}, got {actual}')
    if len(actual) != len(expected):
        raise Difference(f'{name} expected {len(expected)} values, got {len(actual)}')
    for i, (a, b) in enumerate(zip(actual, expected)):
        if a != b and (not tolerance or not math.isclose(a, b, abs_tol=tolerance, rel_tol=0)):
            raise Difference(f'{name} at {i} expected {b}, got {a}')


class Reply:
    def __init__(self, program, message):
        self.data = answer(program, message)
        self.at = 0

    def word(self):
        value, = struct.unpack_from('<I', self.data, self.at)
        self.at += 4
        return value

    def block(self):
        size = self.word()
        start = self.at
        self.at += size
        if self.at > len(self.data):
            raise Difference(f'incomplete block at {start}')
        return self.data[start:self.at]

    def done(self):
        equal('unread bytes', len(self.data) - self.at, 0)


def floats(values):
    return struct.pack(f'<{len(values)}f', *values)


def single(part, name, *arguments):
    """Make a single_calls.h request for the WMA or voice driver."""
    message = number(part) + block(name.encode() + b'\0')
    for value in arguments:
        if isinstance(value, bytes):
            message += number(ord('b')) + block(value)
        elif isinstance(value, float):
            message += number(ord('i')) + struct.pack('<f', value)
        else:
            message += number(ord('i')) + number(value)
    return message + number(0)
