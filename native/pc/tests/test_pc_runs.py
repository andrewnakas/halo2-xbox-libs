"""The runs of native/pc/tests/runs, for all processors. What a run says of its steps, and the files that it leaves, have to be the same as with the build for
x86 with 32 bits, whose kernel test_pc_steps.py has compared step by step. So this shows what 64 bits or another processor change."""
import array
import os
import re
import shutil
import subprocess
import tempfile

import build

TIME_LIMIT = 60                                        # seconds for one run; the longest one takes one, and five in qemu
BY_CHANCE = 'partition0.bytes'                         # has a seed for random numbers, which the network library makes of what lies in the memory at its first start
GOOD_ENDS = {'next_program': 3}                        # how a run ends if all is well: the console restarts, k_exit_restarts in start.cpp. All others end with 0


def play(name, command):
    """Plays a run. Returns its lines, with one more for each file that it has left: the path and the content."""
    folder = tempfile.mkdtemp(prefix='runs-', dir=build.OUT)
    try:
        done = subprocess.run([*command, folder, name], capture_output=True, timeout=TIME_LIMIT)
        log = done.stderr.decode('latin-1').replace('\r\n', '\n')              # it is a text, and on Windows a line of one ends with both
        lines = done.stdout.decode('latin-1').split('\n') + [re.sub(r'^ *[\d.]+ +', 'log: ', line) for line in log.split('\n') if line]
        for path, _, files in sorted(os.walk(folder)):
            for file in sorted(set(files) - {BY_CHANCE}):
                with open(os.path.join(path, file), 'rb') as content:
                    lines.append(f'{os.path.relpath(os.path.join(path, file), folder)}: {content.read().hex()}')
        return [*lines, f'it ends with {done.returncode}']
    except subprocess.TimeoutExpired:
        return [f'it does not end within {TIME_LIMIT} seconds']
    finally:
        shutil.rmtree(folder)


def nearly_the_same(ours, theirs):
    """Whether two lines have the same file with samples of 16 bits, each at most one step apart: gcc rounds some of them in another way (docs/NATIVE_SOUND.md)."""
    if not ours.partition(': ')[0].endswith('.raw') or len(ours) != len(theirs):
        return False
    samples = [array.array('h', bytes.fromhex(line.partition(': ')[2])) for line in (ours, theirs)]
    return all(abs(one - other) <= 1 for one, other in zip(*samples))


def difference(name, ours, theirs, may_round):
    """The first line that differs, in words, or an empty text. A run has to end well, too: two that crash at the same place would be equal."""
    if ours[-1] != f'it ends with {GOOD_ENDS.get(name, 0)}':
        return ', after '.join(line[:200] for line in ours[:-3:-1])
    for ours_line, theirs_line in zip(ours, theirs):
        if ours_line != theirs_line and not (may_round and nearly_the_same(ours_line, theirs_line)):
            return f'"{ours_line[:200]}", and with 32 bits "{theirs_line[:200]}"'
    return '' if len(ours) == len(theirs) else f'{len(ours)} lines, and with 32 bits {len(theirs)}'


class SameWords:
    unit, beside = 'lines', ['pc_runs']

    @property
    def parts(self):
        with open(os.path.join(build.HERE, 'pc', 'tests', 'runs', 'main.cpp'), encoding='utf-8') as file:
            return re.findall(r'\{ "(\w+)", \w+ \}', file.read())

    def run(self, pool, parts, programs, has_original=True):
        """Yields for each run its name, how many lines it has, and a dictionary: the build -> (whether it is good, what is to say)."""
        programs = {kind: program for kind, program in programs.items() if kind != 'right'}
        right = [build.build_to_compare_with('pc_runs')]
        waiting = {name: (pool.submit(play, name, right), {kind: pool.submit(play, name, [*runner, program]) for kind, (program, runner) in programs.items()})
                   for name in parts}
        for name, (theirs, results) in waiting.items():
            wrong = {kind: difference(name, ours.result(), theirs.result(), kind.endswith('gcc')) for kind, ours in results.items()}
            yield name, len(theirs.result()), {kind: (not said, said) for kind, said in wrong.items()}


TESTS = SameWords()
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does, and for which processor it is built. With 32
# bits none of them changes anything
FAULTS = [
    ('other/heap_cache.cpp', 'long mask = ~(page_size - 1);', 'dword mask = ~(page_size - 1);', 'the heap for the network code cuts the upper half of an address off',
     'x86-64'),
    ('xapilib/heap_blocks.cpp', 'k_unit + (k_unit - 1)) & ~(k_unit - 1);', '16 + 15) & ~15;', 'a block of the heap has 16 bytes for the record in front of it', 'x86-64'),
    ('crt/thread_data.cpp', 'void *stack[3]; ', 'void *stack[2]; ', 'the C library finds no thread that has variables of its own', 'x86-64'),
    ('crt/files.cpp', '\tintptr_t handle;\n\tint file;', '\tlong handle;\n\tint file;', 'the C library keeps the lower half of the handle of a file', 'x86-64'),
    ('xapilib/file_io.cpp', '*transferred = overlapped->internal_high;', '*transferred = ((dword *)overlapped)[1];',
     'the size of an overlapped transfer is looked for where it stands with 32 bits', 'arm64'),
    ('pc/system_on_windows.cpp', 'return VirtualAlloc(address, size, MEM_COMMIT',
     'return VirtualAlloc((void *)(size_t)(unsigned long)(size_t)address, size, MEM_COMMIT',
     'the address of memory that is to be used is kept in a `long`', 'x86-64-windows'),
    ('xapilib/file_io.cpp', 'status = NtWriteFile(file, 0, 0, 0, &io, (void *)buffer, size, 0);',
     'status = NtWriteFile(file, 0, 0, 0, (PIO_STATUS_BLOCK)(size_t)(dword)(size_t)&io, (void *)buffer, size, 0);',
     'the address of a record on the stack is cut to 32 bits', 'x86-64-windows'),
    ('pc/threads.cpp', '\tround_as_the_console();\n\tif (setjmp', '\tif (setjmp',
     'a thread of Windows calculates with the 53 bits with which it begins, also for the mathematics of the C library', 'x86-64-windows'),
]
