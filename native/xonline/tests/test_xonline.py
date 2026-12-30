"""The unpacker of the online library: files that were packed by LZX are unpacked block by block, as when a download is installed. The files are made up."""
import struct

from beside import AT, Cases, block, cases, number
from packed_file import ALIGNED, FRAME, PLAIN, VERBATIM, Packer, made_up_file

UNPACKER = 0x7994                                      # bytes of s_unpacker


@cases(48)
def packages(o, r, turn):
    """A file with a few of the three kinds of LZX blocks in any order."""
    window = FRAME << turn % 4
    plain = made_up_file(r.randrange(1500, r.choice((5000, window))), edge=r.randbytes(600))
    ends = sorted(r.sample(range(1, len(plain)), r.randrange(5)))
    blocks = [(r.choice((VERBATIM, ALIGNED, PLAIN)), end - start) for start, end in zip((0, *ends), (*ends, len(plain)))]
    packed = Packer(plain, blocks, calls=turn % 3 > 0, window=window).frames

    memory, unpacker, written = o.allocate(window), o.allocate(UNPACKER), o.place(bytes(4))
    this = {'ecx': 0}                                  # these are methods, but they do not look at their object
    results = [('ready', o.call(AT['lzx_init'], memory, window, unpacker, pops=12, registers=this) & 0xff)]
    message = number(window) + number(len(packed))
    for i, data in enumerate(packed):
        size = min(FRAME, len(plain) - i * FRAME)
        source, out = o.place(data + bytes(4)), o.allocate(size)
        good = o.call(AT['lzx_unpack'], unpacker, size, source, len(data), out, written, pops=24, registers=this) & 0xff
        results += [('unpacked', good), ('size', struct.unpack('<I', o.read(written, 4))[0]), ('bytes', o.read(out, size))]
        message += number(size) + block(data)
    if b''.join(value for what, value in results if what == 'bytes') != plain:
        raise ValueError('the original does not give the file back')
    return f'{len(plain)} bytes in {len(blocks)} blocks, window {window:x}', message, results


TESTS = Cases('xonline', [packages])
# source file, a text in it, what stands there instead, and what that does
FAULTS = [
    ('lzx.cpp', 'else if (0 - address <= unpacker->translated_position)', 'else if (0 - address < unpacker->translated_position)',
     'a call of x86 code to the very end of the file goes elsewhere'),
    ('lzx.cpp', 'if (address < unpacker->translated_size)', 'if (address <= unpacker->translated_size)',
     'a number behind the byte of a call counts as one though it is too large'),
    ('lzx_start.cpp', '} while (covered < size);', '} while (covered <= size);', 'the unpacker counts on more kinds of distances than the packer'),
    ('lzx.cpp', 'memcpy((byte *)((size_t)end - k_call_tail)', 'memcpy((byte *)(size_t)(dword)((size_t)end - k_call_tail)',
     'of the address of the last bytes of a block only the lower half is kept', 'x86-64'),
]
