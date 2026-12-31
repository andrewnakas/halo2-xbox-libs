#!/usr/bin/env python3
"""Runs each original function that has a C version in this folder in an emulator, and its C version beside it, on the same made-up inputs.

  python in_c/run_tests.py             all libraries, about ten seconds
  python in_c/run_tests.py NAME..      only the test files (in_c/tests) or groups in them whose names contain one of these
  python in_c/run_tests.py write       all, also on the other processors below, and writes the list of all functions, docs/IN_C.tsv
  python in_c/run_tests.py --on arm64  the same on another processor, too: each call of a C function is also made in a program for that
                                       processor, on the same numbers, and the results are compared with those of this computer. Names:
                                       arm64, for which it needs lld and the emulator qemu-aarch64, and x86-32

Needs RETAIL_XBE (see README.md), clang and the Python package unicorn, and an x86, whose coprocessor does a few instructions that the emulator does
not do exactly enough. If one of the first three is missing, or what another processor needs, it says NOT RUN and why. Prints a line for each original
function: its address, the C function beside it, how many comparisons there were and what holds: equal, or the largest difference; or why there is no C
version. Ends with 1 if anything differs that should not or was not run, or if a function that is marked as assembly in src/ is missing. IN_C_FLAGS are
more options for clang, for example -fsanitize=undefined, and CLANG is its name if that is not clang."""
import concurrent.futures
import importlib
import importlib.util
import os
import re
import shutil
import sys
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'tests'))
ROOT = os.path.dirname(HERE)
TESTS = ['xvoice_fft', 'xvoice_vectors', 'xvoice_codecs', 'bink', 'libcmt', 'libcmt_math', 'wmadec', 'xnet', 'd3d8', 'rest']
WORKERS = min(12, os.cpu_count() or 1)
COMPILERS = 6         # at the same time
# These take longest, so they begin first.
LONG = ('real', 'crt_pow', 'fragments', 'strings', 'crt_fmod', 'products_and_quotients', 'quotients_of_multiples', 'calculations')


def lacking():
    """What this computer lacks for any of the tests, or an empty string."""
    clang = os.environ.get('CLANG', 'clang')
    if importlib.util.find_spec('unicorn') is None:
        return 'the Python package unicorn is not installed (pip install -r requirements.txt, see docs/NATIVE.md)'
    named = os.environ.get('RETAIL_XBE')
    if not os.path.exists(named or os.path.join(os.path.dirname(ROOT), 'default.xbe')):        # as in tools/image.py
        return (f'there is no file {named}, which the variable RETAIL_XBE names' if named
                else 'the executable of the game is not there: set the variable RETAIL_XBE of the environment to the path of default.xbe from your own copy')
    if not shutil.which(clang):
        return f'{clang} is not installed, which builds the C versions (on Debian or Ubuntu the package clang); the variable CLANG can name another one'
    return ''


def run(test, group, processor):
    """One group of one test file, in one of several processes that run at the same time: what was found, what was found on the other processor, the
    message if it failed."""
    import compare
    import original
    import other_processor
    import ported
    module = importlib.import_module(test)
    compare.FOUND.clear()
    other_processor.FOUND.clear()
    message, versions = '', None
    try:
        versions = ported.Ported(module.LIBRARY, getattr(module, 'TABLES', None), processor)
        getattr(module, group)(original.Original(), versions)
    except (compare.Different, original.Fault) as error:
        message = str(error)
    except Exception:
        message = traceback.format_exc()
    if versions:
        versions.close()
    return compare.FOUND, other_processor.FOUND, message


def describe(count, difference, unit):
    if not count:
        return unit
    if difference:
        return f'differs by up to {difference:.2g} {unit}'
    return 'equal' + (f' ({unit})' if unit else '')


def marked():
    """All functions that are assembly in src/: address -> (file, 'compiler' or 'hand')."""
    out = {}
    for top, _, files in os.walk(os.path.join(ROOT, 'src')):
        for name in files:
            if name.endswith(('.asm', '.c', '.cpp')):
                path = os.path.join(top, name)
                for address, other in re.findall(r'@asm\s+0x([0-9a-f]+)( intel)?', open(path, encoding='utf-8', errors='replace').read()):
                    out[int(address, 16)] = os.path.relpath(path, ROOT).replace(os.sep, '/'), 'compiler' if other else 'hand'
    return out


def write_list(found, without, written, elsewhere):
    """docs/IN_C.tsv, a row for each function; the names are those of docs/words. elsewhere: what merged_there() gives, by processor."""
    import image
    names = {}
    for name in os.listdir(os.path.join(ROOT, 'docs', 'words')):
        for address, word in re.findall(r'^([0-9a-f]{6}) (\S+) \|', open(os.path.join(ROOT, 'docs', 'words', name), encoding='utf-8').read(), re.M):
            names[int(address, 16)] = word
    rows = ['address\tname\tfile\tmade by\tbytes\tin C\tfunction there\twhat holds\ton ' + ' and '.join(elsewhere)]
    for address, (file, maker) in sorted(marked().items()):
        if address in found:
            name, count, difference, unit = found[address]
            other = [f'{p}: {describe_there(there[name])}' for p, there in elsewhere.items() if name in there and there[name][1]]
            called = all(name in there for there in elsewhere.values())
            there = unit if not count else '; '.join(other) or ('equal' if called else 'as a part of others')
            rest = written[address], name, describe(count, difference, unit), there
        else:
            rest = '-', '-', without[address], '-'
        rows.append('\t'.join((f'{address:06x}', names.get(address, '-'), file, maker, str(image.ROWS[address]['n']), *rest)))
    with open(os.path.join(ROOT, 'docs', 'IN_C.tsv'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(rows) + '\n')


def merged(parts):
    """What the groups have found, together: address -> [name, number of comparisons, largest difference, its unit]."""
    found = {}
    for part in parts:
        for address, (name, count, difference, unit) in part.items():
            entry = found.setdefault(address, [name, 0, 0.0, ''])
            if count and not entry[1]:
                entry[0], entry[3] = name, ''        # a comparison of its own counts more than one as a part
            entry[1] += count
            if difference > entry[2]:
                entry[2:] = difference, unit
            elif not entry[2] and (count or not entry[1]):
                entry[3] = unit or entry[3]
    return found


def merged_there(parts):
    """The same for another processor: C function -> [number of calls, largest difference, whether 0 stood for -0, calls that differ]."""
    from other_processor import CALLS_FOR
    found = {}
    for part in parts:
        for called, (count, difference, zeros, differing) in part.items():
            for name in CALLS_FOR.get(called, (called,)):
                entry = found.setdefault(name, [0, 0.0, False, 0])
                entry[:] = entry[0] + count, max(entry[1], difference), entry[2] or zeros, entry[3] + differing
    return {name: entry for name, entry in found.items() if entry[0]}


def describe_there(entry):
    count, difference, zeros, differing = entry
    if difference:
        return f'differs by up to {difference:.2g} of the largest number, in {differing} of {count} calls'
    return 'equal' + (' (0 and -0 alike)' if zeros else '')


def main(wanted):
    reason = lacking()
    if reason:
        print(f'NOT RUN, {reason}')
        return 1
    import other_processor
    import ported
    processors = [wanted.pop(i + 1) for i in reversed(range(len(wanted) - 1)) if wanted[i] == '--on'][::-1]
    wanted = [w for w in wanted if w != '--on']
    if any(p not in other_processor.PROCESSORS for p in processors):
        sys.exit('processors: ' + ', '.join(other_processor.PROCESSORS))
    write = wanted == ['write']
    wanted = [] if write else wanted
    if write:
        processors = list(other_processor.PROCESSORS)
    groups, tables, without = [], {}, {}
    for test in TESTS:
        module = importlib.import_module(test)
        without.update(getattr(module, 'WITHOUT', {}))
        if module.GROUPS:
            tables.setdefault(module.LIBRARY, {}).update(getattr(module, 'TABLES', {}))
        groups += [(test, g.__name__) for g in module.GROUPS if not wanted or any(w in f'{test}.{g.__name__}' for w in wanted)]
    if not groups:
        sys.exit('no such test')
    not_run = {p: reason for p in processors if (reason := other_processor.missing(p))}
    libraries = sorted({importlib.import_module(test).LIBRARY for test, _ in groups})
    jobs = [(*group, p) for p in [p for p in processors if p not in not_run] or [None] for group in groups]
    jobs.sort(key=lambda job: LONG.index(job[1]) if job[1] in LONG else len(LONG))
    with concurrent.futures.ThreadPoolExecutor(COMPILERS) as pool:
        built = [pool.submit(ported.build, library, tables[library]) for library in libraries]
        built += [pool.submit(other_processor.build, library, tables[library], p, ported.flags_of(library))
                  for p in processors if p not in not_run for library in libraries]
        for one in built:
            one.result()
    with concurrent.futures.ProcessPoolExecutor(WORKERS) as pool:
        results = list(zip(jobs, pool.map(run, *zip(*jobs))))

    # With several processors the comparisons with the original are made for each of them; they are the same every time.
    first = jobs[0][2]
    found = merged(part for (_, _, p), (part, _, _) in results if p == first)
    elsewhere = {name: merged_there(part for (_, _, p), (_, part, _) in results if p == name) for name in processors if name not in not_run}
    failed = [f'{test}.{group}: {message}' for (test, group, _), (_, _, message) in results if message]
    for address, (name, count, difference, unit) in sorted(found.items()):
        print(f'{address:06x}  {name:38} {count or "-":>6}  {describe(count, difference, unit)}')
    if not wanted:
        for address, reason in sorted(without.items()):
            print(f'{address:06x}  {"-":38} {"-":>6}  no C version: {reason}')
        written = {}
        for library in tables:
            written.update(ported.functions_of(library))
        assembly = marked()
        failed += [f'{a:06x} is assembly in {assembly[a][0]}, but it is neither compared nor listed'
                   for a in sorted(set(assembly) - set(found) - set(without))]
        failed += [f'{a:06x} is no assembly in src/' for a in sorted((set(found) | set(without)) - set(assembly))]
        failed += [f'{a:06x} is compared, but no C file names it' for a in sorted(set(found) - set(written))]
        print(f'{len(assembly)} functions are assembly: {len(found)} compared, {len(without)} without a C version')
        if write and not failed and not not_run:
            write_list(found, without, written, elsewhere)
    print(f'{sum(e[1] for e in found.values())} comparisons, {len(failed)} failures')
    for processor in processors:
        what = other_processor.PROCESSORS[processor][0]
        if processor in not_run:
            print(f'\n{what}: NOT RUN, {not_run[processor]}')
            continue
        there = elsewhere[processor]
        print(f'\n{what}, the C versions there against those of this computer:')
        for name, entry in sorted(there.items()):
            print(f'  {name:38} {entry[0]:>6}  {describe_there(entry)}')
        differing = sum(1 for entry in there.values() if entry[1])
        print(f'{what}: {sum(e[0] for e in there.values())} calls of {len(there)} C functions, {len(there) - differing} equal, '
              f'{differing} differ in their last bits')
    print('\n'.join(failed), end='\n' if failed else '')
    return 1 if failed or not_run else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
