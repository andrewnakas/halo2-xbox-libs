"""Runs of the base library: signatures, a check sum with a key. The keys of the console are made up, see BaseKernel."""
import hashlib
import hmac

from base_console import ACCESS_DENIED, INVALID, last_error, run
from base_kernel import OTHER_TITLES, TITLE, made_up_key

NOT_SUPPORTED = 50                                     # an error of Win32
ROAMABLE, LOCAL, PLAIN = 0, 1, 2                       # kinds of signatures: for all consoles, for this one, and without a key


def signature(g, kind, title, *parts):
    """Has the library sign some pieces of data. Returns the signature."""
    handle = g.call('XCalculateSignatureBeginEx', kind, title) if title else g.call('XCalculateSignatureBegin', kind)
    g.expect('there is no signature', handle != INVALID)
    for part in parts:
        g.expect('a piece does not count', g.call('XCalculateSignatureUpdate', handle, part, len(part)) == 0)
    out = g.place(bytes(20))
    g.expect('it has no end', g.call('XCalculateSignatureEnd', handle, out) == 0)
    return g.memory.read(out, 20)


@run
def signatures(g):
    """The game signs what it has saved, in one piece or in several, for all consoles or for this one."""
    data = bytes(range(256)) * 3
    digest = hmac.new(made_up_key('XboxSignatureKey'), data, hashlib.sha1).digest()
    g.expect('for all consoles', signature(g, ROAMABLE, 0, data) == digest)
    g.expect('in pieces', signature(g, ROAMABLE, TITLE, data[:1], data[1:64], data[64:700], data[700:]) == digest)
    local = hmac.new(made_up_key('XboxHDKey'), digest, hashlib.sha1).digest()
    g.expect('for this console', signature(g, LOCAL, 0, data) == local)
    g.expect('without a key', signature(g, PLAIN, 0, data) == hashlib.sha1(data).digest())
    # one of the other titles that the certificate names
    other = hmac.new(made_up_key('XboxAlternateSignatureKeys', 32)[16:], b'shared', hashlib.sha1).digest()
    g.expect('for another title', signature(g, ROAMABLE, OTHER_TITLES[1], b'shared') == other)
    g.expect('for a title that has nothing to do with it',
             g.call('XCalculateSignatureBeginEx', ROAMABLE, 0x12345678) == INVALID and last_error(g) == ACCESS_DENIED)
    g.expect('of no kind', g.call('XCalculateSignatureBegin', 3) == INVALID and last_error(g) == NOT_SUPPORTED)
    sizes = [g.call('XCalculateSignatureGetSize', kind) for kind in (0, 1, 2, 4, 8, 3)]
    g.expect(f'the sizes {sizes}', sizes == [20, 20, 20, 20, 100, 0])


@run
def signatures_at_once(g):
    """Two saved games are signed at the same time, each with its head first and then the rest in large pieces, as the game reads them. A third one is given up
    in the middle, because its file cannot be read to the end."""
    heads, rests = (b'first' * 60, b'second' * 11), (bytes(range(1, 252)) * 300, bytes(range(7, 251)) * 500)
    kinds, piece = (ROAMABLE, LOCAL), 0x8000
    handles = [g.call('XCalculateSignatureBegin', kind) for kind in (*kinds, ROAMABLE)]
    g.expect('there is no signature', INVALID not in handles and len(set(handles)) == 3)
    *games, given_up = handles
    for handle, head in zip((*games, given_up), (*heads, heads[0])):
        g.expect('a head does not count', g.call('XCalculateSignatureUpdate', handle, head, len(head)) == 0)
    for start in range(0, max(map(len, rests)), piece):
        for handle, rest in zip(games, rests):
            part = rest[start:start + piece]
            if part:
                g.expect('a piece does not count', g.call('XCalculateSignatureUpdate', handle, part, len(part)) == 0)
        if start == piece:
            g.expect('it cannot be given up', g.call('XCalculateSignatureEnd', given_up, 0) == 0)
    for handle, kind, head, rest in zip(games, kinds, heads, rests):
        digest = hmac.new(made_up_key('XboxSignatureKey'), head + rest, hashlib.sha1).digest()
        if kind == LOCAL:
            digest = hmac.new(made_up_key('XboxHDKey'), digest, hashlib.sha1).digest()
        out = g.place(bytes(20))
        g.expect('it has no end', g.call('XCalculateSignatureEnd', handle, out) == 0)
        g.expect('it is another signature', g.memory.read(out, 20) == digest)
