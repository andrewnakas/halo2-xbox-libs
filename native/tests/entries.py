"""The steps of a run, as a list of entries, and the words for them. The tests of the libraries that ask the kernel or drive a chip write such a list for each
side, compare the two, and print one with `native/run_tests.py --show`. An entry is a tuple that begins with its kind:

    ('call', name, arguments)          what the program calls
    ('result', value)                  what the function has returned
    ('kernel', name, arguments)        the library has called this function of the kernel, of another library or of the game
    ('register', place, value, size)   it has written so many bytes into a register of a chip
    ('memory', address, bytes)         memory that has changed: the variables of the library, what it was given, what belongs to the program
    ('thread', number)                 another thread goes on
    ('time', milliseconds)             so much time has passed since the start
    ('note', text)                     what a chip or a device has seen

A test can have more kinds, for which it has the words itself, as native/d3d8/tests/game.py. What the consoles on a cable send has a list of its own, because
there the time counts: native/xnet/tests/world.py."""
import bisect
import zlib

LONG = 128                                             # bytes of memory that are printed; of more only the check sum is
ON_THE_STACK = 0x5354414b                              # stands for each address on the stack, because these differ from side to side


def value_of(value):
    """An argument or a value of a call: small numbers as they are, others in hexadecimal digits, texts in quotes."""
    if value == ON_THE_STACK:
        return '(on the stack)'
    if isinstance(value, (float, str)):
        return repr(value) if isinstance(value, str) else f'{value:g}'
    return str(value) if -4096 < value < 4096 else f'{value:#x}'


def call_of(name, arguments):
    """A call as it stands in a program. A name that is several words, for something that is no call, stays alone."""
    return f'{name}({", ".join(map(value_of, arguments))})' if arguments or name.isidentifier() else name


class Places:
    """Names of variables. known: name -> address."""

    def __init__(self, known):
        self.names = {address: name for name, address in known.items()}
        self.addresses = sorted(self.names)

    def name(self, address):
        """The variable at this address, or the one before it and the distance from its beginning."""
        first = self.addresses[bisect.bisect(self.addresses, address) - 1]
        return self.names[first] + (f' + {address - first:#x}' if address != first else '')


def words_of(entry, registers=(), places=None):
    """The line for an entry: what the program calls stands at the edge, what comes of it below. registers: the names of registers by their places; places: the
    variables of the executable, which lie below the memory that is given out."""
    kind, *rest = entry
    if kind == 'call':
        return call_of(*rest)
    if kind == 'time':
        return f'after {rest[0]} ms'
    if kind == 'thread':
        return f'thread {rest[0]} goes on'
    if kind == 'kernel':
        return ('    asks for ' if rest[1] or rest[0].isidentifier() else '    calls ') + call_of(*rest)
    if kind == 'register':
        name = dict(registers).get(rest[0])
        return f'    register {rest[0]:06x}{" " + name if name else ""} = {rest[1]:#x}'
    if kind == 'result':
        return f'    returns {value_of(rest[0])}'
    if kind == 'memory':
        address, data = rest
        where = f'in {places.name(address)}' if places and address < 0x590000 else f'at {address:08x}'
        words = ' '.join(f'{int.from_bytes(data[i:i + 4], "little"):x}' for i in range(0, min(len(data), LONG), 4))
        return f'    keeps {where}: {words}' + (f' .., {len(data)} bytes, check sum {zlib.crc32(data):08x}' if len(data) > LONG else '')
    return f'    {rest[0]}'


def first_difference(ours, theirs, words, pair=None):
    """Where two lists differ first, in words, or an empty text. words: gives the lines for an entry. pair: the two entries that count as the first ones,
    if an earlier difference is allowed."""
    for at in range(max(len(ours), len(theirs))):
        a, b = (entries[at] if at < len(entries) else None for entries in (ours, theirs))
        if a == b or pair and (a, b) != pair:
            continue
        if a and b and a[:2] == b[:2] and a[0] == 'memory':              # only what differs
            same = next((i for i in range(0, min(len(a[2]), len(b[2])), 4) if a[2][i:i + 4] != b[2][i:i + 4]), 0)
            a, b = (('memory', entry[1] + same, entry[2][same:same + 32]) for entry in (a, b))
        call = next((entry for entry in reversed(ours[:at + 1]) if entry[0] in ('call', 'time')), None)
        lines = [f'entry {at + 1}' + (f', in {words(call)[0]}' if call else '')]
        for whose, entry in ('it', a), ('the other', b):
            lines += [f'      {whose}: {line.strip()[:400]}' for line in (words(entry) if entry else ['nothing more'])]
        return '\n'.join(lines)
    return ''
