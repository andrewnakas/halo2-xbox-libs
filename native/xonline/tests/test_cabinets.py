"""The LZX runs need no online service. Their server sends blocks of a made-up cabinet."""
import hashlib

from consoles import Consoles, Failed, Runs, mac
from packed_file import ALIGNED, PLAIN, VERBATIM, Packer, PackageServer, made_up_file, repeating_file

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


def unpack(t, packer, success=True):
    """Check each frame as well as the file. A refused first frame contributes no bytes."""
    t.name = 'packages'
    t.world.add_machine(PackageServer(mac(88), packer))
    t.console('a')
    t.run(120)
    plain = packer.plain if success else b''
    frames = [f'block {i}: {int(success)}, {len(plain[i * 32768:(i + 1) * 32768])} bytes from {len(data)}'
              for i, data in enumerate(packer.frames)]
    t.expect('a', f'{len(frames)} blocks, the unpacker is ready: 1', *frames,
             'SHA-1 of the whole file: ' + hashlib.sha1(plain).hexdigest(), f'{len(plain)} bytes', 'still in use: 0')


@run
def packages_of_repeats(t):
    """A packed file without long matches, so that the code for them is empty. Behind each block that is not packed the next one goes on with the distances that are
    written in front of its bytes."""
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
def short_package(t):
    """The file ends before the first plain block is complete."""
    packer = Packer(bytes(range(64)), [(PLAIN, 64)], calls=False)
    packer.frames[0] = packer.frames[0][:-16]
    unpack(t, packer, success=False)


TESTS = Consoles('cabinets', run)
