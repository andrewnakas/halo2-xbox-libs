"""List the functions missed by 64-bit clang without the game. See docs/NATIVE_TESTS.md.

Media programs count compiled definitions. For the other libraries count an entry once if any program reaches its body,
even if more than one archive compiles the file. Count source functions with addresses, plus the public graphics
calls that only occur inline. Compiler-generated cleanup code has no separate C++ body.
"""
import re
from collections import defaultdict
from pathlib import Path

import build
import media_reach
import reached
import without_the_game as suite

LIBRARIES = *media_reach.LIBRARIES, 'd3d8', 'other', 'xapilib', 'crt', 'initializers'
ROOT = Path(build.ROOT)
MARKER = re.compile(r'^// @(?:retail|symbol \?\?[01]\S+) 0x([0-9a-f]+)', re.M)
SKIP = re.compile('signature|cipher|secure|crypt|digest|logon|sign_in|player_slots|key', re.I)
# The two files also have forward declarations. Require a body.
INLINE = re.compile(r'^(\t*)(?:extern "C" )?(?:volatile )?\w+ \*?(?:__stdcall |__cdecl )?([\w:]+)\([^;{]*?\)\n\t*\{', re.M)


def entries(library):
    """Look up names by address. Some graphics entries moved to small_functions.cpp."""
    names = {int(a, 16): n for a, n, *_ in (line.split('\t') for line in
             (ROOT / 'docs/RENAMES.tsv').read_text().splitlines()[1:]) if a != '0x000000'}
    paths = list(map(Path, build.paths(library)))
    if '-Dk_include_havok_classes' in build.LIBRARIES[library].options:
        paths.append(ROOT / 'src/initializers/havok_classes.cpp')
    for path in paths:
        if not path.is_relative_to(ROOT / 'src') or path.stem in ('content', 'find_content', 'signatures', 'title_update'):
            continue
        copy = Path(build.OUT) / 'sources' / library / path.relative_to(ROOT)
        text = copy.read_text()
        file = path.relative_to(ROOT / 'src').as_posix()
        if file in ('d3d8/inlined.cpp', 'd3d8/palette.cpp'):
            for match in INLINE.finditer(text):
                prefix = ('', 'D3D::', 'D3D::PixelJar::')[len(match[1])]
                yield file, 'inline', prefix + match[2], text.count('\n', 0, match.end()) + 1
            continue
        markers = [(m.start(), int(m[1], 16)) for m in MARKER.finditer(text)]
        if library == 'crt' and path.name == 'heap.cpp':
            markers.extend([(text.index('operator new('), 0x3202bb), (text.index('operator delete('), 0x321379)])
        for start, address in sorted(markers):
            if address not in names or SKIP.search(names[address]):
                continue
            brace = text.index('{', start)
            if '\n// @retail ' in text[start:brace]:
                raise ValueError(f'No body at {address:x} in {path.name}')
            line = text.count('\n', 0, brace) + 1
            yield file, f'{address:06x}', names[address], line


def reason(file, name):
    """Group by the first missing requirement. A new entry defaults to needing a caller."""
    if name == 'd3d_fill_unused_table':
        return 'No caller in the public API for this unused startup table'
    if file == 'device.cpp' or name in (
            'Direct3D_CreateDevice', 'D3DDevice_Reset', 'D3DDevice_Release', 'd3d_set_first_states', 'd3d_linear_format',
            'd3d_set_picture_states', 'd3d_draw_picture', 'd3d_draw_scaled_copy', 'd3d_swap_by_copy',
            'd3d_save_states', 'd3d_restore_states', 'd3d_tile_pitch', 'd3d_send_first_3d_state', 'd3d_bind_objects'):
        return 'Game tables for graphics startup, picture copies or format presets'
    if file in ('chip_setup.cpp', 'miniport.cpp', 'interrupts.cpp', 'video_mode.cpp', 'film.cpp') or name in (
            'd3d_target_front_buffer', 'd3d_save_targets', 'd3d_restore_targets', 'd3d_flip_command', 'd3d_swap_by_flip',
            'd3d_switch_display_mode', 'd3d_finish_swap', 'D3DDevice_Swap',
            'D3DDevice_SetFlickerFilter', 'D3DDevice_SetGammaRamp', 'D3DDevice_SetSoftDisplayFilter', 'd3d_set_flicker_filter',
            'D3DDevice_PersistDisplay', 'd3d_create_picture'):
        return 'Device needed for display, interrupts or capture'
    if file == 'patches.cpp' or name in (
            'd3d_create_push_buffer', 'd3d_set_fence', 'd3d_distance_to_fence', 'd3d_find_fence',
            'd3d_read_position', 'd3d_read_position_for_wait', 'd3d_wait_for_fence', 'd3d_make_space',
            'd3d_kick', 'd3d_kick_and_wait', 'd3d_flush_write_buffer',
            'd3d_set_tile', 'D3DDevice_MakeSpace', 'd3d_answer_question', 'd3d_end_mmx_and_stop', 'D3DDevice_KickPushBuffer',
            'D3DDevice_IsBusy', 'D3D::MakeRequestedSpace', 'MakeRequestedSpace', 'D3D::SetFence'):
        return 'Device needed for command consumption, fences, registers or debugger'
    if file == 'register_objects.cpp' and not name.startswith(('construct_', 'destroy_')):
        return 'Game constructors represented by compiler stand-ins'
    if file in ('register_objects.cpp', 'online_requests.cpp', 'havok_default_filter.cpp'):
        return 'Game objects, constructors or callback tables'
    if name in ('XLaunchNewImageA', 'XWriteTitleInfoAndRebootA', 'XapipUpdateSaveDDriveMappingToLaunchPage',
                'XapipLaunchNewImageInternal', 'XapiCopySectionToFile', 'XapiBootToDash', 'XLoadSectionByHandle',
                'XFreeSectionByHandle', 'section_load', 'section_free', 'XGetSectionSize'):
        return 'Game sections, certificate or next title'
    if file in ('power_down.cpp', 'forwarding.cpp', 'heap_failures.cpp') or name in (
            'XapiRestrictCodeSelectorLimit', 'RaiseException', 'XSaveFloatingPointStateForDpc', 'XRestoreFloatingPointStateForDpc'):
        return 'Device or kernel service needed for interrupts, exceptions or debugger'
    if file in ('heap_sharelock.cpp', 'heap_spinlock.cpp') and name.endswith((
            'create_semaphore', 'wait', 'wake', 'wait_exclusive', 'wait_shared')):
        return 'No competing thread at a lock in the PC heap runs'
    if name in ('_purecall', 'exit_program_at_once', '_amsg_exit', '_mtdeletelocks', '_NMSG_WRITE', '_FF_MSGBANNER', 'float_not_loaded'):
        return 'No fatal startup or termination error in the test program'
    return 'No public call in these runs takes this path'


def measure(name, programs, read_counts):
    """Build each program once. Run only the checks for this library with counters enabled."""
    target = suite.target(name)
    if target not in programs:
        options = [*suite.options_for(target), *reached.OPTIONS]
        extra = build.console_of(target, 'linux') if build.LIBRARIES[target].own_is_all else []
        programs[target] = build.build(target, 'x86-64', 'clang', options, own_files=[*extra, reached.END])
    program = programs[target]

    def check():
        for error in suite.checks(name, {'x86-64-clang': (program, [])}):
            raise RuntimeError(f'{name} {error}')

    counts = read_counts([program], check)
    if not counts:
        raise RuntimeError(f'{name} wrote no counters')
    return counts


def source_lines(subjects, programs):
    """Include the PC examples and shared CRT sources. Fault searches use only the named subject."""
    hits = defaultdict(set)
    checks = [name for name in subjects if name not in media_reach.LIBRARIES]
    if set(subjects).intersection(suite.PC_RULES):
        checks = [*suite.PC_RULES, 'pc_runs', 'pc', *checks]
    if 'crt' in subjects:
        checks.append('libcmt')
    for name in dict.fromkeys(checks):
        counts = measure(name, programs, reached.counts_of)
        for path, regions in counts.items():
            if Path(path).parts[-3:-2] == ('src',):
                archive, _, folder, file = Path(path).parts[-4:]
                hits[archive, f'{folder}/{file}'].update(first for (first, _, _, _), ran in regions.items() if ran)
    return hits


def report(subjects):
    programs = {}
    hits = source_lines(subjects, programs)
    # A shared file can have different line numbers in two archives after native substitutions.
    shared = set()
    if 'crt' in subjects:
        for file, address, _, line in entries('libcmt'):
            if line in hits['libcmt', file]:
                shared.add((file, address))
    for name in subjects:
        if name in media_reach.LIBRARIES:
            media_reach.inventory(name, measure(name, programs, reached.functions_of))
            continue
        missing = defaultdict(list)
        functions = list(entries(name))
        for file, address, function, line in functions:
            if line not in hits[name, file] and (file, address) not in shared:
                missing[reason(Path(file).name, function)].append(f'{address} {function} ({file})')
        count = sum(map(len, missing.values()))
        print(f'{name} missed {count} of {len(functions)} functions')
        for why, lines in sorted(missing.items()):
            print(f'  {why} ({len(lines)})')
            for line in sorted(lines):
                print('    ' + line)
    return 0
