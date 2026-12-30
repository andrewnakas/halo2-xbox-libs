"""The example of native/pc, as its user sees it: on the clock, the disk and the threads of this PC, so there is nothing to compare it with. Each part starts
the program, and looks at what it prints and at its files."""
import concurrent.futures
import contextlib
import os
import re
import shutil
import signal
import socket
import subprocess
import tempfile
import time

import build

TIME_LIMIT = 15                                        # seconds for one run, which takes one to two
AT_ONCE = 4                                            # programs that run at the same time. Those with a cable come one after the other, see the_cable
LATE = 250                                             # milliseconds: a PC that is busy with other things may be so late
DATA = 'partition1/data of titles', 'partition1/saved games'      # the folders for the drives T: and U: of all programs
LOCAL = '0100007F'                                     # 127.0.0.1 in /proc/net/udp
PORTS = 47001, 47002                                   # of the two ends of the cable: k_first_port in devices.cpp
PORT_OF_THE_LOCK = 47000                               # who has this one may use the other two
OF_THE_PAGE = os.path.join(build.OUT, 'of_the_page')   # the programs that stand in docs/NATIVE_PC.md


class Wrong(Exception):
    """What is not as it has to be."""


def expect(wrong, good):
    if not good:
        raise Wrong(wrong)


@contextlib.contextmanager
def started(command, *arguments):
    """A program that runs. At the end it is stopped if it has not ended, so that none goes on that waits for ever."""
    with subprocess.Popen([*command, *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as process:
        try:
            yield process
        finally:
            process.kill()


def played(command, *arguments):
    """Runs a program to its end. Returns its exit code, what it has printed, and its log."""
    with started(command, *arguments) as process:
        printed, log = process.communicate(timeout=TIME_LIMIT)
        return process.returncode, printed, log


def look_at(code, said, log, folder, heard=None):
    """Looks at what a program that has ended has said and done. code, said, log: as `played` returns them."""
    expect(f'it ends with {code}: {(said + log).strip()}', code == 0 and said.endswith('all is well\n'))
    waited = [int(number) for number in re.findall(r'after (\d+) ms', said)]
    expect(f'it has waited {waited} ms', len(waited) == 2 and all(0 <= found - wanted < LATE for found, wanted in zip(waited, (50, 100))))
    left = re.search(r'left: (.*)', said)[1]
    expect(f'something is left: {left}', re.findall(r'-?\d+', left) == ['0'] * 7)
    expect('it has heard something else', re.findall(r'heard: (.*)', said) == ([heard] if heard else []))
    with open(os.path.join(folder, DATA[1], '50430002', 'hero.sav'), 'rb') as file:
        expect('the file has another content', file.read() == b'The hero is in the third room.\0')


@contextlib.contextmanager
def the_cable():
    """There is one cable on this PC, and all programs that use it have the same two ports: so one test after the other has it, also those of another copy of
    this project."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as lock:
        while True:
            try:
                lock.bind(('127.0.0.1', PORT_OF_THE_LOCK))
                break
            except OSError:                            # another test has it
                time.sleep(0.05)
        yield


def alone(command, folder):
    """One console without a cable, twice: the second time the drives are there already."""
    for _ in range(2):
        look_at(*played(command, folder), folder)


def two_consoles(command, folder, second=None):
    """Two consoles talk with each other, and with nobody else: their sockets on this PC have both ends at 127.0.0.1. second: the program of the second one
    if it is not the same."""
    folders = [os.path.join(folder, str(number)) for number in (1, 2)]
    for path in folders:
        os.mkdir(path)
    with the_cable(), started(command, folders[0], '1') as one, started(second or command, folders[1], '2') as two:
        consoles, sockets, end = (one, two), {}, time.time() + TIME_LIMIT
        while any(console.poll() is None for console in consoles) and len(sockets) < 2 and time.time() < end:
            with open('/proc/net/udp', encoding='ascii') as file:
                for own, other in re.findall(r'^\s*\d+: (\S+) (\S+)', file.read(), re.M):
                    if int(own.split(':')[1], 16) in PORTS and not other.startswith('00000000'):       # else it is not connected yet
                        sockets[own] = other
            time.sleep(0.01)
        said = [console.communicate(timeout=max(end - time.time(), 0.1)) for console in consoles]
    for i, console in enumerate(consoles):
        look_at(console.returncode, *said[i], folders[i], f'hello from console {2 - i}')
    ends = [f'{LOCAL}:{port:04X}' for port in PORTS]
    expect(f'the sockets are {sockets}', sockets == dict(zip(ends, ends[::-1])))


def two_builds(command, folder):
    """The second console is the build for x86 with 32 bits: what goes through the cable is the same for each processor."""
    two_consoles(command, folder, [build.build_to_compare_with('pc')])


def end_of_the_cable_is_taken(command, folder):
    """A second program that wants to be the same console says so and stops."""
    with the_cable(), started(command, folder, '1') as first:
        while not os.path.exists(os.path.join(folder, DATA[1], '50430002')) and first.poll() is None:
            time.sleep(0.01)                           # when it is there the first one has its end of the cable
        code, _, log = played(command, folder, '1')
    expect(f'it ends with {code}: {log}', code == 1 and 'STOPPED: another program has the end of the cable of this console, number, 1' in log)


def usage(command, folder):
    """Without a folder, or as a third console, the program says how it is used."""
    for more in ([], [folder, '3']):
        code, _, log = played(command, *more)
        expect(f'it ends with {code}: {log}', code == 2 and 'FOLDER [NUMBER]' in log and not os.listdir(folder))


def no_folder(command, folder):
    """Where no folder can be made the program says so and stops."""
    file = os.path.join(folder, 'file')
    with open(file, 'w', encoding='ascii'):
        pass
    code, _, log = played(command, file)
    expect(f'it ends with {code}: {log}', code == 1 and 'STOPPED: the drives of the console cannot be made in ' in log)


def program_of_the_page(command, folder):
    """The program that stands in docs/NATIVE_PC.md, in place of the example, does what the page says."""
    code, said, log = played(command, folder)
    with open(os.path.join(folder, DATA[0], '12340001', 'hello.txt'), encoding='ascii') as file:
        expect(f'it says {said + log}', (code, said, file.read()) == (0, '17 bytes\n', 'Hello from a PC.\n'))


def in_another_program(command, folder):
    """The same program in one that is there already, as the page says. That one goes on with its own memory and its own thread meanwhile."""
    code, said, log = played(command)                  # it has the name of the folder in it
    with open(os.path.join(os.path.dirname(command[-1]), 'drives', DATA[0], '12340001', 'hello.txt'), encoding='ascii') as file:
        expect(f'it says {said + log}', (code, said, file.read()) == (0, '17 bytes\n', 'Hello from a PC.\n'))


PARTS = {'alone': alone, 'two_consoles': two_consoles, 'two_builds': two_builds, 'end_of_the_cable_is_taken': end_of_the_cable_is_taken,
         'usage': usage, 'no_folder': no_folder, 'program_of_the_page': program_of_the_page,
         'in_another_program': in_another_program}


def write_programs_of_the_page(folder=OF_THE_PAGE, changes=()):
    """Writes the two programs that stand in docs/NATIVE_PC.md into a folder of their own. Returns the page, with the names of that folder. changes: pairs, what
    stands there and what takes its place."""
    with open(os.path.join(build.ROOT, 'docs', 'NATIVE_PC.md'), encoding='utf-8') as file:
        page = re.sub(r'\b(my|build)/(?!native/)', folder + '/', file.read())
    for old, new in changes:
        page = page.replace(old, new)
    for path, text in re.findall(r'```cpp\n(?=// (\S+)\n)(.*?)```', page, re.S):
        build.write_if_new(path, text)
    return page


def build_program_of_the_page(processor, compiler):
    write_programs_of_the_page()
    return build.build('pc', processor, compiler, ['-DOF_THE_PAGE'],         # nobody reads that word: it gives the result a folder of its own
                       own_files=[os.path.join(OF_THE_PAGE, 'hello.cpp')])


def build_in_another_program(processor, compiler):
    """Runs the commands of the page that put its program into one that is there already, with what the page says for this build: the words of its table, and
    below that the type of a number on Linux with 64 bits, and the end of the second command for Windows."""
    build.build('pc', processor, compiler)             # the libraries
    kind, on_windows = f'{processor}-{compiler}', build.system_of(processor) == 'windows'
    folder = f'{OF_THE_PAGE}_{kind}'
    longer = build.has_64_bits(processor) and not on_windows
    page = write_programs_of_the_page(folder, [('unsigned long console_number', 'unsigned int console_number')] if longer else [])
    commands = re.search(r'^clang\+\+.*?(?=^' + re.escape(folder) + '/old )', page, re.S | re.M)[0]
    if kind != 'x86-32-clang':
        head, *rows = [re.findall('`([^`]*)`', line) for line in re.findall(r'^\| `(?:native/build.py pc|--).*', page, re.M)]
        for old, new in zip(head[1:], next(row for row in rows if row[-1] == kind)[1:]):
            commands = commands.replace(old, new)
    if on_windows:
        new, old = re.search(r'the second command ends with\s`([^`]*)` in place of `([^`]*)`', page).groups()
        commands = commands.replace(old, new)
    shutil.rmtree(os.path.join(folder, 'drives'), ignore_errors=True)
    done = subprocess.run(['bash', '-e', '-c', commands], cwd=build.ROOT, capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(f'the commands of docs/NATIVE_PC.md for a program that is there already do not work for {kind}: {done.stderr[:3000]}')
    return os.path.join(folder, 'old' + build.suffix(processor))


# parts for which another program is built
BUILT_FOR = {'program_of_the_page': build_program_of_the_page, 'in_another_program': build_in_another_program}


def builds_for(name, kinds):
    """The builds for which such a part is played. For the program of the page one is enough, because it is a matter of the source. For the one that is there
    already the page has commands for each build; those for Windows with 32 bits need a package that nothing else here needs. In a search for faults there are
    none: the fault is in the program of the other parts."""
    if 'right' in kinds:                               # so run_tests.py names the program without the fault
        return []
    return [kind for kind in kinds if kind != 'x86-32-windows'] if name == 'in_another_program' else kinds[:1]


def play(name, command):
    """Plays a part. Returns what is wrong, or an empty text."""
    folder = tempfile.mkdtemp(prefix='example-', dir=build.OUT)
    try:
        PARTS[name](command, folder)
        return ''
    except (Wrong, OSError, subprocess.TimeoutExpired) as error:
        return str(error)
    finally:
        shutil.rmtree(folder)


def processor_and_compiler(kind):
    """What a build is made for and with: x86-32-gcc, for example. That for Windows has only the processor in its name."""
    return (kind, 'clang') if kind.endswith('windows') else kind.rsplit('-', 1)


class Example:
    unit, parts, beside = 'parts', list(PARTS), ['pc']

    def run(self, pool, parts, programs, has_original=False):
        """Yields for each part its name, 1, and a dictionary: the build -> (whether it is good, what is to say)."""
        with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as threads:
            waiting = {}
            for name in parts:
                commands = {kind: [*runner, program] for kind, (program, runner) in programs.items()}
                if name in BUILT_FOR:
                    commands = {kind: [*programs[kind][1], BUILT_FOR[name](*processor_and_compiler(kind))]
                                for kind in builds_for(name, list(programs))}
                waiting[name] = {kind: threads.submit(play, name, command) for kind, command in commands.items()}
            for name, results in waiting.items():
                wrong = {kind: result.result() for kind, result in results.items()}
                yield name, 1, {kind: (not text, text) for kind, text in wrong.items()} or dict.fromkeys(programs, (True, 'not played with this build'))


TESTS = Example()
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('pc/main.cpp', 'count > 2 ? atoi(arguments[2]) : 0', '0', 'the program does not see which of two consoles it is'),
    ('pc/log.cpp', '_Exit(k_exit_stopped);', '_Exit(0);', 'a program that had to stop ends as if all were well'),
    ('pc/objects.cpp', '\t\t*place = 0;\n\t\tobject_release(object);', '\t\t*place = 0;', 'what a closed handle stood for is still there'),
    ('pc/game_memory.cpp', 'g_game_blocks -= memory != 0;', '', 'memory of the game that was given back still counts'),
    ('pc/settings.cpp', 'g_certificate.title_id = g_own_title.number;', 'g_certificate.title_id = 1;', 'the program gets the drives of another one'),
    ('pc/devices.cpp', 'k_first_port = 47000;', 'k_first_port = 47010;', 'two consoles meet at other ports'),
    ('pc/clock.cpp', '\tsystem_call_each_millisecond(tick);\n', '', 'the clock stands still for a program that only looks at it'),
]
