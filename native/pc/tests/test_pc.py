"""The two examples of native/pc, as their user sees them: on the clock, the disk and the threads of this PC, so there is nothing to compare them with. Each part
starts a program, and looks at what it prints, at its files, and at the sound. None of that sound leaves the PC: see SILENT and duet."""
import concurrent.futures
import contextlib
import functools
import math
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import tempfile
import time

import build

TIME_LIMIT = 15                                        # seconds for one run, which takes one to two
HERTZ, LEVEL = 440, 16384                              # of the tone: k_tone_hertz in example.h, and the height of the wave in tone.cpp
CLOSE_ENOUGH = 0.002                                   # the chip knows a frequency in steps of 1/4096 octave, 0.02 percent; a level is a little lower
AT_ONCE = 4                                            # programs that run at the same time. Those with a cable come one after the other, see the_cable
LATE = 250                                             # milliseconds: a PC that is busy with other things may be so late
SAVED = 'partition1/UDATA/50430002/A952A1093F22'       # the folder of the saved game "Chapter 1": the same name as in the run saved_games_made of xapilib
LOCAL = '0100007F'                                     # 127.0.0.1 in /proc/net/udp
PORTS = 47001, 47002                                   # of the two ends of the cable: k_first_port in devices.cpp
PORT_OF_THE_LOCK = 47000                               # who has this one may use the other two
SILENT = {'WINEDLLOVERRIDES': 'winepulse.drv=;winealsa.drv=;wineoss.drv='}             # so Wine finds no sound device
OF_THE_PAGE = os.path.join(build.OUT, 'of_the_page')   # the programs that stand in docs/NATIVE_PC.md
MELODIES = (262, 330, 392, 523), (440, 349, 294, 220)  # k_melodies in duet.cpp: what each console tells the other one


class Wrong(Exception):
    """What is not as it has to be."""


def expect(wrong, good):
    if not good:
        raise Wrong(wrong)


@contextlib.contextmanager
def started(command, *arguments, **variables):
    """A program that runs, with these variables in its environment. At the end it is stopped if it has not ended, so that none goes on that waits for ever.
    What it says goes into two files, see end_of, and not through pipes: Wine starts a helper for a program with sound, which holds the pipes of that program
    open until no other program uses Wine any more."""
    environment = {**os.environ, **SILENT, **variables}
    with tempfile.TemporaryFile('w+') as printed, tempfile.TemporaryFile('w+') as log:
        with subprocess.Popen([*command, *arguments], stdout=printed, stderr=log, env=environment) as process:
            process.files = printed, log
            try:
                yield process
            finally:
                process.kill()


def end_of(process, limit=TIME_LIMIT):
    """Waits until a program of `started` has ended. Returns what it has printed, and its log."""
    process.wait(limit)
    for file in process.files:
        file.seek(0)
    return [file.read() for file in process.files]


def played(command, *arguments):
    """Runs a program to its end. Returns its exit code, what it has printed, and its log."""
    with started(command, *arguments) as process:
        printed, log = end_of(process)
        return process.returncode, printed, log


def wave_of(samples):
    """How often a wave comes in a second, and how high it is, from where it goes up through 0 and from its power."""
    ups = [i - samples[i] / (samples[i + 1] - samples[i]) for i in range(len(samples) - 1) if samples[i] < 0 <= samples[i + 1]]
    expect('there is no tone', len(ups) > 10)
    return (len(ups) - 1) / (ups[-1] - ups[0]), math.sqrt(2 * sum(sample * sample for sample in samples) / len(samples))


def look_at_tone(folder):
    """The WAV file has the tone that the example asks for, on both sides."""
    with open(os.path.join(folder, 'partition1/TDATA/50430002/tone.wav'), 'rb') as file:
        data = file.read()
    channels, rate = struct.unpack_from('<HI', data, 22)
    expect(f'the file has {channels} channels, {rate} samples a second and {len(data)} bytes', (channels, rate, len(data)) == (2, 48000, 44 + 4 * 24000))
    samples = struct.unpack(f'<{(len(data) - 44) // 2}h', data[44:])
    for side in (0, 1):
        in_a_sample, level = wave_of(samples[side::2])
        hertz = in_a_sample * rate
        expect(f'the tone has {hertz:.2f} hertz and the level {level:.0f}', abs(hertz / HERTZ - 1) < CLOSE_ENOUGH and abs(level / LEVEL - 1) < CLOSE_ENOUGH)


def look_at(code, said, log, folder, heard=None, late=LATE):
    """Looks at what a program that has ended has said and done. code, said, log: as `played` returns them. late: by how many milliseconds it may be late."""
    expect(f'it ends with {code}: {(said + log).strip()}', code == 0 and said.endswith('all is well\n'))
    waited = [int(number) for number in re.findall(r'after (\d+) ms', said)]
    expect(f'it has waited {waited} ms', len(waited) == 2 and all(0 <= found - wanted < late for found, wanted in zip(waited, (50, 100))))
    left = re.search(r'left: (.*)', said)[1]
    expect(f'something is left: {left}', re.findall(r'-?\d+', left) == ['0'] * 7)
    expect('it has heard something else', re.findall(r'heard: (.*)', said) == ([heard] if heard else []))
    with open(os.path.join(folder, SAVED, 'hero.sav'), 'rb') as file, open(os.path.join(folder, SAVED, 'SaveMeta.xbx'), 'rb') as name:
        expect('the saved game has another content', file.read() == b'The hero is in the third room.\0')
        expect('the saved game has another name', name.read().decode('utf-16') == 'Name=Chapter 1\r\n')
    look_at_tone(folder)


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
        said = [end_of(console, max(end - time.time(), 0.1)) for console in consoles]
    for i, console in enumerate(consoles):
        look_at(console.returncode, *said[i], folders[i], f'hello from console {2 - i}')
    ends = [f'{LOCAL}:{port:04X}' for port in PORTS]
    expect(f'the sockets are {sockets}', sockets == dict(zip(ends, ends[::-1])))


def two_builds(command, folder):
    """The second console is the build for x86 with 32 bits: what goes through the cable is the same for each processor."""
    two_consoles(command, folder, [build.build_to_compare_with('pc')])


def long_sound(command, folder):
    """The clock of the sound chip has more than 32 bits, which last for seven minutes. In a copy of the program these are over a sixth of a second after the
    first sound, and nobody may hear it."""
    alone(command, folder)


def stands_still(command, folder):
    """The PC has so much else to do that the program stands still for a tenth of a second, again and again, also while it plays. Nothing of the tone is lost. In
    between it runs for half as long. After TIME_LIMIT it runs to its end in peace: on a busy PC an emulator would never catch up with the sound chip."""
    end = time.time() + TIME_LIMIT
    with started(command, folder) as process:
        while process.poll() is None and time.time() < end:
            for what, pause in ((signal.SIGSTOP, 0.1), (signal.SIGCONT, 0.05)):
                process.send_signal(what)
                time.sleep(pause)
        said, log = end_of(process, 4 * TIME_LIMIT)
    look_at(process.returncode, said, log, folder, late=5000 * TIME_LIMIT)


def held_up(command, folder):
    """The PC can be busy with something else for longer than the sound chip keeps its sound. In a copy of the program the time of the chip goes on only every 150
    milliseconds, and nobody may hear it."""
    alone(command, folder)


def end_of_the_cable_is_taken(command, folder):
    """A second program that wants to be the same console says so and stops."""
    with the_cable(), started(command, folder, '1') as first:
        while not os.path.exists(os.path.join(folder, 'partition1/UDATA/50430002')) and first.poll() is None:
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
    with open(os.path.join(folder, 'partition1/TDATA/12340001/hello.txt'), encoding='ascii') as file:
        expect(f'it says {said + log}', (code, said, file.read()) == (0, '17 bytes\n', 'Hello from a PC.\n'))


def in_another_program(command, folder):
    """The same program in one that is there already, as the page says. That one goes on with its own memory and its own thread meanwhile."""
    code, said, log = played(command)                  # it has the name of the folder in it
    with open(os.path.join(os.path.dirname(command[-1]), 'drives/partition1/TDATA/12340001/hello.txt'), encoding='ascii') as file:
        expect(f'it says {said + log}', (code, said, file.read()) == (0, '17 bytes\n', 'Hello from a PC.\n'))


def look_at_duet(number, sound):
    """What came out of this console are at least three notes in a row of those that the other one has told. sound: 16 bits, left and right in turn."""
    left, melody, heard = struct.unpack(f'<{len(sound) // 2}h', sound)[::2], MELODIES[2 - number], []
    for start in range(0, len(left) - 4800, 4800):     # 100 milliseconds
        piece = left[start:start + 4800]
        if min(max(piece[:1200]), max(piece[-1200:])) > 1000:                  # the sound is there from the beginning to the end
            hertz = wave_of(piece)[0] * 48000
            heard += [note for note in melody if abs(hertz / note - 1) < 0.01]
    notes = [note for i, note in enumerate(heard) if i == 0 or heard[i - 1] != note]
    expect(f'console {number} plays {notes} for {len(heard) * 100} ms', len(heard) >= 10 and len(notes) >= 3 and str(notes)[1:-1] in str(melody))


def play_duet(command, folder, path=None, to_files=False):
    """Two copies of the second example at the same time. path: where Linux looks for `aplay`."""
    if path:
        command = [shutil.which(command[0]), *command[1:]]
    sounds = [os.path.join(folder, f'{number}.raw') for number in (1, 2)]
    more = [{'SOUND_OF_THE_TEST': sound, **({'PATH': path} if path else {})} for sound in sounds]
    with the_cable(), started(command, os.path.join(folder, 'one'), '1', **more[0]) as one, started(command, os.path.join(folder, 'two'), '2', **more[1]) as two:
        said = [end_of(console) for console in (one, two)]
    for number, console in enumerate((one, two), 1):
        printed, log = said[number - 1]
        expect(f'it ends with {console.returncode}: {printed + log}',
               (console.returncode, printed) == (0, f'console {number} has played what the other one told\n'))
        if to_files:
            with open(sounds[number - 1], 'rb') as file:
                look_at_duet(number, file.read())


def duet(command, folder):
    """The second example: what each console plays is what the other one tells it. On Linux the program finds an `aplay` that writes its input into a file, on
    Windows it has another loudspeaker."""
    if command[-1].endswith('.exe'):
        play_duet(command, folder, to_files=True)
        return
    player = os.path.join(folder, 'bin', 'aplay')
    os.mkdir(os.path.dirname(player))
    with open(player, 'w', encoding='ascii') as file:
        file.write('#!/bin/sh\nexec /bin/cat > "$SOUND_OF_THE_TEST"\n')
    os.chmod(player, 0o700)
    play_duet(command, folder, os.path.dirname(player), to_files=True)


def duet_without_a_device(command, folder):
    """The same example as it is, on a PC without `aplay` or without a sound device: nothing is heard, and all else goes on."""
    play_duet(command, folder, None if command[-1].endswith('.exe') else folder)


PARTS = {'alone': alone, 'two_consoles': two_consoles, 'two_builds': two_builds, 'end_of_the_cable_is_taken': end_of_the_cable_is_taken,
         'long_sound': long_sound, 'held_up': held_up, 'stands_still': stands_still, 'usage': usage, 'no_folder': no_folder,
         'program_of_the_page': program_of_the_page, 'in_another_program': in_another_program, 'duet': duet,
         'duet_without_a_device': duet_without_a_device}
# what is different in the copies of the program for two of them: the name of a source, a text in it, and what stands there instead
CHANGED = {'long_sound': ('pc/devices.cpp', 'g_sound_start = kernel_time();', 'g_sound_start = kernel_time() - CHIP_FRAME_TIME(g_chip.frames = g_heard = 644000);'),
           'held_up': ('pc/devices.cpp', 'now = kernel_time() - g_sound_start;', 'now = (kernel_time() - g_sound_start) / 1500000 * 1500000;')}


def build_changed(name, processor, compiler):
    """Builds the copy for one of these parts. It gets a name of its own, because the next one is built in the same folder."""
    program = build.build('pc', processor, compiler, fault=CHANGED[name])
    own = os.path.join(os.path.dirname(program), f'{name}_{os.path.basename(program)}')
    shutil.copy2(program, own)
    return own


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


def build_duet(processor, compiler, with_device=False):
    files = build.sources_of(os.path.join(build.HERE, 'pc', 'duet'), build.system_of(processor))
    if not with_device:                                # the loudspeaker of a test, which there is only for Windows, comes in place of that with the same name
        others = {os.path.basename(path): path for path in build.sources_of(os.path.join(build.HERE, 'pc', 'tests', 'duet'), build.system_of(processor))}
        files = [others.get(os.path.basename(path), path) for path in files]
    return build.build('pc', processor, compiler, [f'-DOF_THE_DUET={int(with_device)}'], own_files=files)          # nobody reads that word either


# parts for which another program is built
BUILT_FOR = {**{name: functools.partial(build_changed, name) for name in CHANGED}, 'program_of_the_page': build_program_of_the_page,
             'in_another_program': build_in_another_program, 'duet': build_duet, 'duet_without_a_device': functools.partial(build_duet, with_device=True)}


def builds_for(name, kinds):
    """The builds for which such a part is played: mostly one is enough, because it is a matter of the source. But the duet runs everywhere, and each system has
    a loudspeaker of its own; and the page has commands for each build. Those for Windows with 32 bits need a package that nothing else here needs. In a search
    for faults there are none: the fault is in the program of the other parts."""
    if 'right' in kinds:                               # so run_tests.py names the program without the fault
        return []
    if name == 'in_another_program':
        return [kind for kind in kinds if kind != 'x86-32-windows']
    return [kind for i, kind in enumerate(kinds) if name == 'duet' or i == 0 or name == 'duet_without_a_device' and 'windows' in kind]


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
    ('pc/devices.cpp', 'g_heard < g_chip.frames; g_heard++)', 'g_heard < g_chip.frames; g_heard += 2)', 'every second piece of the sound is lost'),
    ('pc/devices.cpp', 'MIN(now, CHIP_FRAME_TIME(g_heard + k_chip_sound))', 'now', 'a program that the PC lets wait for long loses a piece of its sound'),
    ('pc/devices.cpp', 'k_first_port = 47000;', 'k_first_port = 47010;', 'two consoles meet at other ports'),
    ('pc/clock.cpp', '\tsystem_call_each_millisecond(tick);\n', '', 'the clock stands still for a program that only looks at it'),
    ('pc/threads.cpp', '\tdo_due_work_now_and_then();\n', '', 'nothing goes on for a program that only takes and gives back locks'),
]
