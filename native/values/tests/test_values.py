"""The reader of native/values, with all that a user may name in place of the executable. A good one is made up here: the header of one, six short sections, and
numbers of our own in them. The programs are program.c, which reads these numbers, and executable_check.c, which only looks at the file, in native/values.
Nothing of the game is needed, and nothing is compared with it: that the lists of the libraries are right show their own tests."""
import concurrent.futures
import os
import shutil
import struct
import subprocess
import tempfile

import build

TIME_LIMIT = 60                        # seconds for a run, also under Wine on a busy PC
BASE, TABLE = 0x10000, 0x200           # where the header lies in memory, and the table of the sections in the header
FIRST_PLACE, ROOM = 0x400, 0x100       # earliest start of section data in the file, and bytes per section
SECTIONS = 0x379c60, 0x3873a0, 0x3a0620, 0x3ccfe0, 0x3e0400, 0x4086c0          # k_known_sections in values.c
TEXTS = 0x3e0440, 0x3e0460             # where the texts of the rows lie
IN_MEMORY = {                          # k_bytes and the others in program.c
    0x379c64: bytes([1, 2, 250]),
    0x3873a2: struct.pack('<5H', 10, 20, 30, 40, 50000),
    0x3a0630: struct.pack('<4f', 0.5, -1.25, 3, 1e10),
    0x3ccfe8: struct.pack('<2d', 0.1, -2e-300),
    0x3e0402: b'number',
    TEXTS[0]: b'first\0', TEXTS[1]: b'second one\0',
    0x408700: struct.pack('<BHIBHI', 1, 0x0302, 0x07060504, 8, 0x0a09, 0x0e0d0c0b),
    # rows as g_rows has them: a byte, a gap, a word, two addresses, a number, a byte and a gap. The first address is one of the made-up game, and the program keeps
    # its own
    0x4086c0: b''.join(struct.pack('<BxHIIIBxxx', *row) for row in ((5, 500, 0x123456, TEXTS[0], 50000, 55), (6, 600, 0, 0, 60000, 66),
                                                                    (7, 700, 0x123456, TEXTS[1], 70000, 77))),
}
READ = 'all values have come'
FITS = 'The file passed the layout check. Compare its SHA-256 with README.md to verify the edition.'


def executable(sections=SECTIONS, base=BASE, count=None, letters=b'XBEH', memory=IN_MEMORY):
    """The bytes of a made-up executable. count: the number of sections that the header names, if it is not the right one."""
    data_start = max(FIRST_PLACE, TABLE + 0x38 * len(sections))
    file = bytearray(data_start + ROOM * len(sections))
    file[:4] = letters
    struct.pack_into('<I', file, 0x104, base)
    struct.pack_into('<II', file, 0x11c, len(sections) if count is None else count, base + TABLE)
    for i, address in enumerate(sections):
        struct.pack_into('<5I', file, TABLE + 0x38 * i, 0, address, 2 * ROOM, data_start + ROOM * i, ROOM)
    for address, data in memory.items():
        first = max(section for section in SECTIONS if section <= address)
        i = (sections if first in sections else SECTIONS).index(first)
        place = data_start + ROOM * i + address - first
        file[place:place + len(data)] = data
    return bytes(file)


def text_at_end(room):
    """Leave exactly enough bytes for the last string and its terminator, or one too few."""
    data = bytearray(executable())
    index = SECTIONS.index(0x3e0400)
    size = TEXTS[1] - SECTIONS[index] + room
    struct.pack_into('<I', data, TABLE + index * 0x38 + 16, size)
    return bytes(data)


def table_at_base(address):
    """The layout check accepts a section table at the base address. One byte below it fails."""
    # At file offset zero the first flags spell XBEH. Entry six overlaps the count and table address.
    # Give it no file bytes and put the last required section in entry seven.
    data = bytearray(executable((*SECTIONS[:5], 7, SECTIONS[5])))
    data[:7 * 0x38] = data[TABLE:TABLE + 7 * 0x38]
    data[:4] = b'XBEH'
    struct.pack_into('<I', data, 0x104, BASE)
    struct.pack_into('<4I', data, 0x11c, 7, address, 0, 0)
    return bytes(data)


GOOD = executable()
# The reader accepts up to 64 sections. Put one of the required sections last.
FULL_TABLE = executable((*range(0x11000, 0x11000 + 58 * 4096, 4096), *SECTIONS))
NOT_ONE = 'is not the executable of a game for the console: '
OTHER = 'has a different layout than the libraries expect.'
CUT_OFF = 'is not complete: '
LETTERS = 'my own games', 'für mich', 'мои игры', 'ゲーム'                  # names of folders: with spaces, and in German, Russian and Japanese
DAMAGED = 'is damaged, because it does not have all of g_rows: '


def file(data, name='default.xbe'):
    """A maker: puts a file into a folder and returns its path."""
    def make(folder):
        path = os.path.join(folder, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as out:
            out.write(data)
        return path
    return make


def no_file(folder):
    return os.path.join(folder, 'default.xbe')


def folder_of_the_game(folder):
    return os.path.dirname(file(GOOD)(folder))


def image_of_a_disc(folder):
    """Set the length without writing the contents. The file can be sparse. A program with 32 bits needs an option to open one that is so long."""
    path = file(b'', 'disc.iso')(folder)
    os.truncate(path, 7 << 30)
    return path


def not_for_anybody(folder):
    path = file(GOOD)(folder)
    os.chmod(path, 0)
    return path


# part -> what the program is given, as (a maker, a piece of the sentence that it has to say, or None if all is well)
PARTS = {
    'each_kind': [(file(GOOD), None), (file(text_at_end(len(IN_MEMORY[TEXTS[1]]))), None)],
    'more_sections': [(file(executable((0x11000, *SECTIONS[::-1], 0x500000))), None), (file(FULL_TABLE), None)],         # in any order, and with others between them
    'table_address': [(file(table_at_base(BASE)), None), (file(table_at_base(BASE - 1)), OTHER)],
    'letters': [(file(GOOD, f'{name}/default.xbe'), None) for name in LETTERS],
    'no_file': [(no_file, 'There is no file ')],
    'folder': [(folder_of_the_game, 'is a folder: ')],
    'forbidden': [(not_for_anybody, 'may not be read: ')] if os.geteuid() else [],            # root may read everything
    'no_executable': [(file(b''), NOT_ONE), (file(b'a text\n'), NOT_ONE), (file(executable(letters=b'MZ\0\0')), NOT_ONE), (image_of_a_disc, NOT_ONE)],
    'another_game': [(file(executable(base=0x20000)), OTHER), (file(executable(count=0)), OTHER), (file(executable(count=65)), OTHER)],
    'another_edition': [(file(executable(tuple(address + 0x20 * (i == moved) for i, address in enumerate(SECTIONS)))), OTHER)
                        for moved in range(len(SECTIONS))],
    'not_complete': [(file(GOOD[:length]), CUT_OFF) for length in (0x100, TABLE + 0x38 * 5, FIRST_PLACE, len(GOOD) // 2, len(GOOD) - 1)],
    'no_text': [(file(executable(memory={**IN_MEMORY, 0x4086c0 + 8: struct.pack('<I', 0x600000)})), DAMAGED),
                (file(text_at_end(len(IN_MEMORY[TEXTS[1]]) - 1)), DAMAGED)],
}


def what_is_there(folder):
    """The files and folders in a folder, with their length and the time of the last change."""
    paths = [os.path.join(path, name) for path, folders, files in os.walk(folder) for name in (*folders, *files)]
    return {path: (os.stat(path).st_size, os.stat(path).st_mtime_ns) for path in paths}


def ask(command, named, folder, wanted, good):
    """Runs a program with `named` as the value of RETAIL_XBE. If `wanted` is None it has to say `good` and end with 0; else it has to say one line with
    `wanted` in it and end with 1. Returns what is wrong, or an empty text."""
    done = subprocess.run(command, cwd=folder, env={**os.environ, 'RETAIL_XBE': named}, capture_output=True, encoding='utf-8', timeout=TIME_LIMIT)
    said = done.stdout.strip() or done.stderr.strip()
    if wanted is None:
        return '' if (done.returncode, done.stdout) == (0, good + '\n') else f'it ends with {done.returncode} and does not say that all is well: {said}'
    if done.returncode == 1 and wanted in done.stdout and done.stdout.count('\n') == 1:
        return ''
    return f'it ends with {done.returncode} and does not say "{wanted}": {said}'


def play(command, check, make, wanted):
    """Runs both programs with what `make` puts into a folder: command is program.c, check is executable_check.c. Returns what is wrong, or an empty text."""
    folder = tempfile.mkdtemp(prefix='values-', dir=build.OUT)
    try:
        path = make(folder)
        before = what_is_there(folder)
        questions = [(command, path, wanted, READ), (check, path, None if wanted == DAMAGED else wanted, FITS)]       # the second one reads no values
        if path.isascii() or not command[-1].endswith('.exe'):         # Windows gives `main` only letters of one language
            questions.append(([*command, path], '', wanted, READ))
        wrong = next(filter(None, (ask(program, named, folder, *rest) for program, named, *rest in questions)), '')
        return wrong or ('it has changed a file' if what_is_there(folder) != before else '')
    except subprocess.TimeoutExpired:
        return f'it was not done after {TIME_LIMIT} seconds'
    finally:
        shutil.rmtree(folder)


def named_by_nobody(command):
    """Without a path and with an empty variable the sentence says what to do."""
    return ask(command, '', None, 'set the variable RETAIL_XBE of the environment to the path of its file default.xbe', READ)


def long_name(command):
    """The Linux reader can show 12,287 bytes of a missing path and still has room for the terminator."""
    for length in (12287, 12288):
        path = 'x' * length
        message = 'There is no file ' + 'x' * 12287 + ':'
        if wrong := ask(command, path, build.OUT, message, READ):
            return f'wrong diagnostic for a path of {length} bytes'
    return ''


class Values:
    unit, parts = 'files', [*PARTS, 'named_by_nobody']

    def run(self, pool, parts, programs, has_original=False):
        """Yields for each part its name, how many files it has, and a dictionary: the build -> (whether it is good, what is to say)."""
        with concurrent.futures.ThreadPoolExecutor(4) as threads:
            waiting = {}
            for part in parts:
                for name, (program, runner) in programs.items():
                    place, ending = os.path.dirname(program), os.path.splitext(program)[1]
                    command, check = [*runner, program], [*runner, os.path.join(place, 'executable_check' + ending)]
                    if part == 'named_by_nobody':
                        waiting[part, name] = [threads.submit(named_by_nobody, command)]
                    else:
                        waiting[part, name] = [threads.submit(play, command, check, *one) for one in PARTS[part]]
                    if part == 'no_file' and not ending:
                        waiting[part, name].append(threads.submit(long_name, command))
            for part in parts:
                if part in PARTS and not PARTS[part]:
                    skipped = part == 'forbidden' and os.geteuid() == 0
                    reason = 'skipped because root can read the file' if skipped else 'no files to test'
                    yield part, 0, dict.fromkeys(programs, (skipped, reason))
                    continue
                wrong = {name: next(filter(None, (one.result() for one in waiting[part, name])), '') for name in programs}
                yield part, len(PARTS[part]) if part in PARTS else 1, {name: (not text, text) for name, text in wrong.items()}


TESTS = Values()
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('values/program.c', '0x3a0630)', '0x3a0634)', 'a list names an address that is 4 too large'),
    ('values/program.c', 'g_words, 5,', 'g_words, 4,', 'a list names one number too few'),
    ('values/program.c', 'NUMBERS(float,', 'NUMBERS(double,', 'a list names another type of number'),
    ('values/program.c', '"bwatdb"', '"bwaadb"', 'a list takes the address of a text for that of a variable'),
    ('values/program.c', '"bwatdb"', '"bdatdb"', 'a list names a number of 4 bytes where a record has one of 2'),
    ('values/values.c', '0x379c60, ', '', 'an edition in which the sound library lies elsewhere is taken for the right one'),
    ('values/values.c', '!= k_base ||', '!= k_base && 0 ||', 'a file that lies at another address in memory is taken for the right one'),
    ('values/values.c', 'if (!has_section(&g_sections[i]))', 'if (0)', 'nobody notices that the end of a file is missing'),
    ('values/values.c', 'from = is_packed ? from : round_up(from, largest);', '', 'the gap at the end of a record is not left out'),
    ('values/values.c', 'section->place + before, to', 'before, to', 'values come from the header'),
    ('values/values.c', 'g_values_are_there = wrong == NULL;\n\treturn wrong;', 'return NULL;', 'a program goes on without its values'),
    ('values/open_executable_on_linux.c', 'if (S_ISDIR(found.st_mode))', 'if (0)', 'nobody says that the path is that of a folder'),
    ('values/open_executable_on_windows.cpp', '_wfopen(wide, L"rb")', 'fopen(shown, "rb")', 'Windows does not find a path with letters of another language',
     'x86-64-windows'),
]
