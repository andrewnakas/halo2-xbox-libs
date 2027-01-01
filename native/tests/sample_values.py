"""Startup data for native tests. The file has the header of test_values and one section of our own. Nothing is executable.
Numbers not set here start at zero. Only runs independent of the missing tables may use it."""
import struct

from compare_values import lines_of
from test_values import FIRST_PLACE, SECTIONS, TABLE, executable


def sample():
    """Use the normal reader, including its conversion of addresses and record sizes. The last page holds short strings."""
    base, end = 0x370000, 0x600000
    data = bytearray(executable((*SECTIONS, base), memory={})[:FIRST_PLACE]) + bytearray(end - base)
    for index, address in enumerate((*SECTIONS, base)):
        size = end - base if address == base else 0
        struct.pack_into('<5I', data, TABLE + 0x38 * index, 0, address, size, FIRST_PLACE, size)
    places = {name: address for folder in ('xapilib', 'libcmt', 'crt', 'cabinets', 'dsound', 'xvoice')
              for name, _, _, _, address in lines_of(folder)}
    free = end - 4096

    def text(value):
        nonlocal free
        at = free
        free += len(value) + 1
        assert free <= end
        put(at, value.encode())
        return at

    def put(where, value):
        offset = FIRST_PLACE + (places[where] if isinstance(where, str) else where) - base
        assert FIRST_PLACE <= offset <= len(data) - len(value)
        data[offset:offset + len(value)] = value

    def words(name, *values):
        put(name, struct.pack(f'<{len(values)}I', *values))

    # The disk of native/system/tests/file_system.py and native/pc. OBJECT_STRING counts bytes before the final zero.
    disk = '\\Device\\Harddisk0\\partition'
    paths = {'g_cdrom_device': '\\Device\\CdRom0', 'g_whole_disk': disk + '0', 'g_data_partition': disk + '1\\',
             'g_title_data_directory': disk + '1\\TDATA', 'g_user_data_directory': disk + '1\\UDATA'}
    paths.update({'g_drive_' + letter.lower(): '\\??\\' + letter + ':' for letter in 'DYTUWZN'})
    for name, path in paths.items():
        put(name, struct.pack('<HHI', len(path), len(path) + 1, text(path)))
    put('g_dashboard_partition', b'\\Device\\Harddisk0\\Partition2\\')
    put('g_update_path_format', b'\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s')
    put('g_saved_game_metadata_name', b'\\SaveMeta.xbx')
    put('g_find_all_pattern', b'*')
    words('g_heap_segment_reserve', 1 << 20)
    words('g_heap_segment_commit', 4096)
    words('g_heap_decommit_total_threshold', 65536)
    words('g_heap_decommit_block_threshold', 8192)
    words('g_physical_protections', 4, 4, 4, 4)
    words('g_tls_directory', 0, 0, 0, 0, 0x90, 0)  # space for thread data as in BaseConsole

    # Make the locks used at startup before any thread can ask for another lock (crt_lib.h and locks.cpp).
    for lock in (1, 4, 8, 10, 11, 13, 14):
        words(places['g_locks'] + 8 * lock, 0, 1)
    for index, number in enumerate((252, 255, 18)):
        words(places['g_fatal_messages'] + 8 * index, number, text(f'message {number}'))
    for index, page in enumerate((932, 936, 949, 950)):
        words(places['g_code_pages'] + 60 * index, page)
    words('g_error_numbers', 2, 2, 3, 2, 5, 13, 6, 9, 32, 13, 80, 17, 112, 28)
    put('g_format_table', formats())
    # Mask all six exceptions, keep extended precision and round up or down.
    words('g_ceil_control', 0xb7f)
    words('g_floor_control', 0x77f)
    put('g_powers_of_ten', powers(1))
    put('g_negative_powers_of_ten', powers(-1))

    # The simulated mail codec packs twelve 20 ms frames into one block.
    # At 8 kHz and 625 bytes per second, that is 1920 samples and 150 bytes.
    put('g_speech_rates', struct.pack('<IHH', 8000, 1, 1))
    put('g_rates_8k', struct.pack('<IHH12xH', 5000, 150, 5, 5))
    put('g_layout_8k', struct.pack('<4H', 160, 3, 4, 1))
    words('g_speech_post_filters_8k', 5000, 1)
    words('g_speech_mode_trees_8k', 5000, 1)

    # The distance slots for a 64 KB cabinet window come from the test's own packer.
    from packed_file import EXTRA, FIRST
    put('g_lzx_distance_bits', bytes(EXTRA))
    words('g_lzx_first_distances', *(number & 0xffffffff for number in FIRST))
    put('g_lzx_modulo_17', bytes(range(17)) * 2)
    # Match the two outputs of native/dsound/console/chip.c and the rings and voice lists of dsound_hardware.h and dsound_registers.h.
    words('g_channel_registers', 0x10, 0x70)
    words('g_channel_interrupts', 0x40, 0x10)
    words('g_ring_sizes', 0x2000, 0x4000)
    words('g_list_registers', *range(0x2054, 0x2078, 4))
    for name in ('g_silence_format', 'g_mixing_format'):
        width = 4 if name == 'g_mixing_format' else 2
        put(name, struct.pack('<HHIIHHHH', 1, 1, 48000, 48000 * width, width, 24 if width == 4 else 16, 0, 0))
    words('g_two_channel_volumes', 0, 0, 1, 0)
    words('g_two_channel_mixbins', 2, places['g_two_channel_volumes'])
    return data


def formats():
    """Conversions for the print tests and file names. See FORMAT_CLASS and NEXT_STATE in crt_format.h."""
    table = bytearray(89)
    for kind, letters in enumerate(('%', '0', '123456789*', '-+ #', '.', 'lhIw', 'diuoxXcsSCZefgEG'), 1):
        for letter in letters:
            table[ord(letter) - 32] |= kind
        for state, next_state in enumerate(('10000001', '02235500', '03335500', '02200000', '04440000', '06666660', '07777770')[kind - 1]):
            table[kind * 8 + state] |= int(next_state) << 4
    return table


def powers(sign):
    """Powers for digits 1 through 7 at each octal place through 512, then only digit 1 at 4096. See __multtenpow12 in float_80_bits.cpp."""
    table = bytearray()
    for step in (1, 8, 64, 512, 4096):
        for digit in range(1, 8 if step < 4096 else 2):
            n = 10 ** (step * digit)
            # Scale 10^k or its reciprocal to put the leading one at bit 79.
            if sign > 0:
                exponent = n.bit_length() - 1
                fraction = (n << 79) >> exponent
            else:
                exponent = -n.bit_length()
                fraction = (1 << (79 - exponent)) // n
            # The high 64 bits are rounded. The low word keeps the extra bits.
            table += struct.pack('<HQH', fraction & 0xffff, (fraction + 0x8000) >> 16, exponent + 16383)
    return table
