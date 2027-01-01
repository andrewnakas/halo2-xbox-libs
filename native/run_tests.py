#!/usr/bin/env python3
"""Builds the libraries of native/build.py and runs tests. See docs/NATIVE_TESTS.md for what each test checks.

  python native/run_tests.py --without-the-game [LIBRARY ...]
                                               checks with their own answers. Use whole library names. Repeat --on to select Linux x86 builds
                                               from x86-64-clang, x86-64-gcc, x86-32-clang and x86-32-gcc. The default requires 64-bit clang.
                                               With no game file these checks run by default with no arguments, library names or --on.
                                               A failed build or check ends the command with 1. Skipped checks do not count as failures.

  python native/run_tests.py --without-the-game --random-faults zlib --seed 12 --count 60
                                               try faults with these checks alone, using 64-bit clang. See docs/NATIVE_FAULTS.md.

Comparisons with the game and other test modes

  python native/run_tests.py                   all libraries, with clang and gcc for x86 with 32 bits, and with clang for the other processors and, where
                                               Wine is there, for Windows
  python native/run_tests.py zlib stream       only these libraries, and the parts of a library with such a word in their names, here xnet.stream
                                               and others
  python native/run_tests.py --on x86-32-gcc   only one build, here or x86-32-clang, x86-64-clang, arm32-clang, arm64-clang, x86-32-windows or
                                               x86-64-windows; several are possible. Only in this way run x86-64-gcc and x86-64-windows-gcc, and with
                                               arm32-clang d3d8, initializers, xpp, voice and title
  python native/run_tests.py --option=-O3      with one more option for the compilers; several are possible. What a check of the compiler (-fsanitize=..) finds
                                               counts as a failure
  python native/run_tests.py --show lease      one run in words: of the network with what goes over the cable, of a library that drives a chip or asks the
                                               kernel with what each call comes to, such as `triangle`, `short_sound` or `one_pad`; and `title`, a small
                                               title that uses four libraries at the same time, or `alone`, the same on the clock of this computer
  python native/run_tests.py --asked           all builds that only run if somebody asks (ASKED below), or with names only those libraries. Says first how long
                                               that takes, and last in one line what came of it
  python native/run_tests.py --faults zlib     puts faults into copies of the library, one after the other, and says which parts find each
  python native/run_tests.py --random-faults zlib --seed 2 --count 40
                                               puts 40 faults into the library that a program has thought of, one after the other, and names those that nobody
                                               notices: docs/NATIVE_FAULTS.md. Another seed gives others; --fault 14 only tries the one with this number, and
                                               says which runs notice it. zlib takes less than a minute
  python native/run_tests.py --rounding xvoice runs only the original, and once more with a coprocessor that rounds to 24 bits instead of 53: where that
                                               changes a result, a native library may differ, too
  python native/run_tests.py --reach xonline   the usual tests and those of in_c, and then how many functions of the original have run while they went on, how
                                               many are on the list of those that no run reaches (native/tests/not_reached.py), and the names of the others.
                                               Ends with 1 if a function of that list has run after all

The original's code is read in place from your executable (RETAIL_XBE, see README.md) and runs in the emulator Unicorn; the native library runs as a
program of its own, for another processor in the emulator qemu, for Windows under Wine. How the two are compared stands in native/tests/beside.py for the
libraries that only compute and for sound, in native/system/tests/runs.py for those of which each step is compared, and in native/xnet/tests/consoles.py for
the network, the online service and the title: there `mixed` stands for one console with the original and one with the first build, and
`mixed-x86-64-clang` for the same with another build.

A build that this computer cannot make is NOT RUN, with the reason. Ends with 1 if a result differs by more than docs/NATIVE_TESTS.md allows, if a check of
clang names a place that native/tests/known_findings.py does not have, or if the original, or clang or gcc for x86 with 32 bits, was not run."""
import collections
import concurrent.futures
import functools
import importlib
import importlib.util
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(HERE, 'tests')]
import build  # noqa: E402

sys.path += [os.path.join(HERE, folder, 'tests') for folder in ('system', *build.LIBRARIES)]
BUILDS = {'-'.join(b): b for b in (('x86-32', 'clang'), ('x86-32', 'gcc'), ('x86-64', 'clang'), ('arm32', 'clang'), ('arm64', 'clang'))}
WINDOWS = 'x86-32-windows', 'x86-64-windows'     # with clang, under Wine
BUILDS.update({name: (name, 'clang') for name in WINDOWS})
BUILDS['x86-64-gcc'] = 'x86-64', 'gcc'
BUILDS['x86-64-windows-gcc'] = 'x86-64-windows', 'gcc'
NEEDED = list(BUILDS)[:2]
WORKERS = min(12, os.cpu_count() or 1)
OF_RANDOM_FAULTS = '--seed', '--count', '--fault'                 # options with a number, only for --random-faults
FAULTS_AT_ONCE = 4                               # libraries with a fault that run at the same time
# The checks of clang for undefined behavior. The second option leaves out what the sources do on purpose and the options in build.py allow: a method that is
# called without an object asks for that itself (null), numbers may stand at any address (alignment), a table has functions for several kinds of records
# (function), and memcpy may get 0 for no bytes (nonnull-attribute)
UNDEFINED = ['-fsanitize=undefined', '-fno-sanitize=null,alignment,function,nonnull-attribute']
# The same together with the check of each access to memory. The program goes on after a fault, and a report names lines and all functions on the way there
BOTH_CHECKS = ['-fsanitize=address', '-fsanitize-recover=address', '-gline-tables-only', '-fno-omit-frame-pointer', *UNDEFINED]
# The linker puts lists together out of variables of these libraries: with this option there are no gaps between them, and none of the variables is watched
WITH_LISTS = 'xpp', 'voice', 'gamepads', 'title', 'pc', 'pc_steps', 'pc_runs'
WITHOUT_GAPS = ['-mllvm', '-asan-globals=0']
# In these libraries the checks have found faults that no other build shows. There the usual run has them, too, because they take less than ten seconds more
ALWAYS_CHECKED = 'bink', 'libcmt', 'xpp', 'xvoice'
# The builds that only run if somebody asks, as rows for --asked: the name of a row, the builds, and the options for the compilers. docs/NATIVE_TESTS.md says
# what each is good for
ON_X86 = ['x86-32-clang', 'x86-32-gcc', 'x86-64-clang', 'x86-64-gcc']
ASKED = [('other builds', ['x86-64-gcc', 'x86-64-windows-gcc', 'arm32-clang'], []), ('-O0', ON_X86, ['-O0']), ('-O3', ON_X86, ['-O3']),
         ('each calculation', ['x86-32-clang'], UNDEFINED), ('both checks', ['x86-64-clang'], BOTH_CHECKS)]
# For the time that --asked says first, measured on a PC with 12 processors free and all built: the seconds that a library takes for all these rows if it runs
# alone, 20 at most if it is not here; and how much of that side by side saves
SECONDS_ASKED = {'xonline': 300, 'pc': 150, 'title': 120, 'xnet': 90, 'd3d8': 90, 'voice': 90, 'xvoice': 60, 'dsound': 60, 'xpp': 60, 'pc_steps': 60,
                 'bink': 50}
SIDE_BY_SIDE = 1.5
NAMED = os.environ.get('RETAIL_XBE')
EXECUTABLE = NAMED or os.path.join(os.path.dirname(ROOT), 'default.xbe')        # as in tools/image.py
os.environ['RETAIL_XBE'] = EXECUTABLE           # the native programs take the values from it that the sources do not have: native/values/values.h


@functools.lru_cache(None)
def wrong_executable():
    """What is wrong with the file that should be the executable of the game, in the sentence that the programs say (native/values/executable_check.c), or an
    empty string: also where no compiler can build that program."""
    if build.missing('x86-32', 'clang') and build.missing('x86-32', 'gcc'):
        return ''
    check = os.path.join(os.path.dirname(build.build_to_compare_with('values')), 'executable_check')
    done = subprocess.run([check, EXECUTABLE], capture_output=True, encoding='utf-8', errors='replace')
    return done.stdout.strip() if done.returncode else ''


def lacking(library):
    """What this computer lacks for the original, or an empty string: also for what is compared with nothing of it."""
    if library in ('values', 'pc', 'pc_runs'):
        return ''
    for package in ('unicorn', 'capstone'):
        if importlib.util.find_spec(package) is None:
            return f'the Python package {package} is not installed (pip install -r requirements.txt, see docs/NATIVE.md)'
    if not os.path.exists(EXECUTABLE):
        return (f'there is no file {NAMED}, which the variable RETAIL_XBE names' if NAMED
                else 'the executable of the game is not there: set the variable RETAIL_XBE of the environment to the path of default.xbe from your own copy')
    if wrong_executable():
        return wrong_executable()
    # clang builds what helps the emulator: with floating point numbers, with chips, and a console around the original. zlib needs nothing of that
    for tool in [build.compiler_name('clang')] * (library != 'zlib') + ['lld-link', 'nm'] * bool(build.consoles(library)):
        if not shutil.which(tool):
            return build.not_installed(tool)
    return ''


@functools.lru_cache(None)                            # once for all: it is asked from several threads later, and a module must not be loaded in two
def tests_of(library):
    """The test of a library, or None if it cannot be read without what this computer lacks: the emulator or the executable."""
    try:
        return importlib.import_module('test_' + library)
    except Exception:                                # another file in the place of the executable can bring any of them
        if lacking(library):
            return None
        raise


def chosen_parts(words):
    """library -> the parts that the words name. A word is a library, or a piece of the names of parts, such as `zlib.pack`."""
    chosen = {}
    for library in build.LIBRARIES:
        tests = tests_of(library)
        parts = [part for part in (tests.TESTS.parts if tests else [''])
                 if not words or any(word == library or word not in build.LIBRARIES and word in f'{library}.{part}' for word in words)]
        if parts:
            chosen[library] = parts
    return chosen


def unread():
    """The libraries whose runs are not known on this computer, because their tests need what it lacks."""
    return [library for library in build.LIBRARIES if not tests_of(library)]


def what_stops(flags, chosen, words, others):
    """Why the requested runs cannot begin, or an empty string. For ordinary comparisons run_library reports a missing original."""
    if flags & {'--asked', '--random-faults'} and others:
        return '--asked and --random-faults have builds and options of their own: they go without --on and --option.'
    if flags & set(OF_RANDOM_FAULTS) and '--random-faults' not in flags:
        return f'{", ".join(OF_RANDOM_FAULTS)} are for --random-faults.'
    if '--random-faults' in flags and (not words or not set(words) <= set(build.LIBRARIES)):
        return '--random-faults takes the names of libraries, such as zlib.'
    for word in words:
        if not chosen_parts([word]):
            unknown = unread()
            if unknown:
                return f'Cannot check the run name "{word}". Some tests could not load because {lacking(unknown[0])}.'
            return f'No library or run matches "{word}".'
    if flags & {'--show', '--faults'} and build.missing('x86-32', 'clang'):
        return build.missing('x86-32', 'clang')
    if '--random-faults' in flags:
        import random_faults
        if set(words) & set(random_faults.LEFT_OUT):
            return f'{", ".join(sorted(set(words) & set(random_faults.LEFT_OUT)))} gets no random faults: docs/NATIVE_FAULTS.md says why.'
        if random_faults.missing():
            return random_faults.missing()
    for library in chosen:
        if flags & {'--show', '--faults'} and not tests_of(library):
            return f'{library}: {lacking(library)}'
        # A group of cases can load without the emulator, but search_faults still asks it for answers.
        if flags & {'--rounding', '--reach', '--random-faults'} or ('--faults' in flags and tests_of(library).TESTS.unit == 'cases'):
            reason = lacking(library)
            if reason:
                return f'{library}: {reason}'
    return ''


def told(library, part, count, results):
    """What there is to say about a part, as lines."""
    unit = tests_of(library).TESTS.unit
    equal = [name for name, (good, said) in results.items() if good and not said and name != 'original']
    lines = [f'{library + "." + part:36} {count:5} {unit:18} ' + ('equal: ' + ', '.join(equal) if equal else '')]
    return lines + [f'    {name:14} {"" if good else "DIFFERS: "}{said}' for name, (good, said) in results.items() if said or not good]


def is_extra(library, name):
    """Whether this build only runs if --on asks for it, so that the usual run stays as fast as it is: those of gcc with 64 bits, and on an ARM with 32 what has
    its memory at the addresses of the console, the libraries that run on native/system and the title."""
    row = build.LIBRARIES[library]
    return name in ('x86-64-gcc', 'x86-64-windows-gcc') or name == 'arm32-clang' and bool(row.on_system or row.symbols)


def builds_of(library, wanted, left_out=()):
    """The builds of a library that shall run: those that were asked for, otherwise all that it is made for, but none of left_out and no extra ones."""
    return [name for name in BUILDS if name in wanted or not wanted and name not in left_out and not is_extra(library, name)
            and not build.not_made_for(library, BUILDS[name][0])]


def run_library(pool, compilers, library, parts, builds, options, with_original=True):
    """Builds one library and runs its tests. Returns lines to print, how many cases or entries were compared, and what is not good. with_original: whether the
    original runs beside it again, if it has to; a library that only computes always has its results."""
    lines, failed, programs, count = [], [], {}, 0
    reason = lacking(library)
    if reason:
        lines.append(f'{library}: the original was NOT RUN, {reason}')
        failed.append(f'{library} was not compared with the original')
    tests = tests_of(library)
    if not tests or reason and tests.TESTS.unit == 'cases':
        return lines, count, failed                   # the cases come from the original
    for name in builds:
        why = build.missing(*BUILDS[name], library)
        if why:
            lines.append(f'{library}, {name}: NOT RUN, {why}')
            failed += [f'{library} was not run on {name}'] if name in NEEDED else []
            continue
        try:
            programs[name] = build.build(library, *BUILDS[name], options, pool=compilers), build.PROCESSORS[BUILDS[name][0]][2]
            for other in getattr(tests.TESTS, 'beside', ()):
                build.build_to_compare_with(other, pool=compilers)
        except RuntimeError as error:
            failed.append(str(error))
    for part, size, results in tests.TESTS.run(pool, parts, programs, with_original and not reason) if programs else ():
        lines += told(library, part, size, results)
        failed += [f'{library}.{part}, {name}' for name, (good, _) in results.items() if not good]
        count += size
    return lines, count, failed


def listen_to_checks(folder):
    """Has the checks of the compilers (-fsanitize) write what they find into files in this folder: the tests do not show what a program prints. They must not
    start a program of their own for the names of functions, because the threads of a console have too little room for that. And the program goes on afterwards,
    as far as it was built for that (-fsanitize-recover)."""
    for variable in ('UBSAN_OPTIONS', 'ASAN_OPTIONS'):
        os.environ[variable] = f'{os.environ.get(variable, "")}:symbolize=0:halt_on_error=0:exitcode=0:log_path={folder}/found'.strip(':')


def functions_at(program, places):
    """The functions of a program at these places, the innermost first, as (its name, its file and the line). A place is what a report has behind the name of
    the program. A function that was put into another one stands there with it."""
    said = subprocess.run(['addr2line', '-i', '-f', '-C', '-e', program, *places], capture_output=True, text=True).stdout.splitlines()
    copies = os.path.join('build', 'native', 'sources', '')
    for name, file in zip(said[::2], said[1::2]):
        file = os.path.relpath(file.split(' ')[0], ROOT) if file.startswith(ROOT) else file.split(' ')[0]
        yield name, file.removeprefix(copies).split(os.sep, 1)[1] if file.startswith(copies) else file


def places_in(report):
    """What a report of the address sanitizer names, in a line each: the kind, and the first function of a library on the way there. Memory that was lost
    has the functions that took it."""
    kinds = r'(ERROR: AddressSanitizer: \S+|(?:Direct|Indirect) leak)(.*?)(?=ERROR: |Direct leak|Indirect leak|SUMMARY: |\Z)'
    for what, frames in re.findall(kinds, report, re.S):
        found = re.findall(r'#\d+ 0x[0-9a-f]+ +\((.+?)\+(0x[0-9a-f]+)\)', frames)
        program = next((program for program, _ in found if program.startswith(build.OUT)), None)
        way = [*functions_at(program, [place for of, place in found if of == program])] if program else []
        name, file = next((one for one in way if one[1].startswith('src' + os.sep)), way[0] if way else ('?', '?'))
        yield f'{"memory is lost that was taken" if "leak" in what else what.split()[-1]} in {name} ({file})'


def what_checks_found(folder):
    """What the checks have found: a dictionary from the line that names a place to the number of programs that have been there. What stands in
    native/tests/known_findings.py, with the reason why it stays, is left out."""
    import known_findings
    count = collections.Counter()
    for name in os.listdir(folder):
        with open(os.path.join(folder, name), encoding='utf-8', errors='replace') as f:
            report = f.read()
        count.update({re.sub(r'0x[0-9a-f]+', '..', line.strip().replace(ROOT + os.sep, '')) for line in report.split('\n') if 'runtime error:' in line})
        count.update(set(places_in(report)))
    return {line: programs for line, programs in count.items() if not known_findings.reason_for(line)}


def set_aside(program, library, number):
    """Copies what was built with a fault into a folder of its own, because the next one is built at the same place. Returns the path of the program there."""
    place, name = os.path.split(program)
    folder, ending = os.path.join(place, str(number)), os.path.splitext(name)[1]
    os.makedirs(folder, exist_ok=True)
    # besides the program what describes its records, for a library of native/system with 64 bits, and the other programs of the library
    for file in (name, name + '.layouts', *(other + ending for other in build.LIBRARIES[library].also)):
        if os.path.exists(os.path.join(place, file)):
            shutil.copy2(os.path.join(place, file), os.path.join(folder, file))
    return os.path.join(folder, name)


def search_faults(pool, chosen):
    """Builds each library with each of its faults and runs its tests. Returns the exit code: 0 if each fault is found that this computer can build."""
    def finders(library, parts, program, processor):
        """The parts that find the fault in this program. processor: for which it is built if that matters; then it has the name of that build, because the
        results of some builds may differ in more than those of others."""
        name = next(name for name, of in BUILDS.items() if of == (processor[0], 'clang')) if processor else 'faulty'
        runner = build.PROCESSORS[processor[0]][2] if processor else []
        tests, programs = tests_of(library), {name: (program, runner)}
        if tests.TESTS.unit != 'cases':               # the right one is as good as the original here, and faster
            programs['right'] = build.build(library, *processor), runner
        return [part for part, _, results in tests.TESTS.run(pool, parts, programs, tests.TESTS.unit == 'cases') if not results[name][0]]
    missed, waiting, not_run = 0, [], 0
    with concurrent.futures.ThreadPoolExecutor(FAULTS_AT_ONCE) as threads:
        for library, parts in chosen.items():
            for number, (file, right, wrong, meaning, *processor) in enumerate(tests_of(library).FAULTS):
                why = processor and build.missing(processor[0], 'clang')
                if why:
                    print(f'{library}, {file}: {meaning}\n    NOT RUN, {why}', flush=True)
                    not_run += 1
                    continue
                program = set_aside(build.build(library, *processor, fault=(file, right, wrong)), library, number)
                waiting.append((f'{library}, {file}: {meaning}', threads.submit(finders, library, parts, program, processor)))
        for what, result in waiting:
            found = result.result()
            print(f'{what}\n    ' + (f'found by {", ".join(found)}' if found else 'NOT FOUND'), flush=True)
            missed += not found
    print(f'\n{len(waiting) - missed} of {len(waiting)} faults were found' + f', and {not_run} more were NOT RUN' * bool(not_run))
    return 1 if missed else 0


def compare_in_c():
    """Runs the tests of in_c, which call functions of the original one by one, for --reach. Returns what is not good."""
    done = subprocess.run([sys.executable, os.path.join(ROOT, 'in_c', 'run_tests.py')], capture_output=True, text=True)
    print(f'in_c/run_tests.py: {(done.stdout.strip() or done.stderr.strip()).splitlines()[-1]}', flush=True)
    return ['in_c/run_tests.py'] if done.returncode else []


def show_reach(chosen, marks):
    """Says for each folder of src/ that these libraries come from how many of its functions have run in the original, how many are listed as not reached, and
    names the others. marks: what the emulators have written, see Reach in in_c/tests/original.py. Returns those that are listed and have run."""
    import not_reached
    import original
    wrong, folders = [], dict.fromkeys(build.LIBRARIES[library].folder or library for library in chosen if build.LIBRARIES[library].sources)
    for library in [*folders, 'imports'] if len(chosen) == len(build.LIBRARIES) else folders:
        functions = {address: (name, file) for address, (name, folder, file) in original.library_functions().items() if folder == library}
        listed, others = not_reached.listed(library, functions), {}
        for address, (name, file) in functions.items():
            if marks[address] and address in listed:
                wrong.append(f'{library}: {name} ({address:x}) has run, so it does not belong into native/tests/not_reached.py anymore')
            elif not marks[address] and address not in listed:
                others.setdefault(file, []).append(f'{name} ({address:x})')
        print(f'\n{library}: {sum(marks[address] != 0 for address in functions)} of {len(functions)} functions of the original have run'
              + (f'; on the list of those that no run reaches: {len(listed)}' if listed else '') + ('. Without a reason these have not:' if others else ''))
        for file, names in sorted(others.items()):
            print(f'    {file}: ' + ', '.join(names))
    return wrong


def show_rounding(pool, chosen):
    for library, parts in chosen.items():
        if hasattr(tests_of(library).TESTS, 'round_to_floats'):
            for part, size, said in tests_of(library).TESTS.round_to_floats(pool, parts):
                print(f'{library + "." + part:36} {size:5} cases              {said}', flush=True)
    return 0


def minutes_for(chosen):
    """How long --asked takes for these libraries. What counts is the longest one, or what all of them ask of the processors together."""
    seconds = [SECONDS_ASKED.get(library, 20) for library in chosen]
    return math.ceil(max(*seconds, sum(seconds) / SIDE_BY_SIDE, 0) / 60)


def checks_for(library):
    """The options for a build with both checks."""
    return BOTH_CHECKS + WITHOUT_GAPS * (library in WITH_LISTS)


def run_usual(pool, compilers, library, parts, builds):
    """What runs if nobody asks for a build or an option: run_library, and one more line for the build with both checks, if this library has it here."""
    lines, count, failed = run_library(pool, compilers, library, parts, builds, [])
    if library in ALWAYS_CHECKED and not build.missing('x86-64', 'clang') and not lacking(library):
        start = time.time()
        said, _, bad = run_library(pool, compilers, library, parts, ['x86-64-clang'], checks_for(library), with_original=False)
        lines += [f'{library}, x86-64-clang with both checks of clang: {len(bad)} failures in {time.time() - start:.0f} s', *troubles(said)]
        failed += [f'{one}, with both checks' for one in bad]
    return lines, count, failed


def troubles(lines):
    """Of the lines of run_library those that tell of something wrong."""
    return [f'    {line.strip()}' for line in lines if 'NOT RUN' in line or 'DIFFERS' in line]


def rows_of(library):
    """The rows of ASKED for a library: the name, the builds that it is made for, and the options."""
    for name, builds, options in ASKED:
        builds = [one for one in builds if not build.not_made_for(library, BUILDS[one][0]) and (options or is_extra(library, one))]
        if builds:
            yield name, builds, checks_for(library) if options == BOTH_CHECKS else options


def run_rows(pool, compilers, library, parts):
    """Runs a library in all rows of ASKED, one after the other, and prints a line for each as soon as it is done. Returns what run_library does, but no
    lines."""
    count, failed = 0, []
    for name, builds, options in rows_of(library):
        start = time.time()
        said, size, bad = run_library(pool, compilers, library, parts, builds, options)
        row = f'{library}, {name} ({", ".join(builds)}): {len(bad)} failures in {time.time() - start:.0f} s'
        print('\n'.join([row, *troubles(said)]), flush=True)
        count, failed = count + size, failed + [f'{one}, {name}' for one in bad]
    return [], count, failed


def compare(pool, chosen, builds, options, asked=False):
    """Builds and runs all that was chosen, and prints what each part comes to. Returns how much was compared, by its unit, and what is not good. asked: with
    all rows of ASKED."""
    count, failed = {}, []
    wrong_executable()                                # it is asked here first, because the threads below ask at the same time
    left_out = [] if builds or asked else [name for name in WINDOWS if build.missing(*BUILDS[name])]
    for name in left_out:
        print(f'Nothing runs for {name} here: {build.missing(*BUILDS[name])}.', flush=True)
    # each library is built and run in a thread of its own; all share the compilers and the processes
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as compilers, concurrent.futures.ThreadPoolExecutor(len(chosen)) as threads:
        waiting = {library: threads.submit(run_rows, pool, compilers, library, parts) if asked else
                   threads.submit(run_library, pool, compilers, library, parts, builds_of(library, builds, left_out), options) if builds or options else
                   threads.submit(run_usual, pool, compilers, library, parts, builds_of(library, builds, left_out))
                   for library, parts in chosen.items()}
        for library, result in waiting.items():
            lines, size, bad = result.result()
            if lines:
                print('\n'.join(lines), flush=True)
            if hasattr(tests_of(library), 'LEFT_OUT'):       # values that stand only in the executable are not here
                print(f'{library} leaves out: {tests_of(library).LEFT_OUT}.', flush=True)
            if size:
                unit = tests_of(library).TESTS.unit
                count[unit] = count.get(unit, 0) + size
            failed += bad
    return count, failed


def main(words):
    options = [word.split('=', 1)[1] for word in words if word.startswith('--option=')]
    words = [word for word in words if not word.startswith('--option=')]
    builds = [words.pop(i + 1) for i in reversed(range(len(words) - 1)) if words[i] == '--on']
    numbers = {words[i]: words.pop(i + 1) for i in reversed(range(len(words) - 1)) if words[i] in OF_RANDOM_FAULTS}
    flags = {word for word in words if word.startswith('--')}
    words = [word for word in words if word not in flags]
    if '--help' in flags:
        return print(__doc__)
    for word in [*builds, *flags]:
        if word not in (*BUILDS, '--without-the-game', '--on', '--show', '--asked', '--faults', '--random-faults', *OF_RANDOM_FAULTS, '--rounding', '--reach'):
            sys.exit(f'{word} is neither a build nor an option. The builds: {", ".join(BUILDS)}. --help says what the options do.')
    if not all(numbers.get(word, '').isdigit() for word in flags & set(OF_RANDOM_FAULTS)):
        sys.exit(f'{", ".join(OF_RANDOM_FAULTS)} each take a whole number.')
    faults = tuple(int(numbers.get(word, usual)) for word, usual in zip(OF_RANDOM_FAULTS, (1, 40, 0)))
    if {'--without-the-game', '--random-faults'} <= flags:
        if flags - {'--on', '--without-the-game', '--random-faults', *OF_RANDOM_FAULTS} or options:
            sys.exit('Random faults without the game take only --seed, --count and --fault.')
        if not faults[1] or '--fault' in flags and not faults[2]:
            sys.exit('--count and --fault must be positive.')
        import without_the_game
        return without_the_game.run(words, builds, faults)
    if '--without-the-game' in flags or (not flags - {'--on'} and not os.path.isfile(EXECUTABLE)):
        if flags - {'--on', '--without-the-game'} or options:
            sys.exit('Without the game, use library names and optionally --on with a Linux x86 build.')
        import without_the_game
        return without_the_game.run(words, builds)
    chosen = chosen_parts(words)
    reason = what_stops(flags, chosen, words, builds + options)
    if reason:
        sys.exit(reason)
    if '--random-faults' in flags:
        import random_faults
        return 0 if all([random_faults.search(library, *faults) for library in dict.fromkeys(words)]) else 1
    if '--show' in flags:
        runs = [(library, part) for library, parts in chosen.items() for part in parts
                if {part, f'{library}.{part}'} & set(words) and hasattr(tests_of(library).TESTS, 'show')]
        if len(runs) != 1:
            named = [f'{library}.{part}' for library, parts in chosen.items() for part in parts if words and hasattr(tests_of(library).TESTS, 'show')]
            sys.exit('--show takes the whole name of one run, of a library that has such runs'
                     + (', but here are ' + ' and '.join('.'.join(run) for run in runs) if runs
                        else f'. With {" or ".join(words)} there are: {", ".join(named)}.' if named else '.'))
        return 0 if tests_of(runs[0][0]).TESTS.show(runs[0][1], build.build(runs[0][0], options=options)) else 1
    os.makedirs(build.OUT, exist_ok=True)
    if '--reach' in flags:
        import original
        reach = tempfile.NamedTemporaryFile(dir=build.OUT)
        reach.truncate(original.IMAGE_END)
        os.environ[original.REACH] = reach.name
    asked = '--asked' in flags
    if asked:
        print(f'Minutes that this takes: about {minutes_for(chosen)}, and up to twice as many the first time, with building.', flush=True)
    checks = tempfile.TemporaryDirectory(dir=build.OUT)
    listen_to_checks(checks.name)
    start = time.time()
    with concurrent.futures.ProcessPoolExecutor(WORKERS) as pool:
        pool.submit(int).result()                     # the processes begin here, before there are threads
        if '--faults' in flags:
            return search_faults(pool, chosen)
        if '--rounding' in flags:
            return show_rounding(pool, chosen)
        count, failed = compare(pool, chosen, builds, options, asked)
    if '--reach' in flags:
        failed += compare_in_c()
        with open(reach.name, 'rb') as file:
            failed += show_reach(chosen, file.read())
    failed += [f'{programs} programs: {line}' for line, programs in sorted(what_checks_found(checks.name).items(), key=lambda one: (-one[1], one[0]))]
    total = ' and '.join(f'{size} {unit}' for unit, size in count.items())
    print('\n'.join(['', *failed, f'{total or "nothing was compared"} in {time.time() - start:.0f} s, {len(failed)} failures']))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
