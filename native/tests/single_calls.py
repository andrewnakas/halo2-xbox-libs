"""Calls single functions of a library, in the original and in the native program: see single_calls.h, which has the other side. A test has a table

    SINGLE = {'vector_dot_product': (float, lambda r: [Floats(..), Floats(..), r.randrange(1, 41)]), ...}

of the name of a function, what it returns, and a function that makes its arguments; single_case makes a case of it. An argument is a whole number, a float,
Double or Qword for one of 64 bits, bytes, Floats or Record for an array, whose address the function gets, or Within for a place in an array in front of it. Hidden is an
array that is no argument, and Address puts the address of one into another, for records that hold some. NewAddress says where the function puts one.

Besides the made-up arguments single_case tries some that lie just at a number with which the source of the function compares something, and beside it: see
at_the_borders."""
import functools
import glob
import math
import os
import random
import re
import struct

from beside import AT, ROOT, block, number, original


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


# ---- arguments at the numbers with which the source compares

@functools.lru_cache(None)
def constants():
    """The constants of the headers that are plain numbers, by name."""
    found = {}
    for path in glob.glob(os.path.join(ROOT, 'include', '*.h')):
        with open(path, encoding='utf-8') as file:
            for name, value in re.findall(r'\b(k_\w+)\s*=?\s*(-?(?:0x[0-9a-f]+|\d+\.?\d*))f?\b', file.read()):
                found[name] = value_of(value)
    return found


def value_of(text):
    """A number of the source, or None for anything else."""
    try:
        return int(text, 0)
    except ValueError:
        try:
            return float(text.rstrip('f'))
        except ValueError:
            return None


@functools.lru_cache(None)
def texts_by_address():
    """The source of each function, by its address in the original."""
    found = {}
    for path in glob.glob(os.path.join(ROOT, 'src', '*', '*.c*')):
        with open(path, encoding='utf-8') as file:
            _, *parts = re.split(r'^// @retail 0x([0-9a-f]+)', file.read(), flags=re.M)
        found.update({int(address, 16): text for address, text in zip(parts[::2], parts[1::2])})
    return found


@functools.lru_cache(None)
def borders_of(address):
    """The numbers with which the source of the function at this address compares something."""
    number_or_name = r'(-?\b(?:0x[0-9a-f]+|\d+\.?\d*f?|k_\w+))'
    text, found = texts_by_address().get(address, ''), set()
    for after, before in re.findall(rf'(?:[<>]=?|[!=]=)\s*{number_or_name}|{number_or_name}\s*(?:[<>]=?|[!=]=)', text):
        value = constants().get(after or before, value_of(after or before))
        if value is not None:
            found.add(value)
    return sorted(found)


def ranges_of(make):
    """Between which numbers each argument lies, over many calls: {place: (lowest, highest)}. Left out are records, addresses, and whole numbers that only have a
    few values: nobody says that the function takes one between them."""
    r, found = random.Random(1), {}
    for _ in range(50):
        for place, argument in enumerate(make(r)):
            if type(argument) is Floats:
                found.setdefault(place, set()).update(struct.unpack(f'<{len(argument) // 4}f', argument))
            elif type(argument) in (int, float):
                found.setdefault(place, set()).add(argument)
    return {place: (min(values), max(values)) for place, values in found.items() if len(values) > 5 or any(type(value) is float for value in values)}


def at_the_borders(r, make, address, times):
    """Yields arguments in which one number, by itself or in an array of floats, is one of borders_of, or lies just beside it. It stays between the numbers that
    the function gets otherwise, so that all arguments still fit each other."""
    ranges = ranges_of(make)
    choices = [(place, border) for place, (low, high) in ranges.items() for border in borders_of(address) if low <= border <= high]
    for _ in range(times if choices else 0):
        place, border = r.choice(choices)
        arguments, (low, high) = list(make(r)), ranges[place]
        if type(arguments[place]) is int:
            arguments[place] = int(min(max(border + r.choice((-1, 0, 0, 1)), low), high))
        elif type(arguments[place]) is float:
            arguments[place] = float(border) * r.choice((1, 1, 0.99, 1.01))
        elif type(arguments[place]) is Floats and arguments[place]:
            values = list(struct.unpack(f'<{len(arguments[place]) // 4}f', arguments[place]))
            for _ in range(r.choice((1, 2, 5))):
                values[r.randrange(len(values))] = float(border)
            arguments[place] = Floats(values)
        yield arguments


def single_case(o, r, table, turn, letter, times=12, where=AT, without_borders=()):
    """A case for the function with this number in the table, called some times, and then with arguments at the borders, if there are any. letter: with which the
    program knows such a message; where: see single_call; without_borders: functions whose arguments depend on each other, so that none can change alone."""
    name = list(table)[turn]
    returns, make, *more = table[name]
    usual = [make(r) for _ in range(times)]
    messages, found = zip(*(single_call(o, name, returns, arguments, *more, where=where) for arguments in
                            (*usual, *at_the_borders(r, make, where[name], 0 if name in without_borders else min(4 * times, 200)))))
    return name, b''.join(number(letter) + message for message in messages), sum(found, [])
