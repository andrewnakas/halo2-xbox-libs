"""Native runs with answers from the test, a simulated device or another build. No emulator or game is opened."""
import concurrent.futures
import importlib
import multiprocessing
import os
import sys
import tempfile
from dataclasses import replace
from unittest.mock import patch

import build
import own_answers
from native_side import NativeSide
from sample_values import sample


NEED_GAME = {
    'title': 'the title needs the graphics and online startup data of the game',
}

# Runs that have their own checks. Keep the list explicit where a new test might need another table.
NETWORK = """address lease lease_ends lease_taken lease_refused both_choose informed tested_address redirect
ppp ppp_plain_password ppp_server_gone ppp_offers datagrams datagrams_out_of_order router broadcast stream
stream_with_losses long_stream stream_when_counters_wrap one_way_stream unanswered_syn names waits options cable cable_of_the_chip
cable_stays_out leftovers rare_moments rare_moments_of_the_chip lost_piece connects_in_vain nobody_lends lease_never_confirmed lease_of_the_last_time lease_taken_meanwhile
renewal_refused lease_with_a_name lease_odd_offers lease_options_in_the_file lease_options_in_the_name impossible_settings
impossible_leases lease_lists tested_address_alone tested_address_taken informed_by_nobody ppp_odd_offers ppp_opens_late ppp_bargains
ppp_same_number ppp_without_password ppp_gives_no_address ppp_wrong_plain_password ppp_chosen""".split()
SYSTEM = {
    'xapilib': ('files folders searches heap_in_a_random_row memory virtual_memory physical_memory settings picture dates time_zones texts '
                'thread_of_its_own events semaphores mutexes no_more_threads').split(),
    'crt': ('heap new_handler text_with_an_end_mark position_in_a_long_text binary_files read_piece_by_piece '
            'long_texts changed_in_its_place many_streams threads clock end').split(),
    'other': ('heap_with_stacks exactly_what_is_ready heap_of_the_kernel many_pages small_things no_memory two_heaps '
              'heaps_with_locks two_threads chunks_of_odd_lengths long_headers readers_and_writers').split(),
    'xonlines': ['cable'],
}
VOICE = {'with_the_real_codecs', 'over_the_network'}

# Each line also names the builds. All comparisons against the original are left out.
CHECKS = {
    'd3d8': 'draw commands, shaders and textures, skip device startup and state presets that need graphics tables',
    'initializers': 'constants, records and physics descriptors, skip constructor order and objects supplied by the game',
    'bink': 'packed tiles, surfaces, workers and stereo with invented tables',
    'wmadec': 'ASF, file and queue reads, coded frames with invented tables and Fourier tones',
    'xvoice': 'voice mail, chat, pitch and PCM with invented codebooks',
    'values': 'reader and layout checks on made-up files' + ('' if os.geteuid() else ', skip forbidden because root can read the file'),
    'zlib': 'Python zlib, stored blocks, flushes and error returns',
    'xnet': f'{len(NETWORK)} address, lease, PPP, packet and cable runs, skip protected traffic, online services and stress runs',
    'xonline': 'cabinet blocks with made-up LZX tables, skip services that start the online client',
    'libcmt': 'printing, scanning, strings, math and sorting with made-up startup tables',
    'dsound': 'in_a_program with made-up formats and chip tables, skip sound comparisons needing the original',
    'xapilib': 'files, memory, settings, dates, text and threads, skip other startup paths and signed content',
    'crt': 'heap, streams, threads and clock, skip cases needing format, error or language tables',
    'other': 'heap, page and lock checks, skip debugger reports without an answer and signature calls',
    'xonlines': 'cable only, skip signed content',
    'xpp': 'all USB runs with simulated devices',
    'gamepads': 'gamepad reports, motor orders and changes on four ports',
    'voice': 'chat and mail with simulated headsets and codecs, skip real codecs and the protected network run',
    'pc': 'alone, stands_still, usage and no_folder with made-up startup data, skip host sockets and separate example builds',
    'pc_steps': 'PC kernel checks and selected system runs, skip the same cases as the simulated kernel and PC exceptions',
    'pc_runs': f'{len(own_answers.PC)} output and exit checks with made-up startup data, skip signed files and cable traffic, text needs number tables',
}
KINDS = ['x86-64-clang', 'x86-64-gcc', 'x86-32-clang', 'x86-32-gcc']


PC_RULES = {
    'other': 'live blocks, resizing, shared pages, short batches and cleanup',
    'crt': 'streams, allocation, code pages and thread state, skip full error tables',
    'xapilib': 'drives, files, Unicode, waits, clocks and memory, skip content that needs game data',
}


def rule_builds():
    """Direct calls need no 32-bit record layouts. The three system libraries share one PC kernel."""
    direct = {name: replace(build.LIBRARIES[name], on_system=False, fixed_places=False, whole=False,
                            console=[f'{name}/tests/rules.cpp']) for name in ('d3d8', 'initializers')}
    start = direct['initializers']
    start.storage_for = ('initializers',)
    # The smaller library builds only the calculations. Add the constructors called by the tests.
    objects = ['game_objects.cpp', 'simulation_entities.cpp', 'havok_objects.cpp']
    built = {os.path.basename(path) for path in build.paths('initializers')}
    start.sources = [*start.sources, *(file for file in objects if file not in built)]
    if 'havok_classes.cpp' in built:
        start.console.append('initializers/tests/physics.cpp')
    else:
        # The descriptor declarations are in the source itself. Compile it with the test that uses them.
        start.shared = [*start.shared, 'initializers/tests/physics.cpp']
        start.options = [*start.options, '-Dk_include_havok_classes', '-Datexit=title_atexit', '-Dhtons=title_htons']
    direct['d3d8'].console.append('d3d8/tests/resources.cpp')
    console = ['tests/system_rules.cpp', 'pc/tests/clock_of_a_test.cpp', *(f'{name}/tests/rules.cpp' for name in PC_RULES)]
    system = build.Library(needs=['other', 'pc'], layout=build.CHIP_WITH_64_MB, whole_addresses=True, console=console, asked=build.CLOCK,
                           storage_for=('other',))
    return dict(direct, system_rules=system)


def target(library):
    return 'system_rules' if library in PC_RULES else library


def cabinets():
    """Link the two unpacking routines with the test server and the network console."""
    includes = ['-I' + os.path.join(build.HERE, path) for path in
                ('console', '', 'xnet/programs', 'xnet/console', 'xonline/include', 'xonline/console')]
    return build.Library(['lzx.cpp', 'lzx_start.cpp'], folder='xonline', needs=['xnet'], programs=['xnet'],
                         header='method_pointers.h', method_pointers=True, options=[*includes, *build.EIGHTS],
                         shared=['xonline/programs/packages.cpp', 'xonline/programs/ask_server.cpp'])


def own_checks_only():
    """In a worker running a single build there is no second log to compare memory with."""
    from runs import Console
    Console.record_changes = False


def options_for(library):
    # Keep direct tests in their own build folder. Their main replaces the usual console.
    if library in ('initializers', 'd3d8'):
        return ['-UNDEBUG']
    if library == 'wmadec':
        return ['-O0', '-Dk_count_decoder_blocks', '-Wl,--wrap=malloc', '-Wl,--wrap=free']
    # Ask for the format interpreters up front so the linker takes them from crt before scanning libcmt.
    if library == 'system_rules':
        return ['-Wl,-u,_output,-u,_woutput']
    # The record descriptions of the system tests depend on optimization.
    return [] if library in ('xpp', 'voice', *SYSTEM) else ['-O0']


def checks(library, programs, *, parts=None, pool=None, reference=None):
    if library == 'pc_runs':
        yield from own_answers.pc_runs(programs)
        return
    groups = {} if library in PC_RULES and not any(build.has_64_bits(k) for k in programs) else own_answers.groups(library)
    if groups or library == 'dsound':
        for kind, (program, _) in programs.items():
            if library == 'dsound':
                from sound_output import in_a_program
                wrong = own_answers.words(os.path.join(os.path.dirname(program), 'in_a_program'), in_a_program)
                if wrong:
                    yield f'{kind} {wrong}'
            else:
                for part in parts or groups:
                    if wrong := groups[part](program):
                        yield f'{kind} {part} {wrong}'
        return

    tests = importlib.import_module('test_' + library).TESTS
    parts = parts or selected(library, tests.parts)
    extra = {}
    if library in ('xpp', 'voice') and all(build.has_64_bits(kind) for kind in programs):
        compiler = next(iter(programs)).split('-')[-1]
        extra['reference'] = reference or layouts_for(library, compiler)
    if pool is not None:
        yield from results(tests, pool, parts, programs, extra)
        return
    if library in ('voice', 'xpp', 'pc_steps', *SYSTEM):
        initializer = own_checks_only if len(programs) == 1 and library != 'pc_steps' else None
        workers = concurrent.futures.ProcessPoolExecutor(2, mp_context=multiprocessing.get_context('fork'), initializer=initializer)
    else:
        workers = concurrent.futures.ThreadPoolExecutor(1)
    with workers:
        yield from results(tests, workers, parts, programs, extra)


def results(tests, workers, parts, programs, extra):
    pending = set(parts)
    if len(pending) != len(parts):
        yield 'a run was selected twice'
    for name, _, found in tests.run(workers, parts, programs, False, **extra):
        if name not in pending:
            yield f'unexpected or repeated run {name}'
        pending.discard(name)
        for kind in programs.keys() - found.keys():
            yield f'{kind} {name} has no result'
        for kind, (ok, reason) in found.items():
            if not ok:
                yield f'{kind} {name} {reason}'
    for name in sorted(pending):
        yield f'{name} did not run'


def layouts_for(library, compiler):
    return build.build(library, 'x86-32', compiler, [*build.DESCRIBE_RECORDS[compiler], build.ONLY_DESCRIBED])


def selected(library, available):
    parts = available
    if library == 'xnet':
        parts = NETWORK
    elif library == 'pc':
        parts = ['alone', 'stands_still', 'usage', 'no_folder']
    elif library in SYSTEM:
        parts = SYSTEM[library]
    elif library == 'pc_steps':
        wanted = {f'{lib}.{name}' for lib, names in SYSTEM.items() for name in names}
        parts = [part for part in parts if part.startswith('pc.') or part in wanted]
    elif library in ('xpp', 'voice'):
        parts = [part for part in parts if part not in VOICE]
    missing = set(parts) - set(available)
    if missing or not parts:
        raise ValueError(f'check the selection for {library}, missing runs {sorted(missing)}')
    return parts


def kinds_for(library, available, requested):
    """Keep all requested builds that work. By default use up to two for packet logs and one for most other programs."""
    kinds = {k: pair for k, pair in available.items() if not build.not_made_for(library, pair[0])}
    if not kinds:
        return {}, 'needs a runnable 32-bit build'
    if library in ('xpp', 'voice'):
        kinds = {k: (p, c) for k, (p, c) in kinds.items() if not build.try_compiler('x86-32', c, run=False)}
        if not kinds:
            return {}, 'needs 32-bit libraries to describe records'
    if requested or library in ('values', 'zlib', 'libcmt'):
        return kinds, ''
    if library == 'pc_runs':
        return {k: pair for k, pair in kinds.items() if pair[1] == 'clang'}, ''
    if library in ('xnet', 'cabinets'):
        # Prefer two word sizes and two compilers.
        first, last = next(iter(kinds)), next(reversed(kinds))
        return {first: kinds[first], last: kinds[last]}, ''
    # With 32 bits the USB and voice tests need only one build to describe and run the console.
    preferred = 'x86-32-clang' if library in ('xpp', 'voice') else 'x86-64-clang'
    one = preferred if preferred in kinds else next(iter(kinds))
    return {one: kinds[one]}, ''


def try_library(name, available, requested, system_programs):
    """Return success and one line, including the first difference on failure."""
    if name in NEED_GAME:
        return True, f'SKIP {NEED_GAME[name]}'
    library = 'cabinets' if name == 'xonline' else name
    wide = {k: pair for k, pair in available.items() if build.has_64_bits(k)}
    if name in PC_RULES and wide:
        kinds, _ = kinds_for(target(name), wide, requested)
        ok, line = try_builds(name, target(name), kinds, PC_RULES[name], system_programs)
        narrow = {k: pair for k, pair in available.items() if k not in wide}
        if narrow:
            also, more = try_library(name, narrow, requested, system_programs)
            return ok and also, line + ' / ' + more
        return ok, line
    kinds, why = kinds_for(library, available, requested)
    if why:
        return True, 'SKIP ' + why
    note = CHECKS[name]
    if name == 'pc_runs':
        compare = len(kinds) > 1 and any(processor == 'x86-32' for processor, _ in kinds.values())
        note += ', compare files and logs' if compare else ', file comparison needs two builds including one with 32 bits'
    if name in (*SYSTEM, 'pc_steps'):
        note = 'made-up startup data for ' + note
    return try_builds(name, library, kinds, note)


def try_builds(name, library, kinds, note, programs=None):
    if programs is None:
        programs = {}
    options = options_for(library)
    try:
        for kind, (processor, compiler) in kinds.items():
            if kind in programs:
                continue
            with concurrent.futures.ThreadPoolExecutor(3 if compiler == 'clang' else 2) as pool:
                programs[kind] = build.build(library, processor, compiler, options, pool=pool), []
        errors = list(checks(name if library == 'system_rules' else library, programs))
        if name in own_answers.EXAMPLES and 'x86-64-clang' in kinds:
            note += ', docs/NATIVE.md example with 64-bit clang'
            if wrong := own_answers.example(name):
                errors.append('docs/NATIVE.md example: ' + wrong)
    except Exception as error:
        errors = [f'{type(error).__name__} {error}']
    result = 'FAIL ' + ' '.join(errors[0].split())[:450] if errors else 'PASS'
    return not errors, f'{result} ({", ".join(kinds)}) {note}'


FAULTS = 'd3d8', 'initializers', *PC_RULES, 'bink', 'wmadec', 'xvoice', 'xnet', 'xonline', 'voice', 'xpp', 'zlib', 'libcmt', 'gamepads', 'values'


def run(words, builds, faults=None, reach=False):
    if reach:
        import own_reach
        words = words or own_reach.LIBRARIES
        if set(words) - set(own_reach.LIBRARIES) or set(builds) - {'x86-64-clang'}:
            sys.exit('Without the game, --reach uses 64-bit clang. Choose from ' + ', '.join(own_reach.LIBRARIES))
    elif faults:
        import random_faults
        if not words or set(words) - set(FAULTS) or set(builds) - {'x86-64-clang'}:
            sys.exit('Random faults without the game use 64-bit clang. Name libraries from ' + ', '.join(FAULTS))
    elif words == ['whole']:
        words = []
    if reach or faults:
        builds = ['x86-64-clang']
        import reached
        if reason := reached.missing():
            sys.exit(reason)
    libraries = list(dict.fromkeys(words or build.LIBRARIES))
    for name in libraries:
        if name not in build.LIBRARIES:
            sys.exit(f'Unknown library {name}. Choose from {", ".join(build.LIBRARIES)}.')
    if set(builds) - set(KINDS):
        sys.exit('Without the game, choose from ' + ', '.join(KINDS))
    available = {}
    for kind in builds or KINDS:
        processor, compiler = kind.rsplit('-', 1)
        if not build.missing(processor, compiler):
            available[kind] = processor, compiler
    if not available or not builds and 'x86-64-clang' not in available:
        first = (builds or KINDS)[0]
        sys.exit(f'Cannot run {first}. ' + build.missing(*first.rsplit('-', 1)))

    # Keep the temporary input and the test programs local to this command.
    failed = False
    with (tempfile.NamedTemporaryFile(dir=build.OUT) as values,
          patch.dict(os.environ, RETAIL_XBE=values.name),
          patch.dict(build.LIBRARIES, cabinets=cabinets(), **rule_builds()),
          patch.object(build, 'COMPILERS', 2),
          patch.object(NativeSide, 'sample_folder', build.OUT)):
        values.write(sample())
        values.flush()
        if reach:
            return own_reach.report(libraries)
        system_programs = {}
        for name in libraries:
            if faults:
                library = 'cabinets' if name == 'xonline' else name
                _, why = kinds_for(target(library), available, builds)
                if why:
                    sys.exit(f'{name} could not run: {why}')
                failed |= not random_faults.search(name, *faults, without_game=True)
                continue
            ok, line = try_library(name, available, builds, system_programs)
            print(name, line, flush=True)
            failed |= not ok
    return int(failed)
