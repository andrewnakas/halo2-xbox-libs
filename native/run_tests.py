#!/usr/bin/env python3
"""Builds the libraries of native/build.py and runs each beside the original. Everything that comes out is compared, byte for byte.

  python native/run_tests.py                   all libraries, with clang and gcc for x86 with 32 bits, and with clang for the other processors
  python native/run_tests.py zlib stream       only these libraries, and the parts of a library with such a word in their names, here xnet.stream
                                               and others
  python native/run_tests.py --on x86-32-gcc   only one build; several are possible
  python native/run_tests.py --option=-O3      with one more option for the compilers; several are possible
  python native/run_tests.py --show lease      one run in words: of the network, with what goes over the cable, or of a library that needs the kernel, with
                                               each call of it, such as `files`
  python native/run_tests.py --faults zlib     puts faults into copies of the library, one after the other, and says which parts find each

The original's code is read in place from your executable (RETAIL_XBE, see README.md) and runs in the emulator Unicorn; the native library runs as a
program of its own, on another processor in the emulator qemu. For the libraries that only compute, native/tests/beside.py says how they are compared,
for the base library and those that need a kernel native/system/tests/runs.py, and for the network native/xnet/tests/consoles.py: there `mixed` stands
for one console with the original and one with the first build.

A build that this computer cannot make is NOT RUN, with the reason. Ends with 1 if a result differs, or if the original, or clang or gcc for x86 with
32 bits, was not run."""
import concurrent.futures
import functools
import importlib
import importlib.util
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(HERE, 'tests')]
import build  # noqa: E402

sys.path += [os.path.join(HERE, folder, 'tests') for folder in ('system', *build.LIBRARIES)]
BUILDS = {'-'.join(b): b for b in (('x86-32', 'clang'), ('x86-32', 'gcc'), ('x86-64', 'clang'), ('arm32', 'clang'), ('arm64', 'clang'))}
NEEDED = list(BUILDS)[:2]
WORKERS = min(12, os.cpu_count() or 1)


EXECUTABLE = os.environ.get('RETAIL_XBE') or os.path.join(os.path.dirname(ROOT), 'default.xbe')     # as in tools/image.py


def lacking(library):
    """What this computer lacks for the original, or an empty string."""
    if importlib.util.find_spec('unicorn') is None:
        return 'the Python package unicorn is not installed (pip install unicorn)'
    if not os.path.exists(EXECUTABLE):
        return 'the executable of the game is not there; RETAIL_XBE says where it is, see README.md'
    for tool in ('lld-link', 'nm') if build.LIBRARIES[library].only_32_bits else ():
        if not shutil.which(tool):
            return f'{tool} is not installed'
    return ''


@functools.lru_cache(None)                            # once for all: it is asked from several threads later, and a module must not be loaded in two
def tests_of(library):
    """The test of a library, or None for one that needs the emulator or the executable to begin with, if that is not there."""
    try:
        return importlib.import_module('test_' + library)
    except ModuleNotFoundError as error:
        if error.name != 'unicorn':
            raise
    except FileNotFoundError:                             # tools/image.py reads the executable at once
        if os.path.exists(EXECUTABLE):
            raise
    return None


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


def told(library, part, count, results):
    """What there is to say about a part, as lines."""
    unit = tests_of(library).TESTS.unit
    equal = [name for name, (good, said) in results.items() if good and not said and name != 'original']
    lines = [f'{library + "." + part:36} {count:5} {unit:18} ' + ('equal: ' + ', '.join(equal) if equal else '')]
    return lines + [f'    {name:14} {"" if good else "DIFFERS: "}{said}' for name, (good, said) in results.items() if said or not good]


def run_library(pool, compilers, library, parts, builds, options):
    """Builds one library and runs its tests. Returns lines to print, how many cases or entries were compared, and what is not good."""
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
            if not (build.LIBRARIES[library].only_32_bits and name not in NEEDED):
                lines.append(f'{library}, {name}: NOT RUN, {why}')
                failed += [f'{library} was not run on {name}'] if name in NEEDED else []
            continue
        try:
            programs[name] = build.build(library, *BUILDS[name], options, pool=compilers), build.PROCESSORS[BUILDS[name][0]][2]
            for other in getattr(tests.TESTS, 'beside', ()):
                build.build(other, pool=compilers)
        except RuntimeError as error:
            failed.append(str(error))
    for part, size, results in tests.TESTS.run(pool, parts, programs, not reason) if programs else ():
        lines += told(library, part, size, results)
        failed += [f'{library}.{part}, {name}' for name, (good, _) in results.items() if not good]
        count += size
    return lines, count, failed


def search_faults(pool, chosen):
    """Builds each library with each of its faults and runs its tests. Returns the exit code: 0 if each fault is found."""
    missed = 0
    for library, parts in chosen.items():
        tests = tests_of(library)
        for file, right, wrong, meaning in tests.FAULTS:
            programs = {'faulty': (build.build(library, fault=(file, right, wrong)), None)}
            if tests.TESTS.unit != 'cases':           # the right one is as good as the original here, and faster
                programs['right'] = build.build(library), None
            found = [part for part, _, results in tests.TESTS.run(pool, parts, programs, tests.TESTS.unit == 'cases') if not results['faulty'][0]]
            print(f'{library}, {file}: {meaning}\n    ' + (f'found by {", ".join(found)}' if found else 'NOT FOUND'), flush=True)
            missed += not found
    return 1 if missed else 0


def main(words):
    options = [word.split('=', 1)[1] for word in words if word.startswith('--option=')]
    words = [word for word in words if not word.startswith('--option=')]
    builds = [words.pop(i + 1) for i in reversed(range(len(words) - 1)) if words[i] == '--on']
    flags = {word for word in words if word.startswith('--')}
    chosen = chosen_parts([word for word in words if word not in flags])
    unread = [library for library in build.LIBRARIES if not tests_of(library)]
    if not chosen and unread and not flags - {'--show', '--faults'}:
        sys.exit(f'No run of that name is known here, but those of {", ".join(unread)} are left out: {lacking(unread[0])}')
    if not chosen or set(builds) - set(BUILDS) or flags - {'--on', '--show', '--faults'}:
        sys.exit(__doc__)
    if '--show' in flags:
        runs = [(library, part) for library, parts in chosen.items() for part in parts if part in words and build.LIBRARIES[library].only_32_bits]
        if len(runs) != 1:
            sys.exit('--show takes the name of one run, of a library that has such runs')
        return 0 if tests_of(runs[0][0]).TESTS.show(runs[0][1], build.build(runs[0][0], options=options)) else 1
    start = time.time()
    with concurrent.futures.ProcessPoolExecutor(WORKERS) as pool:
        pool.submit(int).result()                     # the processes begin here, before there are threads
        if '--faults' in flags:
            return search_faults(pool, chosen)
        count, failed = {}, []
        # each library is built and run in a thread of its own; all share the compilers and the processes
        with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as compilers, concurrent.futures.ThreadPoolExecutor(len(chosen)) as threads:
            waiting = {library: threads.submit(run_library, pool, compilers, library, parts, [b for b in BUILDS if not builds or b in builds], options)
                       for library, parts in chosen.items()}
            for library, result in waiting.items():
                lines, size, bad = result.result()
                print('\n'.join(lines), flush=True)
                if size:
                    unit = tests_of(library).TESTS.unit
                    count[unit] = count.get(unit, 0) + size
                failed += bad
    total = ' and '.join(f'{size} {unit}' for unit, size in count.items())
    print(f'\n{total or "nothing was compared"} in {time.time() - start:.0f} s, {len(failed)} failures')
    print('\n'.join(failed), end='\n' if failed else '')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
