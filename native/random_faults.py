"""Try one change per copy of a library and see which tests notice it. Start with search.
Run `python3 native/run_tests.py --random-faults zlib` with default.xbe or add --without-the-game for checks with their own answers.
See docs/NATIVE_FAULTS.md for setup and results.

  1. native/tests/fault_places.py finds possible changes in C and C++ files. The seed determines their order within each kind.
  2. native/tests/reached.py records which runs reach each place. The unchanged build supplies the timings.
  3. try_fault rebuilds the affected files and tries the quickest runs first. A timeout counts as detection.
     The limit is 10 seconds plus ten times the run's usual duration. With --fault the search continues after the first difference.

With --without-the-game, WithoutGame uses only the selected checks and their own answers with 64-bit clang.
With the game, the first pass uses clang for 32-bit x86. The usual comparison rules apply. Groups of cases use the original's answers.
Other runs use the build without the fault. BuiltWithChecks retries faults reached and missed in four libraries on 64-bit x86
with five times the time limit. Other libraries that share the code can catch remaining faults. Functions in in_c/ also have their own comparison."""
import collections
import concurrent.futures
import dataclasses
import filecmp
import functools
import glob
import hashlib
import importlib
import multiprocessing
import os
import re
import shutil
import subprocess
import sys
import time

import build
import children
import fault_places
import harmless_faults
import reached

FOLDER = os.path.join(build.OUT, 'random_faults')
USUAL = 'x86-32', 'clang'
# what has no sources of its own, or runs on the files and the clock of this computer, where a faulty program has nothing to look for
LEFT_OUT = 'values', 'pc', 'pc_steps', 'pc_runs', 'gamepads', 'title'
AT_ONCE = min(12, os.cpu_count() or 1)                 # faults and runs, as in run_tests.py
COMPILERS = multiprocessing.get_context('fork').BoundedSemaphore(build.COMPILERS)      # all processes share it, so that no more compilers run than there
THIS_PROCESS = os.getpid()                             # several can be at work at the same time, each with folders of its own
FIRST_SECONDS, TIMES_AS_LONG = 10, 10                  # fixed seconds plus a multiple of the time without a fault
SECONDS_TO_BUILD = 900                                 # for a header that most files include
OWN = 'fault_places.py', 'harmless_faults.py', 'children.py', 'run_tests.py'           # of this program, not of a test


# ---- what belongs to a library

def folder_of(library):
    return build.LIBRARIES[library].folder or library


@functools.lru_cache(None)
def sources_of(library):
    """The files of a library that are compiled, as paths from the top folder of the repository."""
    return [os.path.relpath(path, build.ROOT) for path in build.paths(library)]


@functools.lru_cache(None)
def headers_of(file):
    """Follow quoted includes in the including file's folder and in include/, even inside conditional blocks."""
    found, waiting = set(), [file]
    while waiting:
        one = waiting.pop()
        with open(os.path.join(build.ROOT, one), encoding='utf-8', errors='replace') as f:
            names = re.findall(r'^[ \t]*#[ \t]*include "([^"]+)"', f.read(), re.M)
        for name in names:
            places = (os.path.normpath(os.path.join(folder, name)) for folder in (os.path.dirname(one), 'include'))
            path = next((place for place in places if os.path.exists(os.path.join(build.ROOT, place))), None)
            if path and path not in found:
                found.add(path)
                waiting.append(path)
    return found


@functools.lru_cache(None)
def home_of(file):
    """The library to which a file counts. Some belong to more than one: then it is the one with the name of its folder. A header of include/ counts to the library
    of which the largest share of the sources includes it."""
    those = [library for library in build.LIBRARIES if library not in LEFT_OUT]
    if file.startswith('include'):
        shares = {library: sum(file in headers_of(source) for source in sources_of(library)) / len(sources_of(library)) for library in those}
        return max(those, key=shares.get)
    having = [library for library in those if file in sources_of(library)] or [
        library for library in those if any(file in headers_of(source) for source in sources_of(library))]
    return next((library for library in having if folder_of(library) == file.split(os.sep)[1]), having[0] if having else None)


def copies_of(part):
    return os.path.join(build.OUT, 'sources', part)


def path_in(part, file):
    """Where a file lies for the compiler: a copy, or the file itself if there is none (see `prepare` in build.py)."""
    return os.path.join(copies_of(part) if file.startswith(('src', 'include')) else build.ROOT, file)


def file_of(part, path):
    """The other way round: the path from the top folder of the repository."""
    return os.path.relpath(path, copies_of(part) if path.startswith(copies_of(part) + os.sep) else build.ROOT)


# ---- the programs of a library

class Here:
    """Stands for a pool of processes, and does the work at once in this one. known: results that are there already; made: those that were not."""

    def __init__(self, known=()):
        self.known, self.made = dict(known), {}

    def submit(self, function, *arguments):
        done, key = concurrent.futures.Future(), (function.__name__, repr(arguments)) if function.__name__ in ('one_run', 'compare_in') else None
        if key in self.known:
            done.set_result(self.known[key])
            return done
        done.set_result(function(*arguments))
        if key:                                        # the arguments of others are long, and only the faulty program is asked with them
            self.made[key] = done.result()
        return done


def play(library, part, programs, known=()):
    """Plays a run in this process. programs: name -> path; the right one stands in front. Returns whether nothing differs, what is said about it, the seconds
    that it took, and the results that were not known."""
    tests, pool, start = importlib.import_module('test_' + library).TESTS, Here(known), time.monotonic()
    (_, _, results), = tests.run(pool, [part], {name: (path, []) for name, path in programs.items()}, tests.unit == 'cases')
    wrong = next((said for good, said in results.values() if not good), None)
    return wrong is None, wrong or '', time.monotonic() - start, pool.made


def play_right(report, library, part, program):
    """For children.side_by_side: a run with the right program."""
    import beside
    beside.AT_ONCE = 1                                 # as in try_fault, so that the times are alike
    report.step(part, children.NO_LIMIT)
    good, said, seconds, made = play(library, part, {'right': program})
    if not good:
        raise children.Broken(f'{library}.{part} is not good without a fault: {said}')
    return seconds, made


def measure_run(report, library, part, programs):
    """For children.side_by_side: what a run reaches."""
    report.step(part, children.NO_LIMIT)
    return reached.counts_of(programs, lambda: play(library, part, {'measured': programs[0]}))


class Built:
    """A library as the tests use it, and what is needed to build it once more with a fault."""
    name, processor, options, workers = 'faulty', USUAL[0], (), AT_ONCE

    def __init__(self, library, compilers):
        self.library, self.compilers = library, compilers
        self.program = build.build(library, self.processor, USUAL[1], self.options, pool=compilers)
        top = os.path.dirname(self.program)
        parts, alone, programs, around = build.compile_all(library, self.processor, USUAL[1], self.options, None, compilers, (), top)
        self.objects = {part: [(path, done.result()) for path, done in zip(build.paths(part), objects)] for part, objects in parts.items()}
        self.around = {name: [done.result() for done in own + around] for name, own in programs.items()}
        self.alone = os.path.join(top, build.ALONE) if alone else ''
        self.archives = {part: os.path.join(top, build.archive_name(part, library)) for part in parts}
        self.at = build.scripts_for_the_linker(library, self.processor, self.archives, top, None)
        self.users = collections.defaultdict(list)     # path of a source or a header -> (part, path of the source, object) that is made of it
        for part, objects in self.objects.items():
            for path, made in objects:
                for one in build.parts_of(made):
                    self.users[os.path.normpath(one)].append((part, path, made))
        self.known, self.seconds = {}, {}              # what the right program gives, and how long a run takes with it

    @functools.cached_property
    def tests(self):
        return importlib.import_module('test_' + self.library).TESTS

    @property
    def parts(self):
        return self.tests.parts

    def has_originals(self, parts):
        """Has the original do the cases of these parts, for a library that only calculates. They stay in memory."""
        parts = [part for part in parts if part not in getattr(self.tests, 'originals', ())]
        if self.tests.unit == 'cases' and parts:
            with concurrent.futures.ProcessPoolExecutor(AT_ONCE) as pool:
                for part, _, results in self.tests.run(pool, parts, {}):
                    if results:
                        raise children.Broken(f'{self.library}.{part}: {results}')
            self.tests.emulator.prepare = staticmethod(lambda: None)

    def has_right_results(self, parts):
        """Plays these runs with the right program."""
        self.has_originals(parts)
        parts = [part for part in parts if part not in self.seconds]
        tasks = [(self.library, part, self.program) for part in parts]
        for number, (seconds, made) in children.side_by_side(play_right, tasks, AT_ONCE, None):
            self.seconds[parts[number]] = seconds
            self.known.update(made)

    def measure(self):
        """Cache coverage by measured program and the Python tests in the shared, system, network and library test folders."""
        measured = reached.build_to_measure(self.library, self.compilers)
        programs = [os.path.join(os.path.dirname(measured), name) for name in build.programs_of(self.library)]
        mark = hashlib.sha1()
        tests = [glob.glob(os.path.join(build.HERE, folder, 'tests', '*.py')) for folder in dict.fromkeys(('', 'system', 'xnet', self.library))]
        for path in [*programs, *sorted(sum(tests, []))]:
            if os.path.basename(path) not in OWN:
                with open(path, 'rb') as file:
                    mark.update(file.read())
        path = os.path.join(FOLDER, f'{self.library}.{mark.hexdigest()[:16]}.reached')
        if os.path.exists(path):
            with open(path, encoding='utf-8') as file:
                return reached.Reached.unpacked(file.read())
        self.has_originals(self.tests.parts)
        found = {}
        for number, counts in children.side_by_side(measure_run, [(self.library, part, programs) for part in self.tests.parts], AT_ONCE, None):
            found[self.tests.parts[number]] = counts
        whole = reached.Reached({part: found[part] for part in self.tests.parts})
        for old in glob.glob(os.path.join(FOLDER, f'{self.library}.*.reached')):
            os.remove(old)
        build.write_if_new(path, whole.packed())
        return whole

    # ---- with a fault

    def build_with(self, path, data, folder):
        """Builds the programs once more, with other bytes in the file `path`. Returns the path of the one that the tests run, or None if the compiler makes the
        same code of it. A fault that the compiler refuses is a RuntimeError."""
        users, made, sources = self.users[path], {}, os.path.join(folder, 'sources')
        for part in dict.fromkeys(part for part, _, _ in users):
            copy_with_links(part, path, data, sources)
        for part, source, right in users:
            there, command = build.how_to_compile(source, part, self.library, sources, self.processor, USUAL[1], self.options)
            there = there if there != source else os.path.join(sources, part, os.path.relpath(source, build.ROOT))
            with COMPILERS:
                made[right] = build.compile_one(there, command, folder)
        if all(filecmp.cmp(right, one, shallow=False) for right, one in made.items()):
            return None
        archives = dict(self.archives)
        for part in dict.fromkeys(part for part, _, _ in users):
            archives[part] = os.path.join(folder, os.path.basename(archives[part]))
            build.pack(archives[part], [Done(made.get(one, one)) for _, one in self.objects[part]])
        for name, objects in self.around.items():
            with COMPILERS:
                build.link(self.library, self.processor, USUAL[1], self.options, os.path.join(folder, name), objects, archives, self.alone, self.at)
        if os.path.exists(self.program + '.layouts'):
            shutil.copy2(self.program + '.layouts', folder)
        return os.path.join(folder, self.library)

    # ---- a run with the faulty program, in a process of its own

    def begin(self, folder):
        """Before the first one."""

    def seconds_for(self, part):
        """How long a run may take."""
        return FIRST_SECONDS + TIMES_AS_LONG * self.seconds[part]

    def notices(self, part, program):
        """Whether a run is another one with this program."""
        programs = {self.name: program} if self.tests.unit == 'cases' else {'right': self.right, self.name: program}
        try:
            return not play(self.library, part, programs, self.known)[0]
        except OSError:                                # of this computer, such as a full disk
            raise
        except Exception:                              # the test cannot even say what is another, so nobody overlooks it
            return True

    @property
    def right(self):
        return self.program


def measure_check(report, built, part, programs):
    """Check the unmodified build and collect counters from a second build of the same test."""
    report.step(part, children.NO_LIMIT)
    start = time.monotonic()
    built.check(part, built.program)
    seconds = time.monotonic() - start
    counts = reached.counts_of(programs, lambda: built.check(part, programs[0]))
    if not counts:
        raise children.Broken(f'{built.library}.{part} wrote no counts')
    return seconds, counts


class WithoutGame(Built):
    """A single build of the checks in without_the_game. No other build supplies expected results."""
    name, processor, workers = 'x86-64-clang', 'x86-64', 2

    def __init__(self, library, compilers):
        import without_the_game as tests
        self.subject = library
        self.options = tests.options_for(tests.target(library))
        super().__init__(tests.target(library), compilers)
        self.reference = tests.layouts_for(library, 'clang') if library in ('voice', 'xpp') else None
        if library == 'values':
            self.workers = 1  # the reader runs several programs at once

    @property
    def parts(self):
        import without_the_game
        import own_answers
        if groups := own_answers.groups(self.subject):
            return list(groups)
        if self.library == 'values' and not os.geteuid():
            return [part for part in self.tests.parts if part != 'forbidden']
        return without_the_game.selected(self.library, self.tests.parts)

    def check(self, part, program):
        import without_the_game
        if self.reference:
            without_the_game.own_checks_only()
        errors = without_the_game.checks(self.subject, {self.name: (program, [])}, parts=[part], pool=Here(), reference=self.reference)
        if error := next(errors, ''):
            raise children.Broken(f'{self.library}.{part}: {error}')

    def measure(self):
        program = build.build(self.library, self.processor, 'clang', [*self.options, *reached.OPTIONS], pool=self.compilers, own_files=[reached.END])
        programs = [os.path.join(os.path.dirname(program), name) for name in build.programs_of(self.library)]
        parts, found = self.parts, {}
        tasks = [(self, part, programs) for part in parts]
        for index, (seconds, counts) in children.side_by_side(measure_check, tasks, self.workers, None):
            self.seconds[parts[index]], found[parts[index]] = seconds, counts
        return reached.Reached(found)

    def has_right_results(self, parts):
        """measure already checked each part."""

    def notices(self, part, program):
        import struct
        import zlib
        try:
            self.check(part, program)
        except (children.Broken, subprocess.CalledProcessError, subprocess.TimeoutExpired, UnicodeDecodeError, struct.error, zlib.error):
            return True
        return False


class BuiltWithChecks(Built):
    """The same with both checks of clang, for a library that has them in the usual run: they see what a calculation or an access to memory does wrong, also if
    nothing else comes of it. usual: the library as it is built without them, whose results count here, too."""
    LIBRARIES = 'bink', 'libcmt', 'xpp', 'xvoice'        # as in run_tests.py
    name, processor = 'x86-64-clang', 'x86-64'

    def __init__(self, usual):
        import run_tests                               # here, because that one starts this
        self.checks, self.options, self.usual = run_tests, run_tests.checks_for(usual.library), usual
        super().__init__(usual.library, usual.compilers)
        self.seconds, self.known = usual.seconds, usual.known

    @property
    def right(self):
        return self.usual.program

    def begin(self, folder):
        self.found = os.path.join(folder, 'found')
        os.makedirs(self.found)
        self.checks.listen_to_checks(self.found)

    def seconds_for(self, part):
        return 5 * super().seconds_for(part)

    def notices(self, part, program):
        return super().notices(part, program) or bool(self.checks.what_checks_found(self.found))


class Done:
    """An object that is there, in the form in which build.pack takes one."""

    def __init__(self, value):
        self.value = value

    def result(self):
        return self.value


def link_all(top, folder, but):
    """Fills a folder with links to all files below `top`, but for one."""
    for place, _, files in os.walk(top):
        there = os.path.normpath(os.path.join(folder, os.path.relpath(place, top)))
        os.makedirs(there, exist_ok=True)
        for file in files:
            if os.path.join(place, file) != but and not os.path.lexists(os.path.join(there, file)):
                os.symlink(os.path.join(place, file), os.path.join(there, file))


def copy_with_links(part, path, data, folder):
    """Makes a folder that looks like the sources of a library to the compiler, of links, but for one file with other bytes."""
    tops = [(copies_of(part), '')] + [(os.path.join(build.ROOT, name), name) for name in ('in_c', os.path.join('native', part))
                                      if path.startswith(os.path.join(build.ROOT, name) + os.sep)]
    for top, name in tops:
        link_all(top, os.path.join(folder, part, name), path)
    with open(os.path.join(folder, part, file_of(part, path)), 'wb') as file:
        file.write(data)


# ---- the faults of a library

def find_faults(report, library, source, target=None):
    """For children.side_by_side: all faults for one source and its headers."""
    report.step(source, children.NO_LIMIT)
    there, command = build.how_to_compile(os.path.join(build.ROOT, source), library, target.library if target else library,
                                          os.path.join(build.OUT, 'sources'), target.processor if target else USUAL[0], USUAL[1],
                                          target.options if target else ())
    own = tuple(top + os.sep for top in (copies_of(library), os.path.join(build.ROOT, 'in_c'), os.path.join(build.HERE, library)))
    with COMPILERS:
        return fault_places.faults_in(command, there, (there,) if target else own)


@dataclasses.dataclass(frozen=True)
class Planted:
    """A fault of a library. before, after: the lines with it, without the spaces at their edges."""
    file: str
    fault: fault_places.Fault
    before: str
    after: str

    def __str__(self):
        return f'{self.file}:{self.fault.line}, {self.fault.function}, {self.fault.kind}\n      {self.before}\n      {self.after}'


def lines_with(source, fault):
    """The lines that a fault touches, before and after, as one line each."""
    first, last = source.starts[fault.line_there - 1], source.data.find(b'\n', fault.end)
    last = len(source.data) if last < 0 else last
    before, front, behind = source.text(first, last), source.text(first, fault.start), source.text(fault.end, last)
    return re.sub(r'\s+', ' ', before).strip(), re.sub(r'\s+', ' ', front + fault.text + behind).strip()


@functools.lru_cache(None)
def functions_from(folder):
    """The names of the functions of a public package that the executable has: the sources beside its folder list them."""
    found = set()
    for path in glob.glob(os.path.join(build.ROOT, os.path.dirname(folder), '*.c*')):
        with open(path, encoding='utf-8') as file:
            found.update(re.findall(r'^// @symbol (\w+) 0x', file.read(), re.M))
    return found


def is_in_the_original(file, function):
    """Check function names against the symbol list only in orig/. Accept macros and everything outside orig/."""
    folder = os.path.dirname(file)
    return os.path.basename(folder) != 'orig' or function.startswith('#define') or function in functions_from(folder)


# For checks without the game, limit network changes to these sources. Skip shared headers and filter function names in all_faults.
NETWORK_FILES = """address arp chip dhcp icmp ip lookup packets routes socket_calls socket_options socket_select
sockets tcp_connection tcp_data udp checksum""".split()


def independent_sources(library):
    for file in sources_of(library):
        if library == 'xapilib' and os.path.basename(file) in ('content.cpp', 'find_content.cpp', 'signatures.cpp', 'title_update.cpp'):
            continue
        if library == 'other' and not os.path.basename(file).startswith('heap'):
            continue
        if library == 'xnet' and os.path.basename(file).split('.')[0] not in NETWORK_FILES:
            continue
        if library == 'values' or file.startswith(('src/', 'in_c/')):
            yield file


def all_faults(library, target=None):
    """All faults for a library, in the order of its files."""
    sources = independent_sources(library) if target else [file for file in sources_of(library) if home_of(file) == library]
    found, texts = {}, {}
    by_source = dict(children.side_by_side(find_faults, [(library, source, target) for source in sources], target.workers if target else AT_ONCE, None))
    for number in sorted(by_source):
        for fault in by_source[number]:
            file = file_of(library, fault.file)
            if target and library in ('xnet', 'xapilib', 'crt', 'initializers', 'd3d8', 'other'):
                if re.search('key|crypt|logon|sign_in|secure|cipher|digest|signature|construct_player_slots', fault.function, re.I):
                    continue
            if (target or file.startswith('native') or home_of(file) == library) and is_in_the_original(file, fault.function):
                if fault.file not in texts:
                    texts[fault.file] = fault_places.Source(fault.file)
                source = texts[fault.file]
                found.setdefault((file, fault.start, fault.end, fault.text), Planted(file, fault, *lines_with(source, fault)))
    return list(found.values())


def in_a_row(faults, seed):
    """The faults in the order that the seed gives them, in which the kinds take turns. Within each kind, sort by a hash of the seed, file, function, kind,
    text before and after the change, and occurrence number."""
    times, kinds = collections.Counter(), {kind: [] for kind in fault_places.KINDS}
    for planted in faults:
        words = f'{planted.file} {planted.fault.function} {planted.fault.kind} {planted.before} {planted.after}'
        times[words] += 1
        kinds[planted.fault.kind].append((hashlib.sha1(f'{seed} {words} {times[words]}'.encode()).digest(), planted))
    rows = [[planted for _, planted in sorted(row, key=lambda one: one[0])] for row in kinds.values()]
    return [row[turn] for turn in range(max(map(len, rows), default=0)) for row in rows if turn < len(row)]


def carried_over(planted, path, there):
    """The same fault for another copy of its file, `there`, whose lines can have other numbers. Returns its first byte, the line and the column in that copy;
    or None if no matching line has the same bytes through the end of the change."""
    if path == there:
        return planted.fault.start, planted.fault.line_there, planted.fault.column
    ours, theirs = fault_places.Source(path), fault_places.Source(there)
    first = ours.starts[planted.fault.line_there - 1]
    for line, number in enumerate(theirs.numbers):
        start = theirs.starts[line]
        if number == planted.fault.line and theirs.data[start:start + planted.fault.end - first] == ours.data[first:planted.fault.end]:
            return start + planted.fault.start - first, line + 1, planted.fault.column
    return None


# ---- trying

REFUSED, SAME_CODE, FOUND, NOT_NOTICED, NOT_REACHED = 'refused', 'same code', 'found', 'not noticed', 'not reached'


@dataclasses.dataclass
class Result:
    """What came of a fault. run: the one that noticed it, or all if they were asked for; is_slow: because it took too long; runs: how many come to its place.
    What differs is not kept: it can be a number out of the executable, and nobody shall find those in a file."""
    kind: str
    run: str = ''
    is_slow: bool = False
    runs: int = 0


BUILDING = 'building'


def stopped(_, step):
    """The result of a fault that takes too long."""
    if step == BUILDING:
        raise children.Broken('a compiler has no end')
    return Result(FOUND, step, True)


def folder_for(library, number):
    return os.path.join(FOLDER, f'{library}.{number}.{THIS_PROCESS}')


def try_fault(report, built, number, planted, path, start, parts, runs_all):
    """For children.side_by_side: builds a library with a fault in the file `path`, and plays the runs `parts`. runs_all: goes on after one that notices it, and
    tells all of them."""
    import beside
    beside.AT_ONCE = 1                                 # so many faults are at work at the same time already
    folder = folder_for(built.library, number)
    report.step(BUILDING, SECONDS_TO_BUILD)
    with open(path, 'rb') as file:
        data = file.read()
    end = start + planted.fault.end - planted.fault.start
    try:
        program = built.build_with(path, data[:start] + planted.fault.text.encode() + data[end:], folder)
    except RuntimeError:
        return Result(REFUSED)
    if not program:
        return Result(SAME_CODE)
    found = []
    built.begin(folder)
    for part in parts:
        report.step(part, built.seconds_for(part))
        if built.notices(part, program):
            found.append(part)
            if not runs_all:
                break
    if found:
        return Result(FOUND, ', '.join(found), runs=len(parts))
    return Result(NOT_NOTICED if parts else NOT_REACHED, runs=len(parts))


def try_faults(built, reach, wanted, runs_all=False):
    """Tries faults with the runs of one library. wanted: number -> Planted. Yields (number, Result)."""
    tasks, needed = [], set()
    for number, planted in wanted.items():
        for part in built.objects:
            there = path_in(part, planted.file)
            place = carried_over(planted, planted.fault.file, there) if there in built.users else None
            if place:
                runs = reach.runs_at(os.path.relpath(there, build.ROOT), *place[1:])
                needed.update(runs)
                tasks.append((number, planted, there, place[0], runs))
                break
    built.has_right_results([part for part in built.parts if part in needed])
    tasks = [(built, *rest, sorted(runs, key=built.seconds.get), runs_all) for *rest, runs in tasks]
    for task, result in children.side_by_side(try_fault, tasks, built.workers, stopped):
        shutil.rmtree(folder_for(built.library, tasks[task][1]), ignore_errors=True)
        yield tasks[task][1], result


def try_in_c(report, number, planted):
    """For children.side_by_side: compares the functions of in_c/ with those of the original, one by one, with a fault in one of them."""
    report.step('in_c/run_tests.py', SECONDS_TO_BUILD)
    folder, library = folder_for('in_c', number), planted.file.split(os.sep)[1]
    for name in ('config', 'docs', 'include', 'src', 'tools'):
        os.makedirs(folder, exist_ok=True)
        os.symlink(os.path.join(build.ROOT, name), os.path.join(folder, name))
    with open(planted.fault.file, 'rb') as file:
        data = file.read()
    path = os.path.join(folder, planted.file)
    link_all(os.path.join(build.ROOT, 'in_c'), os.path.join(folder, 'in_c'), planted.fault.file)
    with open(path, 'wb') as file:
        file.write(data[:planted.fault.start] + planted.fault.text.encode() + data[planted.fault.end:])
    with COMPILERS:                                    # it has one compiler at a time
        done = subprocess.run([sys.executable, os.path.join(folder, 'in_c', 'run_tests.py'), library, 'rest.'], capture_output=True)
    return Result(FOUND, 'in_c/run_tests.py') if done.returncode else Result(NOT_NOTICED)


def others_with(library):
    """The other libraries whose programs contain something of this one."""
    own = {file for file in sources_of(library) if home_of(file) == library}
    return [other for other in build.LIBRARIES if other not in (library, *LEFT_OUT)
            and any(own.intersection(sources_of(part)) for part in build.with_needs(other) if part not in LEFT_OUT)]


def missing():
    """What this computer lacks for this, or an empty string."""
    return build.missing(*USUAL) or reached.missing()


def told(number, planted, result):
    """What there is to say about a fault, as lines."""
    ends = {SAME_CODE: 'changes nothing: the compiler makes the same code of it', NOT_REACHED: 'no run comes to this place',
            FOUND: f'found by {result.run}' + ', which timed out' * result.is_slow,
            NOT_NOTICED: f'NOT NOTICED by the {result.runs} runs that come to this place' if result.runs != 1 else 'NOT NOTICED by the one run that comes to this place'}
    harmless = harmless_faults.reason_for(planted) if result.kind in (NOT_NOTICED, NOT_REACHED) else ''
    return f'{number:4}  {planted}\n      ' + (f'changes nothing: {harmless}' if harmless else ends[result.kind])


def summary(library, results):
    """The numbers for a library: how many faults, how many found, and of the others how many change nothing, lie where no run comes, or are not noticed."""
    count = collections.Counter('nothing' if result.kind == SAME_CODE or result.kind != FOUND and harmless_faults.reason_for(planted) else result.kind
                                for planted, result in results)
    return (f'{library}: {len(results)} faults, {count[FOUND]} found, {len(results) - count[FOUND]} not. Of these {count["nothing"]} change nothing, '
            f'{count[NOT_REACHED]} are in code that no run reaches, and {count[NOT_NOTICED]} are reached and not noticed')


def search(library, seed=1, count=40, only=0, without_game=False):
    """Try up to `count` faults in seed order, skipping those the compiler refuses. With `only`, try just that fault.
    Return true if the requested count is met and every fault is found or changes nothing."""
    start, results = time.monotonic(), {}
    os.makedirs(FOLDER, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as compilers:
        if without_game:
            built = WithoutGame('cabinets' if library == 'xonline' else library, compilers)
            source = 'xpp' if library == 'gamepads' else built.subject
            faults = all_faults(source, built)
        else:
            built = Built(library, compilers)
            faults = all_faults(library)
        row = in_a_row(faults, seed)
        if only > len(row) or not row:
            sys.exit(f'{library} has only {len(row)} possible faults.')
        print(f'{library}: checking the unmodified programs and measuring which lines each run reaches.', flush=True)
        reach = built.measure()
        which = f'fault {only}' if only else f'the first {count} faults'
        print(f'{library}: trying {which} of {len(row)} with seed {seed}.', flush=True)
        wanted, tried = {}, 0
        if only:
            tried, count = only - 1, 1
        while len(results) < count and tried < len(row):               # in the place of one that the compiler refuses comes the next one of the row
            wanted = dict(enumerate(row[tried:tried + count - len(results)], tried + 1))
            tried += len(wanted)
            found = dict(try_faults(built, reach, wanted, bool(only)))
            results.update({number: (wanted[number], found[number]) for number in sorted(found) if found[number].kind != REFUSED})
            if only:
                if not results:
                    print(f'{library}: the compiler refused fault {only}.')
                    return False
                break
        def left(*kinds):
            """The faults that nothing has noticed yet, and of which nobody has said that they change nothing."""
            return {number: planted for number, (planted, result) in results.items() if result.kind in kinds and not harmless_faults.reason_for(planted)}
        if not without_game and library in BuiltWithChecks.LIBRARIES and left(NOT_NOTICED):
            for number, result in try_faults(BuiltWithChecks(built), reach, left(NOT_NOTICED), bool(only)):
                if result.kind == FOUND:
                    result.run += ' with the checks of clang'
                    results[number] = results[number][0], result
        for other in (() if without_game else others_with(library)):
            wanted = left(NOT_NOTICED, NOT_REACHED)
            if wanted:
                beside = Built(other, compilers)
                for number, result in try_faults(beside, beside.measure(), wanted, bool(only)):
                    before = results[number][1]
                    result.runs += before.runs
                    result.run = f'{other}.{result.run}' if result.run else ''
                    if result.kind == FOUND or before.kind == NOT_REACHED and result.kind == NOT_NOTICED:
                        results[number] = results[number][0], result
    tasks = [(number, planted) for number, planted in left(NOT_NOTICED, NOT_REACHED).items() if not without_game and planted.file.startswith('in_c')]
    for task, result in children.side_by_side(try_in_c, tasks, AT_ONCE, stopped):
        number, planted = tasks[task]
        shutil.rmtree(folder_for('in_c', number), ignore_errors=True)
        if result.kind == FOUND:
            results[number] = planted, result
    lines = [told(number, *results[number]) for number in sorted(results)]
    log = f'{library}-{seed}' + ('-without-the-game' if without_game else '') + '.txt'
    if not only:
        build.write_if_new(os.path.join(FOLDER, log), '\n'.join([*lines, summary(library, results.values()), '']))
    print('\n'.join(line for line, number in zip(lines, sorted(results)) if only or results[number][1].kind != FOUND))
    print(f'\n{summary(library, results.values())}. {time.monotonic() - start:.0f} s')
    if not only:
        print(f'All of them are in {os.path.relpath(FOLDER, build.ROOT)}/{log}')
    return len(results) == count and all(result.kind in (FOUND, SAME_CODE) or harmless_faults.reason_for(planted) for planted, result in results.values())
