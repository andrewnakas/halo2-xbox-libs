"""The part of the C library that needs the system, on a made-up kernel: files and streams, the heap, the data of each thread, the start and the end of the
program."""
import random

from base_console import BaseConsole, wide
from beside import VARIABLES
from compare_values import run_of_values
from runs import Runs, runs_into
from status import ACCESS_DENIED, IO_DEVICE_ERROR, SUCCESS

RUNS = {}
READ_ONLY, WRITE_ONLY, READ_AND_WRITE, APPEND, CREATE, EMPTY, NEW, AS_TEXT, AS_BYTES = 0, 1, 2, 8, 0x100, 0x200, 0x400, 0x4000, 0x8000      # for _sopen
ALL_MAY = 0x40                                         # others may read and write the file, too
MAY_BE_WRITTEN = 0x180
BEGIN, CURRENT, END = range(3)
BAD_NUMBER = 9                                         # a value of errno
OF_THE_LOCALE = 0xfffffffc                             # in place of the number of a code page
FAILED = 0xffffffff
AT_THE_END = range(20, 60)                             # numbers of functions of the game that run at the end of the program
MAKE_LOCK = 60                                         # and of one that makes the locks
NAMES = ('exit_program', '_amsg_exit', '_msize', '_sopen', '_close', '_read', '_write', '_lseek', '_commit', '_get_osfhandle', '_isatty', '_fcloseall',
         '_flushall', '_errno', '__doserrno', 'malloc', 'free', 'realloc', 'calloc', 'fopen', 'fclose', 'fseek', 'ftell', 'fflush', 'atexit', 'rand', 'srand',
         'time', 'fread', 'fwrite', 'fgets', 'fscanf', 'printf', 'strtok', '_lseek_lk', '_lseeki64_lk', '_chsize_lk', '_setmode_lk', '_setmbcp', '_getptd',
         '_dosmaperr')


class CConsole(BaseConsole):
    leaves_arguments = (*NAMES, 'new', 'delete')
    addresses = {'new': 0x3202bb, 'delete': 0x321379}
    callbacks = {**BaseConsole.callbacks, **{number: 0 for number in AT_THE_END}, MAKE_LOCK: 2}
    without_result = (*BaseConsole.without_result, '_rtinit', '_cinit', 'free', 'delete', 'srand', 'exit_program', '_lock', '_unlock', '_amsg_exit',
                      '_dosmaperr')


def start(g):
    """Starts the base library and the C library. Before that the free memory of the heap gets something else than 0, as in a program that runs for a while: so
    it shows if the library counts on a 0 that it has not written."""
    g.call('XapiInitProcess')
    used = [g.call('malloc', 3000) for _ in range(12)]
    for block in used:
        g.memory.write(block, b'used' * 750)
    for block in used:
        g.call('free', block)
    for name in '_rtinit', '_cinit':
        g.call(name)


run = runs_into(RUNS, begin=start)


def errno(g):
    return g.memory.read32(g.call('_errno'))


def on_disk(g, name):
    return g.kernel.file('\\??\\T:\\' + name)


@run
def heap(g):
    """Memory is asked for, made longer and shorter, and given back, in a random row."""
    r, blocks = random.Random(5), {}
    for _ in range(150):
        what, size = r.random(), r.randrange(r.choice((20, 200, 3000, 30000)))
        if what < 0.35:
            zeros = r.random() < 0.4
            address = g.call('calloc', 4, size) if zeros else g.call('malloc', size)
            size = 4 * size if zeros else size
            g.expect('it is not empty', not zeros or g.memory.read(address, size) == bytes(size))
        elif what < 0.5 and blocks:
            old = r.choice(list(blocks))
            address, kept = g.call('realloc', old, size), blocks.pop(old)[:size]
            if not size:
                g.expect('a block without a length', address == 0)
                continue
            g.expect('its content is lost', g.memory.read(address, len(kept)) == kept)
        elif blocks:
            address = r.choice(list(blocks))
            g.expect('its length', g.call('_msize', address) >= len(blocks.pop(address)))
            g.call('free', address)
            continue
        else:
            continue
        g.expect('there is no memory', address != 0)
        blocks[address] = bytes([r.randrange(1, 100)]) * size
        g.memory.write(address, blocks[address])
    g.call('free', 0)
    g.kernel.rooms = 0
    g.expect('there is memory', g.call('malloc', 0x90000) == 0 == g.call('realloc', 0, 0x90000))


@run
def new_handler(g):
    """Memory for objects. When there is none, the function of the program that is set for that case can free some, or give up."""
    first = g.call('new', 100)
    g.expect('it has no memory', first != 0)
    answers = []

    def handler():
        """The first two times it can do nothing, but asks for another try."""
        answers.append(len(answers) < 3)
        g.kernel.rooms = 0 if len(answers) < 3 else None
        return int(answers[-1])
    g.memory.write32(VARIABLES['g_new_handler'], g.function(AT_THE_END[0], handler))
    g.kernel.rooms = 0
    second = g.call('new', 0x90000)
    g.expect('nobody was asked', second != 0 and answers == [True] * 3)
    g.call('delete', second)
    g.call('delete', first)
    g.call('delete', 0)
    # malloc asks the function only if the program wants that; and when it gives up, there is none
    block = g.call('malloc', 100)
    g.kernel.rooms = 0
    g.expect('malloc has asked', g.call('malloc', 0x90000) == 0 and len(answers) == 3)
    g.memory.write32(VARIABLES['g_malloc_calls_new_handler'], 1)
    for name, *arguments in (('malloc', 0x90000), ('realloc', 0, 0x90000), ('realloc', block, 0x90000), ('calloc', 1, 0x90000)):
        g.kernel.rooms, asked = 0, len(answers)
        g.expect(f'{name} has not asked', g.call(name, *arguments) == 0 and len(answers) == asked + 1)


@run
def heap_kinds(g):
    """A program may choose how malloc rounds the sizes up, and a heap for small blocks, which this one does not have: then all comes from the usual heap."""
    for kind in 1, 3, 0:
        g.memory.write32(VARIABLES['g_heap_kind'], kind)
        for size in 0, 1, 15, 16, 17, 1000:
            blocks = [g.call('malloc', size), g.call('calloc', 1, size), g.call('calloc', size, 3), g.call('realloc', 0, size)]
            for block in blocks:
                g.expect('there is no memory', block != 0)
                g.call('_msize', block)
            blocks[0] = g.call('realloc', blocks[0], size + 1)
            g.expect('it has become shorter', g.call('_msize', blocks[0]) > size)
            for block in blocks:
                g.call('free', block)


@run
def no_memory_left(g):
    """The heap is full up to small pieces, and comes free block by block: each call that needs memory says so, and takes nothing with it."""
    data = g.memory.read32(VARIABLES['g_multibyte_data'])
    g.kernel.rooms, blocks = 0, []
    for size in 0x4000, 0x400, 0x80, 0x10:
        while block := g.call('malloc', size):
            blocks.append(block)
    for count in range(len(blocks)):
        g.memory.write32(data, 1)                      # s_multibyte_data::users: a thread still has the tables, so others need memory of their own
        page, stream = g.call('_setmbcp', 932 + 4 * (count % 2)), g.call('fopen', 'T:\\new.txt', 'w')
        errno(g)
        g.expect('nothing was refused', count or (page, stream) == (FAILED, 0))
        if stream:
            g.call('fclose', stream)
        if page == 0 and stream:
            break
        g.call('free', blocks.pop())


@run
def locks_refused(g):
    """Files and streams each need a lock, and the system cannot make it. The next time it can: then the library finds the function for that anew."""
    function, file, streams = VARIABLES['g_create_lock'], FAILED, []
    for number in range(19):                           # the last ones are streams for which the library has no place from the start
        g.memory.write32(function, g.function(MAKE_LOCK, lambda lock, spins: 0))
        refused = g.call('fopen', f'T:\\{number}.txt', 'w')
        errno(g)
        if not number:
            file = g.call('_sopen', 'T:\\log.txt', CREATE | WRITE_ONLY | AS_BYTES, ALL_MAY, MAY_BE_WRITTEN)
        g.memory.write32(function, 0)
        streams.append(g.call('fopen', f'T:\\{number}.txt', 'w'))
        g.expect('it has a lock', refused == 0 != streams[-1] and file == FAILED)
    g.expect('not all are closed', g.call('_fcloseall') == 19)


@run
def text_with_an_end_mark(g):
    """A text of an older system ends with the character 26. Whoever goes on with it writes in its place."""
    file = g.call('_sopen', 'T:\\old.txt', CREATE | EMPTY | WRITE_ONLY | AS_BYTES, ALL_MAY, MAY_BE_WRITTEN)
    g.call('_write', file, b'one\r\n\x1a', 6)
    g.call('_close', file)
    file = g.call('_sopen', 'T:\\old.txt', READ_AND_WRITE | AS_TEXT, ALL_MAY, 0)
    g.expect('the mark is there', file != FAILED and on_disk(g, 'old.txt') == b'one\r\n')
    g.call('_lseek', file, 0, END)
    g.call('_write', file, b'two\n', 4)
    g.call('_close', file)
    g.expect('another text', on_disk(g, 'old.txt') == b'one\r\ntwo\r\n')
    # one without a mark stays as it is, and so does an empty one
    for text in (b'x', b''):
        file = g.call('_sopen', 'T:\\old.txt', CREATE | EMPTY | WRITE_ONLY | AS_BYTES, ALL_MAY, MAY_BE_WRITTEN)
        g.call('_write', file, text, len(text))
        g.call('_close', file)
        g.call('_close', g.call('_sopen', 'T:\\old.txt', READ_AND_WRITE | AS_TEXT, ALL_MAY, 0))
        g.expect('it was cut', on_disk(g, 'old.txt') == text)


@run
def printed(g):
    """printf writes to the console, which is a stream without a file. For a call it gets a buffer."""
    g.expect('how many letters', g.call('printf', 'number %d, %s, %ls and %5.2f\n', 5, 'a text', wide('wide'), 0, 0x40098000) == 33)
    # strtok divides a text, and remembers for each thread where it is
    text, found = g.place(b'one, two;three\0'), []
    part = g.call('strtok', text, ' ,;')
    while part:
        found.append(g.memory.read(part, 8).split(b'\0')[0])
        part = g.call('strtok', 0, ' ,;')
    g.expect(f'it finds {found}', found == [b'one', b'two', b'three'])


@run
def position_in_a_long_text(g):
    """The position in a text that does not fit into the buffer of its stream: after each line, and after jumps to lines anywhere."""
    r = random.Random(7)
    lines = [bytes(r.randrange(97, 123) for _ in range(r.randrange(80))) for _ in range(400)]
    starts = [0]
    for line in lines:
        starts.append(starts[-1] + len(line) + 2)
    g.kernel.file('\\??\\T:\\long.txt', b''.join(line + b'\r\n' for line in lines))
    stream, room = g.call('fopen', 'T:\\long.txt', 'r'), g.place(bytes(100))

    def read_line(number):
        g.expect('there is no line', g.call('fgets', room, 100, stream) != 0)
        g.expect(f'the line {number}', g.memory.read(room, len(lines[number]) + 2) == lines[number] + b'\n\0')
        found = g.call('ftell', stream)
        g.expect(f'after the line {number} it is at {found}, not at {starts[number + 1]}', found == starts[number + 1])
    for number in range(250):
        read_line(number)
    for _ in range(30):
        number = r.randrange(398)
        way = r.choice((BEGIN, CURRENT, END))
        distance = starts[number] - {BEGIN: 0, CURRENT: g.call('ftell', stream), END: starts[-1]}[way]
        g.expect('it cannot go there', g.call('fseek', stream, distance, way) == 0)
        read_line(number)
        read_line(number + 1)
    g.call('fclose', stream)
    # without line ends the short read after a jump fills all of its 512 bytes
    g.kernel.file('\\??\\T:\\long.txt', b'x' * 9000)
    stream = g.call('fopen', 'T:\\long.txt', 'r')
    for place in 100, 5000, 3, 8800:
        g.call('fseek', stream, place, BEGIN)
        g.call('fread', room, 1, 10, stream)
        g.expect('it is somewhere else', g.call('ftell', stream) == place + 10)
    g.call('fclose', stream)


@run
def binary_files(g):
    """Records are written and read as they are, in small and in large pieces, and one is changed in its place."""
    r = random.Random(6)
    data = bytes(r.randrange(128) for _ in range(20000))
    stream = g.call('fopen', 'T:\\saved.dat', 'w+b')
    at = 0
    for size in (4, 100, 1, 9000, 3000, 7895):
        g.expect('not all is written', g.call('fwrite', data[at:at + size], size, 1, stream) == 1)
        at += size
    g.call('fseek', stream, 5000, BEGIN)
    g.call('fwrite', b'changed!', 8, 1, stream)
    data = data[:5000] + b'changed!' + data[5008:]
    g.call('fseek', stream, 0, BEGIN)
    buffer = g.place(bytes(20010))
    at = 0
    for size in (10, 5000, 1, 14989):
        g.expect('not all is read', g.call('fread', buffer + at, 1, size, stream) == size)
        at += size
    g.expect('it reads something else', g.memory.read(buffer, 20000) == data)
    g.expect('there is more', g.call('fread', buffer, 1, 10, stream) == 0)
    g.expect('how many whole records', g.call('fseek', stream, -10, END) == 0 and g.call('fread', buffer, 4, 5, stream) == 2)
    g.expect('the last bytes', g.memory.read(buffer, 10) == data[-10:])
    g.call('fclose', stream)
    g.expect('the disk has something else', on_disk(g, 'saved.dat') == data)
    # numbers out of a text
    g.kernel.file('\\??\\T:\\numbers.txt', b'12 34\r\n 0x10 five')
    stream, numbers, word = g.call('fopen', 'T:\\numbers.txt', 'rt'), g.place([0, 0, 0]), g.place(bytes(20))
    g.expect('how many', g.call('fscanf', stream, '%d %d %x %s', numbers, numbers + 4, numbers + 8, word) == 4)
    g.expect('which', g.memory.words(numbers, 3) == (12, 34, 16) and g.memory.read(word, 5) == b'five\0')
    g.call('fclose', stream)


@run
def other_ways_to_open(g):
    """What else a file may be opened for: alone or together with others, for a moment only, in order or here and there; and what is no way."""
    alone, no_writer, no_reader = 0x10, 0x20, 0x30                                  # who else may not open the file meanwhile
    here_and_there, in_order, for_a_moment, short_lived = 0x10, 0x20, 0x40, 0x1000
    for flags, share, attributes in (                                               # attributes: 0 makes a file that can only be read
            (CREATE | READ_AND_WRITE, alone, 0), (CREATE | READ_AND_WRITE, no_writer, MAY_BE_WRITTEN), (READ_ONLY | in_order, no_reader, 0),
            (READ_ONLY | here_and_there, ALL_MAY, 0), (CREATE | EMPTY | NEW | WRITE_ONLY, ALL_MAY, MAY_BE_WRITTEN), (WRITE_ONLY | EMPTY, ALL_MAY, 0),
            (CREATE | READ_AND_WRITE | short_lived | for_a_moment, ALL_MAY, MAY_BE_WRITTEN), (CREATE | WRITE_ONLY, ALL_MAY, 0),
            (READ_ONLY, 0x50, 0), (3, ALL_MAY, 0)):                                 # nobody else in no known way; neither for reading nor for writing
        for name in 'T:\\one.dat', f'T:\\{flags:x}.dat':
            file = g.call('_sopen', name, flags | AS_BYTES, share, attributes)
            errno(g)
            if file != FAILED:
                g.call('_write', file, b'data', 4)
                g.call('_close', file)


@run
def letters_that_do_not_go_together(g):
    """Behind the first letter fopen takes others, up to one that does not go with those before it: what follows is left out, and nobody hears of it. Here that
    is a D, which has the file deleted when it is closed, or a b, with which LF stays as it is."""
    stream = g.call('fopen', 'T:\\gone.txt', 'wD')
    g.expect('it is still there', g.call('fclose', stream) == 0 and on_disk(g, 'gone.txt') is None)
    for way in 'w++D', 'wbbD', 'wbtD', 'wttD', 'wccD', 'wcnD', 'wnnD', 'wSSD', 'wSRD', 'wRRD', 'wTTD', 'w?D':
        stream = g.call('fopen', 'T:\\kept.txt', way)
        g.call('fwrite', b'a line\n', 1, 7, stream)
        kept = b'a line\n' if 'bb' in way or 'bt' in way else b'a line\r\n'
        g.expect(f'{way} deletes it', g.call('fclose', stream) == 0 and on_disk(g, 'kept.txt') == kept)
    stream = g.call('fopen', 'T:\\gone.txt', 'w+DDb')
    g.call('fwrite', b'a line\n', 1, 7, stream)
    g.expect('it is no text', g.call('fflush', stream) == 0 and on_disk(g, 'gone.txt') == b'a line\r\n')
    g.call('fclose', stream)


@run
def file_that_does_not_close(g):
    """The system cannot close a file. Who has asked for that is told so, but the number of the file is free all the same."""
    file = g.call('_sopen', 'T:\\log.txt', CREATE | EMPTY | WRITE_ONLY | AS_BYTES, ALL_MAY, MAY_BE_WRITTEN)
    g.refuse_next(IO_DEVICE_ERROR, 'NtClose')
    g.expect('it is closed', g.call('_close', file) == FAILED and g.memory.read32(g.call('__doserrno')) != 0)
    g.expect('its number is not free', g.call('_sopen', 'T:\\other.txt', CREATE | EMPTY | WRITE_ONLY | AS_BYTES, ALL_MAY, MAY_BE_WRITTEN) == file)
    stream = g.call('fopen', 'T:\\notes.txt', 'w')
    g.refuse_next(IO_DEVICE_ERROR, 'NtClose')
    g.expect('the stream is closed', g.call('fclose', stream) == FAILED)


@run
def files_refused(g):
    """A text is written and read by its number and by a stream, and the disk refuses a call, each time a later one."""
    buffer = g.place(bytes(40))

    def work():
        file = g.call('_sopen', 'T:\\log.txt', CREATE | EMPTY | READ_AND_WRITE | AS_TEXT, ALL_MAY, MAY_BE_WRITTEN)
        if file != FAILED:
            for name, *arguments in (('_write', b'one\ntwo\n', 8), ('_commit',), ('_lseek', 0, BEGIN), ('_read', buffer, 20)):
                if g.call(name, file, *arguments) == FAILED:
                    errno(g)
            g.call('_close', file)
        for way in 'w', 'a+', 'r':
            stream = g.call('fopen', 'T:\\notes.txt', way)
            if stream:
                g.call('fwrite', b'a line\n' * 3, 7, 3, stream)
                g.call('fflush', stream)
                g.call('fseek', stream, 0, BEGIN)
                g.call('fgets', buffer, 40, stream)
                g.call('ftell', stream)
                g.call('fflush', stream)
                g.call('fclose', stream)
            errno(g)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, IO_DEVICE_ERROR) > 20)
    g.refuse_each_in_turn(work, ACCESS_DENIED, 'NtReadFile', 'NtWriteFile')
    # all streams are written out with one call, and the disk refuses the first one
    streams = [g.call('fopen', f'T:\\{number}.txt', 'w') for number in range(2)]
    for stream in streams:
        g.call('fwrite', b'more', 1, 4, stream)
    g.refuse_next(IO_DEVICE_ERROR, 'NtWriteFile')
    g.expect('nobody hears of the disk', g.call('fflush', 0) == FAILED and on_disk(g, '1.txt') == b'more')
    for stream in streams:
        g.call('fclose', stream)


@run
def read_piece_by_piece(g):
    """A text is read a few bytes at a time, so that a CR is the last one that comes: then the library looks at the next one, which can be LF or not, or missing."""
    for text in b'a\r\nb\rc\r\r\nd\r', b'\r\n\r\n', b'ab\x1acd', b'\n\r':
        g.kernel.file('\\??\\T:\\old.txt', text)
        for size in 1, 2, 3:
            file, found = g.call('_sopen', 'T:\\old.txt', READ_ONLY | AS_TEXT, ALL_MAY, 0), b''
            for _ in range(12):
                buffer = g.place(bytes(4))
                count = g.call('_read', file, buffer, size)
                found += g.memory.read(buffer, count)
            g.call('_close', file)
            wanted = text.split(b'\x1a')[0].replace(b'\r\n', b'\n')
            g.expect(f'{text} in pieces of {size} is {found}', found == wanted)


@run
def file_without_a_position(g):
    """The library knows files that have no position, such as the other end of a cable, and the console, though it never opens one. What it has read too early of
    these it keeps for the next time."""
    block, without_position, console = g.memory.read32(VARIABLES['g_file_handles']), 8, 0x40
    for kind in without_position, console:
        for text in b'a\r\nb\rc\r\r\nd\r', b'\r\n\r\n', b'ab\x1acd', b'\n\r':
            g.kernel.file('\\??\\T:\\old.txt', text)
            for size in 1, 2, 3:
                file, buffer = g.call('_sopen', 'T:\\old.txt', READ_ONLY | AS_TEXT, ALL_MAY, 0), g.place(bytes(4))
                flags = block + 0x28 * file + 4        # s_file_handle::flags
                g.memory.write(flags, bytes([g.memory.read(flags, 1)[0] | kind]))
                for _ in range(12):
                    g.call('_read', file, buffer, size)
                g.call('_isatty', file)
                g.call('_close', file)


@run
def disk_that_takes_less(g):
    """The system says that all is well and has written less than it got, or nothing: then the disk is full. Only a console may refuse the end mark."""
    for most in 0, 1, 3, 5:
        for way in AS_TEXT, AS_BYTES:
            for console in 0, 0x40:
                file = g.call('_sopen', 'T:\\full.txt', CREATE | EMPTY | WRITE_ONLY | way, ALL_MAY, MAY_BE_WRITTEN)
                flags = g.memory.read32(VARIABLES['g_file_handles']) + 0x28 * file + 4
                g.memory.write(flags, bytes([g.memory.read(flags, 1)[0] | console]))
                g.kernel.write_bytes = lambda opened, place, buffer, size: (SUCCESS, min(size, most))
                for text in b'one\ntwo\n', b'\x1a', b'\n':
                    g.call('_write', file, text, len(text))
                    errno(g)
                    g.memory.read32(g.call('__doserrno'))
                del g.kernel.write_bytes
                g.call('_close', file)


def change_length(g, size, way=AS_BYTES):
    """Opens a file of 8 bytes and changes its length, by an inner function for whoever has locked it. Returns its result and the position after it."""
    g.kernel.file('\\??\\T:\\log.txt', b'one\ntwo\n')
    file = g.call('_sopen', 'T:\\log.txt', READ_AND_WRITE | way, ALL_MAY, 0)
    if file != FAILED:
        g.call('_lseek', file, 3, BEGIN)
        result = g.call('_chsize_lk', file, size)
        errno(g)
        g.call('__doserrno')
        place = g.call('_lseek', file, 0, CURRENT)
        g.call('_write', file, b'\n', 1)
        g.call('_close', file)
        return result, place


@run
def lengths(g):
    """A file is cut or gets zeros at its end, and the position stays."""
    for size in 0, 1, 7, 8, 9, 8 + 0xfff, 8 + 0x1000, 8 + 0x1001, 9000:
        for way in AS_BYTES, AS_TEXT:
            g.expect('the length', change_length(g, size, way) == (0, 3) and len(on_disk(g, 'log.txt')) == max(size, 4 + (way == AS_TEXT)))


@run
def lengths_refused(g):
    """The same, and the disk refuses a call, each time a later one."""
    for size in 4, 20, 9000:
        for answer in IO_DEVICE_ERROR, ACCESS_DENIED:
            g.refuse_each_in_turn(lambda: change_length(g, size), answer)


@run
def files_by_number(g):
    """The calls under the streams: a number stands for an open file."""
    file = g.call('_sopen', 'T:\\log.txt', CREATE | EMPTY | WRITE_ONLY | AS_TEXT, ALL_MAY, MAY_BE_WRITTEN)
    g.expect('its number', file == 3 and g.call('_get_osfhandle', file) not in (0, FAILED))
    g.expect('it is the console', g.call('_isatty', file) == 0 and g.call('_isatty', 1) != 0)
    g.expect('how many', g.call('_write', file, b'one\ntwo\n', 8) == 8 and g.call('_commit', file) == 0 and on_disk(g, 'log.txt') == b'one\r\ntwo\r\n')
    g.expect('where it is', g.call('_lseek', file, 0, CURRENT) == 10 and g.call('_close', file) == 0)
    file = g.call('_sopen', 'T:\\log.txt', APPEND | WRITE_ONLY | AS_BYTES, ALL_MAY, 0)
    g.expect('it is not at the end', g.call('_write', file, b'three\n', 6) == 6 and on_disk(g, 'log.txt') == b'one\r\ntwo\r\nthree\n')
    g.call('_close', file)
    file, buffer = g.call('_sopen', 'T:\\log.txt', READ_ONLY | AS_TEXT, ALL_MAY, 0), g.place(bytes(20))
    g.expect('it reads something else', g.call('_read', file, buffer, 20) == 14 and g.memory.read(buffer, 14) == b'one\ntwo\nthree\n')
    g.expect('it can be written', g.call('_write', file, b'no', 2) == FAILED and errno(g) == BAD_NUMBER)
    g.call('_close', file)
    for name, *arguments in (('_read', buffer, 1), ('_write', buffer, 1), ('_lseek', 0, BEGIN), ('_close',)):
        g.expect(f'{name} takes a closed file', g.call(name, file, *arguments) == FAILED and errno(g) == BAD_NUMBER)
    g.expect('a closed file has a position', g.call('_lseek_lk', file, 0, BEGIN) == FAILED and errno(g) == BAD_NUMBER)


@run
def error_numbers(g):
    """Each error of the system becomes one of C: those of a table, two ranges of others, and one number for all the rest."""
    for error in (*range(210), 214, 215, 216, 1815, 1816, 1817, 0xffffffff):
        g.call('_dosmaperr', error)
        errno(g)


@run
def places_and_ways(g):
    """Two inner functions, for whoever has locked the file: one goes to a place that has 64 bits, the other one changes whether a file is a text."""
    file = g.call('_sopen', 'T:\\log.txt', CREATE | EMPTY | READ_AND_WRITE | AS_TEXT, ALL_MAY, MAY_BE_WRITTEN)
    g.expect('it was no text', g.call('_setmode_lk', file, AS_BYTES) == AS_TEXT and g.call('_write', file, b'one\n', 4) == 4)
    g.expect('it was a text', g.call('_setmode_lk', file, AS_TEXT) == AS_BYTES and g.call('_write', file, b'two\n', 4) == 4)
    g.expect('that is a way', g.call('_setmode_lk', file, 5) == FAILED and errno(g) != 0)
    g.expect('another text', on_disk(g, 'log.txt') == b'one\ntwo\r\n')
    for place, origin, wanted in ((-3, END, 6), (1, CURRENT, 7), (2, BEGIN, 2), (1 << 33, BEGIN, 0), (-1, BEGIN, FAILED)):
        g.expect(f'{place} from {origin} on', g.call('_lseeki64_lk', file, place & 0xffffffff, place >> 32 & 0xffffffff, origin) == wanted)
    g.call('_close', file)
    g.expect('it takes a closed file', g.call('_lseeki64_lk', file, 0, 0, BEGIN) == FAILED and errno(g) == BAD_NUMBER)


@run
def long_texts(g):
    """A text goes to the disk in pieces, and becomes longer on the way: each LF gets a CR in front."""
    r = random.Random(7)
    for size in 1023, 1024, 1025, 5000, 9000:
        text = bytes(r.choice(b'ab\n') for _ in range(size))
        file = g.call('_sopen', 'T:\\long.txt', CREATE | EMPTY | WRITE_ONLY | AS_TEXT, ALL_MAY, MAY_BE_WRITTEN)
        g.expect('how many', g.call('_write', file, text, size) == size)
        g.call('_close', file)
        g.expect('another text', on_disk(g, 'long.txt') == text.replace(b'\n', b'\r\n'))


@run
def changed_in_its_place(g):
    """A file that is there is opened for both, and written at once, before anything is read of it."""
    buffer = g.place(bytes(20))
    for way in 'r+b', 'r+', 'a+b', 'w+b':
        g.kernel.file('\\??\\T:\\old.txt', b'one two three')
        stream = g.call('fopen', 'T:\\old.txt', way)
        g.expect('it is not written', g.call('fwrite', b'ONE', 1, 3, stream) == 3 and g.call('fseek', stream, 0, BEGIN) == 0)
        count = g.call('fread', buffer, 1, 20, stream)
        g.expect(f'{way}: something else', g.memory.read(buffer, count) == {'a': b'one two threeONE', 'r': b'ONE two three', 'w': b'ONE'}[way[0]])
        g.expect('it does not close', g.call('fclose', stream) == 0)


@run
def languages(g):
    """The tables of the characters for each code page that the library knows, for one that it does not know, and for that of the locale. Two threads that began
    before still have the tables of their time."""
    def work(me):
        yield '_errno',
        yield 'Sleep', 20 * me
    start = g.function(1, work)
    for i, page in enumerate((932, 936, 949, 950, 932, 932, 1, OF_THE_LOCALE, 0, 936)):
        if i in (1, 3):
            g.call('CreateThread', 0, 0, start, i, 0, 0)
            g.wait(5)
        g.expect(f'the page {page}', g.call('_setmbcp', page) == (0 if page != 1 else FAILED))
    g.wait(100)
    g.call('_setmbcp', 949)


@run
def many_streams(g):
    """More streams than the first table has room for. One call closes all that remain."""
    streams = [g.call('fopen', f'T:\\{number}.txt', 'w') for number in range(40)]
    g.expect('one is missing', 0 not in streams and len(set(streams)) == 40)
    for number, stream in enumerate(streams):
        g.call('fwrite', str(number).encode(), 1, len(str(number)), stream)
    g.expect('how many are written out', g.call('_flushall') >= 40 and on_disk(g, '39.txt') == b'39')
    # those that were written last go to the disk, and those that were read last stay as they are
    for stream in streams[:3]:
        g.call('fwrite', b'more', 1, 4, stream)
    reading = g.call('fopen', 'T:\\5.txt', 'r+')
    g.call('fread', g.place(bytes(4)), 1, 1, reading)
    g.expect('it is not written', g.call('fflush', 0) == 0 and on_disk(g, '2.txt') == b'2more')
    g.call('fclose', reading)
    g.call('fclose', streams.pop(7))
    g.expect('the free place is not taken', g.call('fopen', 'T:\\again.txt', 'w') != 0)
    g.expect('how many were closed', g.call('_fcloseall') == 40)


@run
def threads(g):
    """Each thread has an errno and random numbers of its own, and what it had goes when it ends. The first thread begins as if srand(0) had been called, all
    others as if with 1."""
    numbers = {}

    def work(me):
        if me > 1:
            yield 'srand', me
        mine = numbers[me] = []
        for _ in range(3):
            mine.append((yield 'rand',))
            yield 'Sleep', me
        yield '_close', 1000
        mine.append(g.memory.read32((yield '_errno',)))
    start = g.function(1, work)
    first = [g.call('rand') for _ in range(3)]
    for me in (1, 2):
        g.call('CreateThread', 0, 0, start, me, 0, 0)
    g.wait(50)
    g.expect(f'the numbers are {first}', first == [38, 7719, 21238])
    g.expect(f'the threads have {numbers}', numbers[1] == [41, 18467, 6334, BAD_NUMBER] and numbers[2] == [45, 29216, 24198, BAD_NUMBER])
    g.expect('the errno of another thread', errno(g) == 0 and g.call('rand') == 2437)


@run
def end_of_a_thread(g):
    """What the library keeps for a thread goes with it: buffers for which it has places, though nothing here fills them, and a table of its own."""
    places, blocks = (0x24, 0x2c, 0x34, 0x3c, 0x44, 0x48, 0x54), []                 # the buffers and the exception_actions of s_thread_data

    def work(me):
        data = yield '_getptd',
        for place in places[me - 1::2]:
            blocks.append((yield 'malloc', 100))
            g.memory.write32(data + place, blocks[-1])
    start = g.function(1, work)
    for me in 1, 2:
        g.call('CreateThread', 0, 0, start, me, 0, 0)
        g.wait(50)
    g.expect('there was no memory', len(blocks) == len(places) and 0 not in blocks)


@run
def clock(g):
    """The seconds since 1970, by the clock of the console."""
    out = g.place([0])
    g.wait(2000)
    g.expect('the time', g.call('time', out) == g.memory.read32(out) == (g.kernel.now - 116444736000000000) // 10000000)


@run
def end(g):
    """The end of the program: functions that were registered for it run, the last one first, and what the streams still hold goes to the disk."""
    order = []
    for number in AT_THE_END:
        g.expect('it is not taken', g.call('atexit', g.function(number, lambda number=number: order.append(number))) == 0)
    g.call('fwrite', b'not yet on the disk', 1, 19, g.call('fopen', 'T:\\last.txt', 'w'))
    g.call('exit_program', 0, 1)                       # 1: comes back, instead of stopping the console
    g.expect(f'the order is {order}', order == list(AT_THE_END)[::-1])
    g.expect('it is lost', on_disk(g, 'last.txt') == b'not yet on the disk')


@run
def fatal_error(g):
    """The library cannot go on: it tells the debugger why, and the console stops."""
    g.call('_amsg_exit', 18)
    g.expect('it goes on', g.restarts)


@run
def fatal_error_without_a_text(g):
    """The same for a number that has no text. The program hears of it first."""
    heard = []
    g.memory.write32(VARIABLES['g_message_hook'], g.function(AT_THE_END[0], lambda: heard.append(1)))
    g.call('_amsg_exit', 1000)
    g.expect('it goes on', g.restarts and heard)


run(run_of_values('crt', 'libcmt', 'xapilib'), start=False)
TESTS = Runs('crt', RUNS, CConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('heap.cpp', 'if (g_new_handler == 0 || g_new_handler(size) == 0)', 'if (g_new_handler == 0 || g_new_handler(size) != 0)',
     'there is no other try for memory when the handler asks for one'),
    ('files.cpp', '\t\t_lseek_lk(file, size, SEEK_SET);', '\t\t_lseek_lk(file, size + 1, SEEK_SET);', 'the end mark of an old text stays'),
    ('random_numbers.cpp', 'k_random_step = 2531011', 'k_random_step = 2531013', 'the random numbers are others'),
    ('stream_position.cpp', 'position -= buffered;', 'position -= buffered + 1;', 'a text that is read stands one character further in front than it says'),
    ('program_end.cpp', 'while (--g_exit_functions_end >= g_exit_functions)', 'while (--g_exit_functions_end > g_exit_functions)',
     'the function that was registered first does not run'),
    ('stream_position.cpp', '\t\t\t\t\t\tbuffered = stream->_bufsiz;', '\t\t\t\t\t\tbuffered = stream->_cnt;',
     'in the middle of a long text a stream stands further behind than it says'),
    ('streams.cpp', 'for (i = k_standard_streams; i < g_stream_count; i++)\n\t\t{\n\t\t\tif (g_streams[i] != 0)',
     'for (i = k_standard_streams + 1; i < g_stream_count; i++)\n\t\t{\n\t\t\tif (g_streams[i] != 0)',
     'one stream is left open when all are closed'),
    ('streams.cpp', "case 'b':                  // binary\n\t\t\tif (open_flags & (_O_TEXT | _O_BINARY))", "case 'b':                  // binary\n\t\t\tif (0)",
     'fopen takes letters behind a b that does not go with those before it'),
    ('streams.cpp', "case 'c':                  // fflush goes on to the disk (_stream_commit)\n\t\t\tif (commit_given)",
     "case 'c':                  // fflush goes on to the disk (_stream_commit)\n\t\t\tif (0)", 'the same behind a second c'),
    ('streams.cpp', 'if (open_flags & _O_SHORT_LIVED)', 'if (0)', 'the same behind a second T'),
    ('files.cpp', '\tif (os_error)\n\t{\n\t\t_dosmaperr(os_error);\n\t\treturn -1;\n\t}\n\treturn 0;\n}\n\n// Closes a file.',
     '\treturn 0;\n}\n\n// Closes a file.', 'nobody hears that a file could not be closed'),
    ('crt/from_executable.cpp', 'g_error_numbers, 90,', 'g_error_numbers, 60,', 'the last errors of the system have no errno'),
    ('crt/from_executable.cpp', 'g_locks, 36, 0x4625e0', 'g_locks, 36, 0x4625e8', 'each lock is made when the next one should be'),
    ('crt/from_executable.cpp', '"dda"', '"wda"', 'half of the number of each exception is read'),
    ('files.cpp', 'share = 0;', 'share = FILE_SHARE_READ;', 'others may read a file that somebody has opened alone'),
    ('stream_data.cpp', 'stream->_flag |= stream->_cnt ? _IOERR : _IOEOF;', 'stream->_flag |= _IOEOF;',
     'a stream takes a disk that is not there for the end of the file'),
]
