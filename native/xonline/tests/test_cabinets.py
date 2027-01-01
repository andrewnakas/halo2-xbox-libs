"""The LZX runs need no online service. Their server sends blocks of a made-up cabinet."""
import hashlib

from consoles import Consoles, Failed, Runs, mac
from packed_file import ALIGNED, FRAME, PLAIN, VERBATIM, Packer, PackageServer, made_up_file, put_lengths, repeating_file

run = Runs()


@run
def packages(t):
    """A packed file, with each kind of block of LZX, is unpacked block by block."""
    plain = made_up_file(5 * 0x8000 + 12345)
    packer = Packer(plain, [(VERBATIM, 40001), (ALIGNED, 30000), (PLAIN, 1001), (VERBATIM, 9), (PLAIN, 50000), (ALIGNED, len(plain) - 121011)], calls=True)
    ways = {(kind, way) for kind in (VERBATIM, ALIGNED) for way in (0, 1, 2, 'far')}
    if ways - packer.used:
        raise Failed(f'the packer has not used all ways to write a distance: {ways - packer.used}')
    unpack(t, packer)


def unpack(t, packer, success=True, distances=None):
    """Every frame counts once. Only a successful frame advances the file position."""
    t.name = 'packages'
    t.world.add_machine(PackageServer(mac(88), packer))
    t.console('a')
    t.run(120)
    plain = packer.plain if success else b''
    frames = []
    for i, data in enumerate(packer.frames):
        end = min(len(plain), (i + 1) * FRAME)
        frames.append(f'block {i}: {int(success)}, {end - i * FRAME} bytes from {len(data)}')
        frames.append(f'frame {i + 1}, position {end}, distances ' + (distances or ''))
    t.expect('a', f'{len(packer.frames)} blocks, the unpacker is ready: 1', 'initial lengths 0 0, error 0, translation size 0', *frames,
             'SHA-1 of the whole file: ' + hashlib.sha1(plain).hexdigest(), f'{len(plain)} bytes', 'still in use: 0')


@run
def packages_of_repeats(t):
    """A repeating file with both short and long matches. After each plain block the next block uses the distances stored before the plain bytes."""
    plain = repeating_file(2 * 0x8000 + 1000)
    packer = Packer(plain, [(VERBATIM, 12000), (PLAIN, 3000), (VERBATIM, 9000), (PLAIN, 2001), (ALIGNED, 20000), (PLAIN, 500), (VERBATIM, len(plain) - 46501)],
                    calls=False)
    unpack(t, packer)


@run
def first_distances(t):
    """All three saved distances start at one. A literal followed by matches can use them in any order."""
    class Repeats(Packer):
        slots = iter((2, 1, 0))

        def slot(self, distance):
            assert distance == 1
            return next(self.slots), 0

    # Each match ends at a block boundary. The new codes must preserve the distance history.
    unpack(t, Repeats(b'x' * 270, [(VERBATIM, 4), (ALIGNED, 9), (VERBATIM, 257)], calls=False))


@run
def plain_distances(t):
    """A plain block stores three little-endian 32-bit distances even if no match uses them."""
    packer = Packer(b'ab', [(PLAIN, 2)], calls=False)
    # The first four bytes hold the stream flag, block type, size and padding.
    fields = bytes.fromhex('01 00 01 00  02 00 00 01  03 01 00 00')
    packer.frames[0] = packer.frames[0][:4] + fields + b'ab'
    unpack(t, packer, distances='65537 16777218 259')


@run
def longest_literals(t):
    """Two 16-bit literal codes can share their first 15 bits. The last bit selects the byte."""
    class Literals(Packer):
        def packed_bytes(self, kind, symbols, main, long, low):
            # 0, 10, 110, ... up to fifteen ones followed by 0 or 1. No matches.
            put_lengths(self.bits, [*range(1, 16), 16, 16] + [0] * 239, self.main[:256])
            put_lengths(self.bits, self.main[256:], self.main[256:])
            put_lengths(self.bits, self.long, self.long)
            self.bits.put(0xfffe, 16)
            self.bits.put(0xffff, 16)
            self.end_of_frame()

    unpack(t, Literals(b'\x0f\x10', [(VERBATIM, 2)], calls=False))


@run
def reserved_block(t):
    """Only LZX block types 1 through 3 carry data. Type zero must fail without writing a byte."""
    packer = Packer(b'ab', [(PLAIN, 2)], calls=False)
    packer.frames[0] = b'\0\0' + packer.frames[0][2:]
    unpack(t, packer, success=False)


@run
def short_package(t):
    """The file ends before the first plain block is complete."""
    packer = Packer(bytes(range(64)), [(PLAIN, 64)], calls=False)
    packer.frames[0] = packer.frames[0][:-16]
    unpack(t, packer, success=False)


TESTS = Consoles('cabinets', run)
