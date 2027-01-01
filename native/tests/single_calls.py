"""Calls single functions of a library, in the original and in the native program: see single_calls.h, which has the other side. A test has a table

    SINGLE = {'vector_dot_product': (float, lambda r: [Floats(..), Floats(..), r.randrange(1, 41)]), ...}

of the name of a function, what it returns, and a function that makes its arguments; single_case makes a case of it. An argument is a whole number, a float,
Double or Qword for one of 64 bits, bytes, Floats or Record for an array, whose address the function gets, or Within for a place in an array in front of it. Hidden is an
array that is no argument, and Address puts the address of one into another, for records that hold some. NewAddress says where the function puts one."""
import math
import struct

from beside import AT, block, number, original


class Floats(bytes):
    """An array of floats: its numbers are compared as such, and not byte for byte."""

    def __new__(cls, values):
        return super().__new__(cls, struct.pack(f'<{len(values)}f', *values))


class Record(bytes):
    """A record of floats and whole numbers."""


def record_of(size, fields):
    """A record of `size` bytes that is 0 but for some fields: {place: whole number, float or bytes}."""
    data = bytearray(size)
    for place, value in fields.items():
        value = value if isinstance(value, bytes) else packed_float(value) if isinstance(value, float) else number(value)
        data[place:place + len(value)] = value
    return Record(data)


def one_is_missing(r, arguments, places):
    """The arguments as they are, or with 0 for one of the addresses."""
    missing = r.choice((None, *places))
    return [0 if place == missing else argument for place, argument in enumerate(arguments)]


class Double(float):
    pass


class Qword(int):
    pass


class Within(tuple):
    """Within((n, bytes)): the address so many bytes behind the beginning of the n-th array of this call."""


class Hidden(tuple):
    """Hidden((bytes or Floats,))"""


class Address(tuple):
    """Address((n, bytes, m)): so many bytes behind the beginning of the n-th array stands the address of the m-th one. They are counted from 0, with the hidden
    ones. Only for builds in which an address has 32 bits."""


class NewAddress(tuple):
    """NewAddress((n, bytes)): so many bytes behind the beginning of the n-th array the function puts an address, for which 8 bytes have to be there. The
    comparison only asks whether it is one."""


class Named:
    """How much of eax a result of this type fills: the rest is whatever the function has left there."""

    def __init__(self, bits, signed=False):
        self.bits, self.signed = bits, signed

    def read(self, value):
        value &= (1 << self.bits) - 1
        return (value - (1 << self.bits) if self.signed and value >> self.bits - 1 else value) & 0xffffffff


BYTE, SHORT, WORD, NUMBER, POINTER, ROUNDED = Named(8), Named(16, True), Named(16), Named(32), 'pointer', 'rounded'
KINDS = {Floats: 'floats of single functions', Record: 'records of single functions'}          # all others are numbers


def kind_of(data):
    return KINDS.get(type(data), 'numbers of single functions')


def packed_float(value):
    try:
        return struct.pack('<f', value)
    except OverflowError:
        return struct.pack('<f', math.copysign(math.inf, value))


def single_call(o, name, returns, arguments, pops=0, where=AT):
    """Calls a function of the original. Returns the message for the same call of the native one, and what has come of it. returns: None, float, Double, POINTER,
    ROUNDED for a whole number that was rounded, or one of the others above; pops: the bytes of arguments that it takes off the stack itself; where: the addresses
    of the functions."""
    message, given, blocks, addresses, new_addresses = [block(name.encode() + b'\0')], [], [], [], []
    for one in arguments:
        if isinstance(one, Hidden):
            message += [number(ord('h')), block(one[0])]
            blocks.append((o.place(one[0], align=64), one[0]))
        elif isinstance(one, Address):
            message += [number(ord('a')), *map(number, one)]
            addresses.append(blocks[one[0]][0] + one[1])
            o.write(addresses[-1], struct.pack('<I', blocks[one[2]][0]))
        elif isinstance(one, NewAddress):
            message += [number(ord('n')), *map(number, one)]
            new_addresses.append(blocks[one[0]][0] + one[1])
        elif isinstance(one, bytes):
            message += [number(ord('b')), block(one)]
            blocks.append((o.place(one, align=64), one))
            given.append(blocks[-1][0])
        elif isinstance(one, Within):
            message += [number(ord('p')), number(one[0]), number(one[1])]
            given.append(blocks[one[0]][0] + one[1])
        elif isinstance(one, (Double, Qword)):
            data = struct.pack('<d', one) if isinstance(one, Double) else struct.pack('<Q', one & 0xffffffffffffffff)
            message += [number(ord('q')), data]
            given.append(data)
        else:
            data = packed_float(one) if isinstance(one, float) else number(one)
            message += [number(ord('i')), data]
            given.append(data)
    result = o.call(where[name], *given, pops=pops)
    found = []
    if returns in (float, Double):
        value = original.double_of(o.top())
        found = [('floats of single functions', packed_float(value))] if returns is float else [('doubles of single functions', struct.pack('<d', value))]
    elif returns is ROUNDED:
        found = [('rounded results of single functions', result)]
    elif returns is not None:
        found = [('results of single functions', int(result != 0) if returns is POINTER else returns.read(result))]
    for address in addresses:
        o.write(address, bytes(4))
    for address in new_addresses:
        o.write(address, struct.pack('<Q', o.read(address, 4) != bytes(4)))
    for address, data in blocks:
        found.append((kind_of(data), o.read(address, len(data))))
    return b''.join(message) + number(0), found


def single_case(o, r, table, turn, letter, times=12, where=AT):
    """A case for the function with this number in the table, called some times. letter: with which the program knows such a message; where: see single_call."""
    name = list(table)[turn]
    returns, make, *more = table[name]
    messages, found = zip(*(single_call(o, name, returns, make(r), *more, where=where) for _ in range(times)))
    return name, b''.join(number(letter) + message for message in messages), sum(found, [])
