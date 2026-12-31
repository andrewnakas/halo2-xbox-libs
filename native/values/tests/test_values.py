"""The reader of native/values with an executable that this test makes up: the header of one, six short sections, and numbers of our own in them. The program is
native/values/program.c. Nothing of the game is needed, and nothing is compared with it: that the lists of the libraries are right show their own tests."""
import concurrent.futures
import os
import shutil
import struct
import subprocess
import tempfile

import build

TIME_LIMIT = 60                        # seconds for a run, also under Wine on a busy PC
BASE, TABLE = 0x10000, 0x200           # where the header lies in memory, and the table of the sections in the header
FIRST_PLACE, ROOM = 0x400, 0x100       # where the first section begins in the file, and how many bytes each has there
SECTIONS = 0x379c60, 0x3873a0, 0x3a0620, 0x3ccfe0, 0x3e0400, 0x4086c0          # k_known_sections in values.c
TEXTS = 0x3e0440, 0x3e0460             # where the texts of the rows lie
IN_MEMORY = {
    0x379c64: bytes([1, 2, 250]),
    0x3873a2: struct.pack('<5H', 10, 20, 30, 40, 50000),
    0x3a0630: struct.pack('<4f', 0.5, -1.25, 3, 1e10),
    0x3ccfe8: struct.pack('<2d', 0.1, -2e-300),
    0x3e0402: b'number',
    TEXTS[0]: b'first\0', TEXTS[1]: b'second one\0',
    # rows as g_rows has them: a byte, a word, two addresses, a number, a byte and a gap. The first address is one of the made-up game: the program keeps its own
    0x4086c0: b''.join(struct.pack('<BxHIIIBxxx', *row) for row in ((5, 500, 0x123456, TEXTS[0], 50000, 55), (6, 600, 0, 0, 60000, 66),
                                                                    (7, 700, 0x123456, TEXTS[1], 70000, 77))),
}
SAID = """bytes 1 2 250
words 10 20 30 40 50000
floats 0.5 -1.25 3 1e+10
doubles 0.10000000000000001 -2.0000000000000001e-300
letters number
row 5 500 7 first 50000 55
row 6 600 0 none 60000 66
row 7 700 7 second one 70000 77
"""


def executable(sections=SECTIONS, base=BASE, count=None, letters=b'XBEH', memory=IN_MEMORY):
    """The bytes of a made-up executable. count: the number of sections that the header names, if it is not the right one."""
    file = bytearray(FIRST_PLACE + ROOM * len(sections))
    file[:4] = letters
    struct.pack_into('<I', file, 0x104, base)
    struct.pack_into('<II', file, 0x11c, len(sections) if count is None else count, base + TABLE)
    for i, address in enumerate(sections):
        struct.pack_into('<5I', file, TABLE + 0x38 * i, 0, address, 2 * ROOM, FIRST_PLACE + ROOM * i, ROOM)
    for address, data in memory.items():
        first = max(section for section in SECTIONS if section <= address)
        i = (sections if first in sections else SECTIONS).index(first)
        place = FIRST_PLACE + ROOM * i + address - first
        file[place:place + len(data)] = data
    return bytes(file)


def other(memory):
    return {**IN_MEMORY, **memory}


GOOD = executable()
# part -> what the program is given, as (the bytes of the file, or None if there is none; a piece of the sentence that it has to say, or None if all is well)
PARTS = {
    'each_kind': [(GOOD, None)],
    'more_sections': [(executable((0x11000, *SECTIONS[::-1], 0x500000)), None)],        # in any order, and with others between them
    'no_file': [(None, 'this file is not there')],
    'no_executable': [(b'', 'this is not the executable of a game'), (GOOD[:0x100], 'this is not the executable of a game'),
                      (executable(letters=b'MZ\0\0'), 'this is not the executable of a game')],
    'another_game': [(executable(base=0x20000), 'the executable of another game.'), (executable(count=0), 'the executable of another game.'),
                     (executable(count=65), 'the executable of another game.')],
    'another_edition': [(executable(tuple(address + 0x20 * (i == moved) for i, address in enumerate(SECTIONS))), 'another edition of this one')
                        for moved in range(len(SECTIONS))],
    'not_complete': [(GOOD[:TABLE + 0x38 * 5], 'this file is not complete'), (GOOD[:FIRST_PLACE], 'or is not complete'), (GOOD[:-ROOM], 'or is not complete')],
    'no_text': [(executable(memory=other({0x4086c0 + 8: struct.pack('<I', 0x600000)})), 'not that of a text')],
}


def play(command, given, wanted):
    """Runs the program with a file. Returns what is wrong, or an empty text."""
    folder = tempfile.mkdtemp(prefix='values-', dir=build.OUT)
    try:
        path = os.path.join(folder, 'default.xbe')
        if given is not None:
            with open(path, 'wb') as file:
                file.write(given)
        before = os.listdir(folder)
        for arguments, environment in (([], path), ([path], '')):                  # named by the environment, or by the program
            done = subprocess.run([*command, *arguments], cwd=folder, env={**os.environ, 'RETAIL_XBE': environment}, capture_output=True, text=True,
                                  timeout=TIME_LIMIT)
            if wanted is None and (done.returncode, done.stdout) != (0, SAID):
                return f'it ends with {done.returncode} and says other things: {done.stdout.strip() or done.stderr.strip()}'
            if wanted is not None and (done.returncode != 1 or wanted not in done.stdout or done.stdout.count('\n') != 1):
                return f'it ends with {done.returncode} and does not say "{wanted}": {done.stdout.strip() or done.stderr.strip()}'
        if os.listdir(folder) != before or given is not None and open(path, 'rb').read() != given:
            return 'it has written a file'
        return ''
    except subprocess.TimeoutExpired:
        return f'it was not done after {TIME_LIMIT} seconds'
    finally:
        shutil.rmtree(folder)


def named_by_nobody(command):
    """Without a path and with an empty variable the sentence says what to do."""
    done = subprocess.run(command, env={**os.environ, 'RETAIL_XBE': ''}, capture_output=True, text=True, timeout=TIME_LIMIT)
    return '' if done.returncode == 1 and 'RETAIL_XBE' in done.stdout else f'it ends with {done.returncode} and says: {done.stdout.strip()}'


class Values:
    unit, parts = 'files', [*PARTS, 'named_by_nobody']

    def run(self, pool, parts, programs, has_original=False):
        """Yields for each part its name, how many files it has, and a dictionary: the build -> (whether it is good, what is to say)."""
        with concurrent.futures.ThreadPoolExecutor(4) as threads:
            waiting = {}
            for part in parts:
                for name, (program, runner) in programs.items():
                    command = [*runner, program]
                    waiting[part, name] = ([threads.submit(named_by_nobody, command)] if part == 'named_by_nobody'
                                           else [threads.submit(play, command, *one) for one in PARTS[part]])
            for part in parts:
                wrong = {name: next(filter(None, (one.result() for one in waiting[part, name])), '') for name in programs}
                yield part, len(PARTS.get(part, 'x')), {name: (not text, text) for name, text in wrong.items()}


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
    ('values/values.c', 'from = packed ? from : round_up(from, largest);', '', 'the gap at the end of a record is not left out'),
    ('values/values.c', 'section->place + ', '', 'values come from the header'),
    ('values/values.c', 'return good ? NULL : g_what_is_wrong;', 'return NULL;', 'a program goes on without its values'),
]
