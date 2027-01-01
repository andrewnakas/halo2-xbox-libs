"""The kernel of native/pc beside the made-up one of native/system: the runs of the libraries that need files, threads, memory and time are played on both,
each by a game in Python that calls the library, and what comes of each call has to be the same. The original is not needed here: those runs have been
compared with it.

Compared are, step by step: the calls of the game with their arguments, the results, what the library has written into the memory of the game, the functions
of the game that it calls, and how much time has passed. What the library asks of the kernel is the same, too, but is not looked at: only what comes of it.

Three kinds of numbers differ, and are not compared by themselves. A handle, an address of memory or the number of a thread has to stand for the same one on the
other side each time (Comparison.same). The times of files are those of the PC's disk. And how much of the memory and of the disk is free is another matter
for a PC."""
import functools
import importlib
import marshal
import shutil
import struct
import traceback

import build
from console_memory import GAME, HEAP, PHYSICAL
from entries import words_of  # native/tests
from kernel_on_a_pc import console_on_a_pc
from runs import PLACES, Failed
from system_kernel import Trouble

LIBRARIES = 'xapilib', 'crt', 'other', 'xonlines'
OWN = 'pc'                                             # own_runs.py: only for the kernel of a PC
# runs that a PC cannot play, and why
NOT_ON_A_PC = {
    'crt.values': 'it looks for each variable where the original has it. In a program for a PC they lie elsewhere',
    **dict.fromkeys(('crt.heap_kinds', 'crt.locks_refused', 'crt.file_without_a_position', 'crt.fatal_error_without_a_text'),
                    'it changes a variable where the original has it'),
    'xapilib.overlapped': 'the disk of the run takes five milliseconds for each transfer. That of the PC is done when the call comes back',
    'xapilib.files_in_other_ways': 'the same',
    'xapilib.space': 'the run fills the disk up to its last byte',
    'xapilib.disk_full_at_start': 'the same',
    'xapilib.sections': 'a program of a PC has no sections that are loaded when they are needed',
    'xapilib.first_start': 'the pictures of the title are in such sections',
    'xapilib.disk_at_rest': 'the disk of a PC has no request that the library could wait for before a restart',
    'xapilib.content_in_long_paths': 'a path of the PC, with the folder of all drives in front, has less than 260 characters, too, so that less is left for that '
                                     'of the console',
    'xonlines.signed_for_the_network': 'the run stands for the online library, which this program does not have, nor the variables that lead there',
    'other.single_functions': 'it asks for functions of the physics library and of the start of the game, which this program does not have',
    **dict.fromkeys(('xapilib.heap_without_memory', 'xapilib.saved_games_refused', 'xapilib.content_refused', 'xapilib.files_refused', 'xapilib.drives_refused',
                     'xapilib.objects_refused', 'xapilib.launches_refused', 'xapilib.updates_refused', 'crt.files_refused', 'crt.file_that_does_not_close',
                     'crt.lengths_refused', 'crt.no_memory_left', 'crt.disk_that_takes_less'),
                    'the kernel of the run refuses one call after the other, or has no memory at that moment. That of a PC does what it is asked for'),
}
FILE_TIMES = 0x01c30000, 0x02000000                    # upper halves of times since 1601: of the made-up console in 2003, and of a PC up to the year 2057
WITHIN = 1 << 20                                       # bytes: no block of memory of a run is longer
# runs whose own demands are met, but whose steps come in another order here, and why
NOT_COMPARED = {
    'xapilib.thread_of_its_own': 'of two threads that can go on the more important one goes first here. The made-up kernel has all of them take turns',
    'other.many_pages': 'the heap goes through its pages by their addresses, and the game in Python, which is the source of the memory, has others to give',
    'other.two_heaps': 'the same',
}
NOT_ON_WINDOWS = 'the test cannot call a method there: heap_functions_on_linux.cpp'       # the runs of the library `other`
ABOUT_FREE_ROOM = 'GlobalMemoryStatus', 'GetDiskFreeSpaceExA'


def tests_of(library):
    return importlib.import_module('own_runs' if library == OWN else 'test_' + library).TESTS


def is_number_of_the_kernel(value):
    """Whether a number can be a handle, an address of memory that the kernel has given out, or the number of a thread."""
    return 0 < value < 0x4000 and value % 4 == 0 or 0x10000 <= value < GAME or GAME + HEAP[1] // 2 <= value < 0xffff0000


class Comparison:
    """Goes through both lists at the same time. Memory is compared as it is after each call of the game: in between the two sides write it down at other
    moments."""

    def __init__(self, ours, theirs):
        self.lists, self.at = (ours, theirs), [0, 0]
        self.memory, self.changed = ({}, {}), set()      # of the game: address of a dword -> its value on each side; and which have changed
        self.there, self.here = {}, {}                 # which number of one side stands for which of the other

    def next_entry(self, side):
        """The next entry of one side that is no memory, or None at the end. What was written before it is noted."""
        entries = self.lists[side]
        while self.at[side] < len(entries) and entries[self.at[side]][0] == 'memory':
            _, address, data = entries[self.at[side]]
            data = data.ljust(-(-len(data) // 4) * 4, b'\0')
            words = {address + 4 * i: value for i, value in enumerate(struct.unpack(f'<{len(data) // 4}I', data))}
            self.memory[side].update(words)
            self.changed.update(words)
            self.at[side] += 1
        return entries[self.at[side]] if self.at[side] < len(entries) else None

    def same(self, ours, theirs, may_be_new=True):
        """Whether two numbers stand for the same. may_be_new: the kernel may give out now what was given back to it before; what the game hands over is
        known."""
        if ours == theirs or self.there.get(ours) == theirs:
            return True
        if not is_number_of_the_kernel(ours) or not is_number_of_the_kernel(theirs):
            return False
        if any(0 < ours - address == theirs - other < WITHIN for address, other in self.there.items()):          # a place in memory that is known
            return True
        if may_be_new:
            self.there.pop(self.here.get(theirs), None)
            self.there[ours], self.here[theirs] = theirs, ours
        return may_be_new

    def same_memory(self):
        """Where the memory of the game differs, in words, or an empty text."""
        def is_time(address):                          # the upper half of a time of a file
            return all(FILE_TIMES[0] <= memory.get(address, 0) < FILE_TIMES[1] for memory in self.memory)
        for address in sorted(self.changed):
            ours, theirs = (memory.get(address, 0) for memory in self.memory)
            if not is_time(address) and not is_time(address + 4) and not self.same(ours, theirs):
                return f'the memory at {address:08x} has {ours:#x}, and there {theirs:#x}'
        self.changed.clear()
        return ''

    def same_entry(self, ours, theirs):
        if ours[0] != theirs[0] or len(ours) != len(theirs):
            return False
        if ours[0] == 'result':
            return self.same(ours[1], theirs[1])
        if ours[0] in ('call', 'kernel'):
            return ours[1] == theirs[1] and len(ours[2]) == len(theirs[2]) and all(
                x == y if isinstance(x, float) else self.same(x, y, may_be_new=ours[0] == 'kernel') for x, y in zip(ours[2], theirs[2]))
        return ours == theirs

    def difference(self):
        """Where the lists differ first, in words, or an empty text."""
        last = 'the start'
        while True:
            ours, theirs = self.next_entry(0), self.next_entry(1)
            if ours and ours[0] == 'looked at':
                self.at[0] += 1
                found = '' if last.startswith(ABOUT_FREE_ROOM) else self.same_memory()
                if found:
                    return f'after {last}: {found}'
                continue
            if ours is None and theirs is None:
                return ''
            if ours is None or theirs is None or not self.same_entry(ours, theirs):
                said = [words_of(entry, places=PLACES).strip() if entry else 'nothing more' for entry in (ours, theirs)]
                return f'after {last}: {said[0]}, and there: {said[1]}'
            if ours[0] == 'call':
                last = words_of(ours)
            self.at = [at + 1 for at in self.at]


def what_counts(log):
    """The entries that are compared: without what the library asks of the kernel, and without memory that is not the game's."""
    return [entry for entry in log if entry[0] in ('call', 'result', 'time', 'looked at') or entry[0] == 'kernel' and entry[1].startswith('the function')
            or entry[0] == 'memory' and GAME <= entry[1] < PHYSICAL[0]]


def play(name, command, reference):
    """Plays a run: on the made-up kernel if there is no command, else on that of the PC. Returns what has failed, and the entries that count."""
    library, run = name.split('.')
    tests = tests_of(library)
    kind = console_on_a_pc(tests.console) if command else tests.console
    folders = set()

    def make_console(**setup):
        console = kind(command or [reference], reference, **setup)
        folders.add(getattr(console.kernel, 'folder', None))
        # Leaves the memory as it is. Comparison.same pairs the addresses; and the time of a file on the PC can look like one
        console.side.sameness.of = bytes
        return console
    function, failed = tests.runs[run], ''
    game = tests.game(run, make_console, **function.setup)
    try:
        function(game)
        game.end()
    except (Failed, Trouble, RuntimeError, OSError) as error:
        failed = f'after {len(game.log)} entries: {error}'
    except Exception:                                  # a run counts on the steps before to be right
        failed = traceback.format_exc()
    game.side.close()
    for folder in filter(None, folders):
        shutil.rmtree(folder)
    return failed, what_counts(game.log)


def one_run(name, command, reference):
    return marshal.dumps(play(name, command, reference))


class Steps:
    unit = 'steps'

    def __init__(self):
        self.made_up = {}                              # run -> what comes of it on the made-up kernel, as a Future: played once, also for many programs

    @functools.cached_property
    def parts(self):
        return [f'{library}.{run}' for library in (OWN, *LIBRARIES) for run in tests_of(library).parts if f'{library}.{run}' not in NOT_ON_A_PC]

    def run(self, pool, parts, programs, has_original=True):
        """Plays these runs on the made-up kernel and with each program. Yields for each run its name, how many entries it has, and what is to say of each.
        The program `right`, which run_tests.py has beside one with a fault, is not needed: the made-up kernel stands for it."""
        programs = {kind: program for kind, program in programs.items() if kind != 'right'}
        reference = {library: build.build_to_compare_with(library) for library in LIBRARIES}
        shape = next((program for program, _ in programs.values() if not program.endswith('.exe')), None) or build.build('pc_steps')
        waiting = {}
        for name in parts:
            library = name.split('.')[0]
            if library != OWN and name not in self.made_up:
                self.made_up[name] = pool.submit(one_run, name, None, reference[library])
            waiting[name] = {kind: pool.submit(one_run, name, [*runner, program], shape) for kind, (program, runner) in programs.items()
                             if not (program.endswith('.exe') and library == 'other')}
        for name, by_kind in waiting.items():
            right = self.made_up.get(name)
            broken, theirs = marshal.loads(right.result()) if right else ('', None)
            results = {kind: (True, NOT_ON_WINDOWS) for kind in programs if kind not in by_kind}
            for kind, result in by_kind.items():
                failed, ours = marshal.loads(result.result())
                said = [failed, broken and f'the made-up kernel: {broken}', right and name not in NOT_COMPARED and Comparison(ours, theirs).difference()]
                results[kind] = not any(said), '; '.join(filter(None, said))
            yield name, len(theirs or ours), results


TESTS = Steps()
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does. Those of the example are in test_pc.py
FAULTS = [
    ('pc/start.cpp', '\tlaunch_data_keep();\n', '', 'the next program does not get what the last one has left for it'),
    ('pc/start.cpp', '\t\tregistration->NotificationRoutine(registration);\n', '', 'nobody is told that the console restarts'),
    ('pc/clock.cpp', 'system_sleep(next - now);', 'system_sleep(2 * (next - now));', 'each pause lasts twice as long'),
    ('pc/clock.cpp', 'system_sleep(next - now);', 'system_sleep(next - kernel_time());', 'a pause that is over between two looks at the clock has no end on Windows'),
    ('pc/clock.cpp', 'g_date = time->QuadPart - kernel_time();', 'g_date = time->QuadPart;', 'a new date is wrong by the time that the console has been on'),
    ('console/deferred_calls.cpp', '(int64)timer->DueTime.QuadPart < (int64)first', 'timer->DueTime.QuadPart < first',
     'a timer for a time that is over waits for ever'),
    ('pc/threads.cpp', '|| importance_of(thread) > importance_of(best)))', '))', 'a more important thread has to wait for its turn'),
    ('pc/threads.cpp', 'InsertHeadList(&g_turns, &g_thread->turns)', 'InsertTailList(&g_turns, &g_thread->turns)',
     'a thread that was interrupted goes on last'),
    ('pc/threads.cpp', 'if (thread->waits_for_all || (NTSTATUS)i == thread->result)', 'if ((NTSTATUS)i == thread->result)',
     'who waits for several events at once uses up only the first'),
    ('pc/threads.cpp', '\tg_thread->lets_others_go = false;\n', '', 'who has let others go first once is unimportant from then on'),
    ('pc/objects.cpp', 'if (++mutex->header.SignalState == 1)', 'if (++mutex->header.SignalState >= 0)',
     'a mutex that was taken twice is free after one release'),
    ('pc/objects.cpp', 'type == WaitAll ? count : first + 1', 'first + 1', 'who waits for several at once is not told of a mutex whose owner has ended'),
    ('pc/files.cpp', 'if (options & FILE_DELETE_ON_CLOSE && entry->', 'if (false && entry->', 'a file that can only be read is deleted when it is closed'),
    ('pc/system_on_linux.cpp', 'grows && fallocate(file->number, 0, old_size, size - old_size) == 0', 'false', 'a file that becomes longer has no room for it'),
    ('pc/files.cpp', 'place > system_file_size(file->file) ? set_end(file, place) : STATUS_SUCCESS', 'STATUS_SUCCESS',
     'what is written far behind the end of a file leaves a hole in front of it'),
    ('pc/paths.cpp', 'strcmp(name, "..") == 0 || ', '', 'the name .. leads out of a drive'),
    ('pc/files.cpp', 'forbids(other->share, access) || forbids(share, other->access)', 'false', 'a file can be opened by two who do not want to share it'),
    ('pc/files.cpp', 'place->is_disc && (access', 'false && (access', 'files on the disc can be written'),
    ('pc/files.cpp', '\t\tNtSetEvent(event, 0);\n', '\t\t;\n', 'the event of an overlapped transfer is not signaled'),
    ('pc/files.cpp', 'other->deletes = true, file->deletes = false;', 'file->deletes = false;', 'a deleted file that somebody else had open stays'),
    ('pc/partitions.cpp', "number_of(place) >= 3 && number_of(place) <= 5 && ", '', 'a program can empty the partition with all saved games'),
    ('pc/partitions.cpp', 'if (system_delete(path, false) == _answer_good || system_delete(path, true) == _answer_good || !system_look', 'if (!system_look',
     'when a drive is emptied, what a link leads to goes, too'),
    ('pc/memory.cpp', '\t\tsystem_memory_drop(range->begin + page * PAGE_SIZE, PAGE_SIZE);\n', '', 'memory that is given back and taken again has its old contents'),
    ('pc/memory.cpp', 'if (kind & MEM_RELEASE && *size == range->size)', 'if (kind & MEM_RELEASE)', 'a long block of the heap is gone when it becomes shorter'),
    ('pc/memory.cpp', '\t\t\tif (is_new)\n\t\t\t\tgive_back(range);\n', '', 'a range for which there was no memory stays'),
    ('pc/memory.cpp', 'return count <= pages_left();', 'return true;', 'a program gets more memory than the console has'),
    ('pc/settings.cpp', '\t\tsetting->size = (word)size;\n', '', 'a setting that was taken away can still be read'),
    ('console/texts.cpp', 'fields->Weekday = (SHORT)((days + 1) % 7);', 'fields->Weekday = (SHORT)(days % 7);', 'each date is a day too early in the week'),
    ('pc/not_here.cpp', '\tkernel_log("not on a PC: %s", what);\n', '', 'a call that makes no sense on a PC says nothing'),
    ('pc/system_on_linux.cpp', '\t\tchmod(path, found.st_mode & ~(S_IWUSR | S_IWGRP | S_IWOTH));', '\t\t;', 'a file that can only be read can be deleted'),
    # what a program notices last
    ('pc/threads.cpp', 'object->Type == EventSynchronizationObject || object->Type == TimerSynchronizationObject', 'object->Type == EventSynchronizationObject',
     'a timer that lets one thread go on lets all go on'),
    ('pc/objects.cpp', '\t\tg_next_handle = place + 1;\n', '', 'the number of a closed handle is used again at once'),
    ('pc/clock.cpp', 'kernel_time() * 220 / 3', 'kernel_time() * 73', 'the fast counter is half a percent slow'),
    ('pc/memory.cpp', 'statistics->AvailablePages = pages_left();', 'statistics->AvailablePages = g_most_pages;',
     'the program is told that all memory is free'),
    ('pc/settings.cpp', '\tsystem_delete(path, false);\n', '', 'the page of the last program is there for all that follow'),
]
