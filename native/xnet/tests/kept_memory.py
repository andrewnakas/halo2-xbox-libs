"""What the consoles tell of the memory that the libraries have: entries of the kind M, see native/xnet/console/kept_memory.cpp. Each has pairs of a place in the
pool and the word that stands there now. The first one of a console has three words instead: where its pool begins, and where its program begins and ends."""
import struct

POOL_SIZE, WHERE = 0x100000, struct.Struct('<3I')
NOT_SET = 0


def pairs_of(data):
    return dict(struct.iter_unpack('<II', data))


class Consoles:
    """Where the pools and the programs of the consoles of one log lie."""

    def __init__(self):
        self.places = {}                               # name of a console -> (pool, beginning of the program, its end)

    def begins(self, name, data):
        """Whether this is the first entry of a console."""
        if len(data) != WHERE.size:
            return False
        self.places[name] = WHERE.unpack(data)
        return True

    def target(self, name, word):
        """Where an address leads to: a place in the pool, or 'the program', or None if the word lies outside both ranges."""
        pool, first, end = self.places[name]
        return word - pool if 0 <= word - pool < POOL_SIZE else 'the program' if first <= word < end else None


def are_left_over(name, x, y, consoles):
    """Checks for one, two or three bytes left from an address. The other bytes must match. High bytes must fit the address ranges in both logs.
    Low bytes must match after subtracting the pool bases."""
    places = [of_log.places[name] for of_log in consoles]
    for bits in 8, 16, 24:
        low = (1 << bits) - 1
        if x & low == y & low and all(any(first >> bits <= word >> bits <= end >> bits for first, end in ((pool, pool + POOL_SIZE), (program, end_of_it)))
                                      for word, (pool, program, end_of_it) in zip((x, y), places)):
            return True
        if x >> bits == y >> bits and (x - y - places[0][0] + places[1][0]) & low == 0:
            return True
    return False


def differs(name, ours, theirs, consoles):
    """Compares two entries of a console. Returns the first difference left after the address checks, or None. Two addresses are equal if both
    lead to the same place of the pool, or both to the program. ours, theirs: the bytes; consoles: those of the two logs."""
    if all([of_log.begins(name, data) for of_log, data in zip(consoles, (ours, theirs))]):
        return None
    a, b = pairs_of(ours), pairs_of(theirs)
    for place in sorted({*a, *b}):
        x, y = a.get(place, NOT_SET), b.get(place, NOT_SET)
        leads_to = [of_log.target(name, word) for of_log, word in zip(consoles, (x, y))]
        if x == y or leads_to[0] is not None and leads_to[0] == leads_to[1]:
            continue
        if not are_left_over(name, x, y, consoles):
            return place
    return None
