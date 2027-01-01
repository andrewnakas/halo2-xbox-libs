"""Runs of the libraries that need a kernel, chips and threads: a made-up game calls the library, and everything that comes of it is compared with the
original.

A run is a function that gets a Game. It calls functions of the library as a game does, lets the time pass, plugs devices in, and says what the library has
to answer; so it is a test even without the original. What happens is written down in a list of entries, see native/tests/entries.py.

At the end of a test stands TESTS = Runs(name of the library, its runs, its Console), which native/run_tests.py runs, and FAULTS for its --faults."""
import importlib
import marshal
import os
import struct
import sys
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build  # noqa: E402
from console_memory import GAME, HEAP, NEAR, PHYSICAL  # noqa: E402
from native_side import NativeSide, has_long_addresses, map_of  # noqa: E402
from beside import VARIABLES  # noqa: E402  (native/tests/beside.py)
from entries import Places, first_difference, words_of  # noqa: E402  (native/tests/entries.py)
from system_kernel import BYTE, IN_CX_AND_DX, MILLISECOND, PAGE, START, TEXT, SystemKernel, Trouble  # noqa: E402

MOST_VALUES = 14                                       # k_most_values of console.h: a function with more arguments does without the last ones
MOST_EVENTS = 300_000                                  # a run with more would never end: the longest one has 48,000
MOST_TURNS = 500                                       # the same for work that is done again and again
PIECE, AT_ONCE = 256, 0x4000                            # bytes: memory is compared piece by piece, and first so many bytes at once
# functions of the kernel that Game.refuse_each_in_turn leaves alone: they give something back or wait, and nobody asks whether that went well
NEVER_REFUSED = 'NtClose', 'NtFreeVirtualMemory', 'NtYieldExecution', 'NtWaitForSingleObject', 'NtWaitForSingleObjectEx', 'NtWaitForMultipleObjectsEx'


class Restart(Exception):
    """The console restarts: whoever has asked for that does not go on."""


class Failed(Exception):
    """The run has not seen what it has to see."""


def dword(value):
    """A number as the 32 bits that the library gets, a float by its bits."""
    return struct.unpack('<I', struct.pack('<f', value))[0] if isinstance(value, float) else int(value) & 0xffffffff


def plain_bytes(random, size):
    """Random bytes from 2 to 7f. So no four of them look like the address of a function or of a stack, in whose place Sameness would put something else: the
    code of a program lies at a5d00000 or at 10a5000 (CODE in native/build.py), and each stack has a byte above 7f in its address."""
    return bytes(2 + byte % 0x7e for byte in random.randbytes(size))


class Hardware:
    """A console without chips."""
    registers_at = ()                                  # where those of the chips lie: (address, size) of each range
    memory_at = ()                                     # the same for memory that the chips have besides that of the console
    mirrors_at = ()                                    # addresses at which the memory of the console, PHYSICAL, is there once more
    works = False                                      # something happens in it by itself, millisecond by millisecond

    def __init__(self, console):
        self.console = console

    def read(self, address, size):
        raise Trouble(f'nothing is at {address:08x}')

    def write(self, address, size, value):
        raise Trouble(f'nothing is at {address:08x}')

    def looked_at(self, address):
        """The library reads memory that Side.watch() has named."""

    def frame(self):
        """A millisecond passes."""

    def interrupts(self):
        """Whether a chip asks for an interrupt."""
        return False


class Group:
    """Variables that lie near each other. variables: the first address of each, and its end; seen: all bytes from the first one to the last one, when they were
    looked at last."""

    def __init__(self, variables):
        self.variables, self.first, self.end, self.seen = variables, variables[0][0], max(end for _, end in variables), None


def groups_of(variables, memory):
    """Puts variables, in the order of their addresses, into groups of at most AT_ONCE bytes, each in one region of the memory."""
    groups = []
    for variable in variables:
        size = variable[1] - groups[-1][0][0] if groups else 0
        if 0 < size <= AT_ONCE and memory.has(groups[-1][0][0], size):
            groups[-1].append(variable)
        else:
            groups.append([variable])
    return [Group(group) for group in groups]


class Console:
    """The kernel, the chips and the threads for one side, and the list of what happens. A library has a class of its own for what it calls besides."""
    kernel, hardware = SystemKernel, Hardware
    others = {}                                        # functions of the executable that the test answers for: name -> address
    callbacks = {}                                     # number of a function of the game -> how many arguments it gets
    callback_bytes = {}                                # number of such a function -> the places of the arguments of which only the lowest byte counts
    methods = ()                                       # numbers of those that are methods: the first argument is the object, which the original has in ecx
    places = {}                                        # functions of the library that get arguments in registers: name -> where each one goes
    in_registers = {}                                  # those of `others` that get their first arguments in registers: name -> these registers
    leaves_arguments = ()                              # functions of the library whose caller takes the arguments off the stack: __cdecl
    addresses = {}                                     # and those whose address docs/words does not have
    first = ()                                         # functions of the executable that run before all others
    without_result = ()                                # functions that return nothing: what they leave in eax means nothing
    one_byte = ()                                      # functions whose result is a byte: the rest of eax means nothing
    instructions = ()                                  # of the original that the test carries out: (address of the function, name of the first such one, name
                                                       # of the function in the kernel, registers with its arguments, registers for its result)
    more_variables = {}                                # of the library, by name, which config/globals.csv does not have
    record_changes = True                              # the memory log is needed only when comparing two runs
    quiet = ()                                         # functions of the kernel that only one side calls: they are not written down

    def __init__(self, command, reference, log=None, **setup):
        """command: the program of a build, and in front of it what runs it, or None for the original. reference: the program of a build for Linux, which says
        which variables are to be compared. log: to go on with the list of another console."""
        self.log, self.setup, self.is_original = [] if log is None else log, setup, not command
        self.functions, self.marks = self.kernel.names_and_counts(), self.kernel.marks()
        names = sorted(self.functions)
        self.hardware = self.hardware(self)
        if command:
            self.side = NativeSide(command, reference, self.hardware, tuple(names), self.more_variables.items(), self.records_for)
        else:
            from emulated_side import EmulatedSide
            self.side = EmulatedSide(self.hardware, names, self, map_of(reference, tuple(names), self.more_variables.items())[0])
        self.events = 0                                # how many there were, see event
        self.rests = False                             # the first thread of the game does nothing
        self.refusal = None                            # [how many calls the kernel still answers as always, the status for the one after them, names]
        self.game = {}                                 # number -> function of the game
        self.placed = GAME
        self.seen = {}                                 # address of a piece of memory -> its bytes, and the same after Sameness
        self.variables = groups_of(sorted((address, address + size) for address, size in self.side.variables.values()), self.side.memory)
        self.kernel = self.kernel(self, self.log.append, **setup)
        self.prepare()
        self.note_changes(quietly=True)

    def prepare(self):
        """What a library needs before it is called for the first time."""

    def records_for(self, name, values):
        """The records for which the library may ask memory with this call, if they are longer with addresses of 64 bits: their names, with [] behind one that
        comes in rows, and .. behind one that has something else after it, with room between. The first value is the size in bytes. See WholeAddresses."""
        return ()

    # ---- for emulated_side.py: where a function finds its arguments

    def of_library(self, name, count):
        """The address of a function of the library, None if docs/words has it, and the place of each of its arguments: a register or the stack."""
        places = self.places.get(name)
        return self.addresses.get(name), places.split()[:count] if places else ['stack'] * count

    def of_kernel(self, name):
        """How a function that the test answers for gets its arguments, see `convention` in EmulatedSide: how many there are, the registers of the first
        ones, and whether the caller takes the others off the stack."""
        registers = ('ecx', 'edx') if name in IN_CX_AND_DX else self.in_registers.get(name, ())
        return self.functions.get(name, 0), registers, name in self.kernel.caller_takes_off

    # ---- events

    def event(self):
        """Lets the library run up to its next event, see Side. Ends a run that goes round and round, as with a lock that nobody gives back."""
        self.events += 1
        if self.events > MOST_EVENTS:
            raise Trouble(f'the run has no end: {MOST_EVENTS} events')
        return self.side.event()

    def ask(self, name, values):
        """The library calls a function of the kernel, or one of the game."""
        if name == 'callback':
            number, values = values[0], list(values[1:1 + self.callbacks[values[0]]])
            for place in self.callback_bytes.get(number, ()):
                values[place] &= 0xff
            self.log.append(('kernel', f'the function {number} of the game', self.same(values)))
            return self.game[number](*values)
        if name not in self.functions:
            raise Trouble(f'the library calls {name}, which nobody answers for')
        marks, values = self.marks[name], values[:MOST_VALUES]
        values = [value & 0xff if mark == BYTE else value for value, mark in zip(values, marks)]
        told = [value if mark != TEXT else self.side.text(address).decode('latin-1') if address else ''
                for value, address, mark in zip(self.same(values), values, marks)]
        if name not in self.quiet:
            self.log.append(('kernel', name, tuple(told)))
        if self.refuses(name):
            answer, self.refusal = self.refusal[1], None
            return answer
        return getattr(self.kernel, name)(*values)

    def refuses(self, name):
        """Whether it is the turn of this call to be refused, see Game.refuse_each_in_turn."""
        if not self.refusal or (name not in self.refusal[2] if self.refusal[2] else not name.startswith('Nt') or name in NEVER_REFUSED):
            return False
        self.refusal[0] -= 1
        return self.refusal[0] < 0

    def same(self, values):
        """Numbers as they are written down: addresses that differ on the two sides are replaced, see Sameness."""
        return tuple(self.side.sameness.value(value & 0xffffffff) for value in values)

    def invoke(self, target, *arguments):
        """The kernel or a chip has a function of the library called at once, on the thread that stopped last. Returns its result."""
        self.side.begin(self.side.thread, target, arguments)
        while True:
            kind, who, *what = self.event()
            if kind == 'done':
                return what[0]
            answer = self.ask(*what)
            if answer is self.kernel.Blocked:
                raise Trouble('something waits that may not wait')
            self.side.answer(who, answer)

    def call(self, target, arguments):
        """The game calls a function of the library, on its first thread. Others run when that one waits. Returns the result."""
        self.side.begin(0, target, arguments)
        return self.go_on()

    def pass_time(self, milliseconds):
        """The first thread of the game does nothing for a while."""
        self.rest(self.kernel.wait_for([], self.kernel.now + milliseconds * MILLISECOND))

    def rest(self, answer):
        """The first thread of the game waits for something without the library, such as the kernel's own work. Returns what comes of it."""
        if answer is not self.kernel.Blocked:
            return answer
        self.rests = True
        if not self.change_thread():
            self.go_on()
        return self.answer_of_rest

    def go_on(self):
        """Runs all threads until the first one is done with what the game has called, or with its rest. Returns the result."""
        while True:
            kind, who, *what = self.event()
            thread = self.kernel.running
            if kind == 'done':
                if who == 0 and not thread.steps:
                    return what[0]
                self.next_step(thread, self.result_of(thread.steps[-1][1], what[0]))
                continue
            answer = self.ask(*what)
            if answer is self.kernel.Blocked:
                self.note_changes()
                if self.change_thread():
                    return None
            elif hasattr(answer, 'send'):              # a function of the game that calls the library itself
                thread.steps.append([answer, None])
                self.next_step(thread, None)
            else:
                self.side.answer(who, answer)

    def result_of(self, name, value):
        """Writes down what a function of the library has returned. Returns it."""
        if name in self.one_byte:
            value &= 0xff
        if self.has_result(name):
            self.log.append(('result', self.side.sameness.value(value)))
        return value

    def has_result(self, name):
        """Whether a function of the library returns something."""
        return name not in self.without_result

    def change_thread(self):
        """Has the next thread go on. Returns whether that is the first one of the game after a rest."""
        before = self.kernel.running
        thread, answer = self.kernel.next_thread()
        if thread is not before:
            self.log.append(('thread', thread.number))
        if thread.first:
            target, arguments = thread.first
            thread.first = None
            self.side.begin(thread.number, target, arguments)
        elif thread.number == 0 and self.rests:
            self.rests, self.answer_of_rest = False, answer
            return True
        else:
            self.side.answer(thread.number, answer)
        return False

    def next_step(self, thread, result):
        """The function of the game that a thread runs is a generator: each `yield name, arguments` is a call of the library, whose result it gets. Its
        return value is the answer to who has called it. thread.steps has such generators, each with the name of what it has called last."""
        try:
            name, *arguments = thread.steps[-1][0].send(result)
        except StopIteration as end:
            thread.steps.pop()
            self.side.answer(thread.number, end.value or 0)
            return
        thread.steps[-1][1] = name
        arguments = self.numbers(arguments)
        self.log.append(('call', name, self.same(arguments)))
        self.side.begin(thread.number, name, arguments)

    # ---- memory of the game

    def place(self, data, align=16):
        """Puts bytes, or whole numbers and floats, into memory of the game. Returns the address."""
        if not isinstance(data, (bytes, bytearray)):
            data = struct.pack(f'<{len(data)}I', *map(dword, data))
        address = (self.placed + align - 1) // align * align
        self.placed = address + max(len(data), 1)
        self.side.memory.claim(address, len(data))
        self.side.memory.write(address, data)
        return address

    def numbers(self, arguments):
        """The arguments of a call as numbers. Texts and bytes are put into memory of the game, and their addresses given."""
        return [self.place(value.encode('latin-1') + b'\0') if isinstance(value, str) else self.place(value) if isinstance(value, bytes) else dword(value)
                for value in arguments]

    # ---- what has changed in memory

    def compared(self):
        """The memory in which changes are noted, as (first address, end): the variables of the library, what the kernel has given out, what belongs to the
        game."""
        return [*self.changed_variables(), (HEAP[0], self.kernel.highest['heap']), (GAME, self.placed), (PHYSICAL[0] + PAGE, self.kernel.highest['physical'])]

    def changed_variables(self):
        """The variables of the library, but for groups in which no byte has changed since they were looked at last: a call changes few of them."""
        for group in self.variables:
            now = self.side.memory.raw(group.first, group.end)
            if now != group.seen:
                group.seen = now
                yield from group.variables

    def note_changes(self, quietly=False):
        """Writes down which bytes have changed there."""
        if not self.record_changes:
            return
        memory = self.side.memory
        for first, end in self.compared():
            for start in range(first, end, AT_ONCE):
                now = memory.view(start, min(start + AT_ONCE, end))
                before, old = self.seen.get(start, (b'', b''))
                if before == now:
                    continue
                new = self.same_bytes(now, before, old)
                self.seen[start] = now, new
                if not quietly:
                    self.tell_changes(start, old.ljust(len(now), b'\0'), new)

    def same_bytes(self, now, before, old):
        """What stands for some bytes on both sides. before: the bytes when they were looked at last, and `old` what stood for them, so that only pieces that
        have changed are done anew."""
        new = bytearray(old[:len(now)].ljust(len(now), b'\0'))
        for piece in range(0, len(now), PIECE):
            if now[piece:piece + PIECE] != before[piece:piece + PIECE]:
                # what stands NEAR the piece can be another address now, too, and what that is shows only with as many bytes more
                left, end, more = max(piece - NEAR, 0), piece + PIECE + NEAR, max(piece - 2 * NEAR, 0)
                new[left:end] = self.side.sameness.of(now[more:end + NEAR])[left - more:end - more]
        return bytes(new)

    def tell_changes(self, address, old, new):
        """Writes down one entry for each row of changed words without a gap."""
        first = end = None
        for piece in range(0, len(new), PIECE):
            before, now = old[piece:piece + PIECE], new[piece:piece + PIECE]
            if before == now:
                continue
            count = -(-len(now) // 4)                  # the last word may be cut off
            words = (struct.unpack(f'{count}I', data.ljust(4 * count, b'\0')) for data in (before, now))
            for i in [piece + 4 * i for i, (a, b) in enumerate(zip(*words)) if a != b]:
                if end != i:
                    if first is not None:
                        self.log.append(('memory', address + first, new[first:end]))
                    first = i
                end = i + 4
        if first is not None:
            self.log.append(('memory', address + first, new[first:end]))


class Game:
    """One run. Runs may have a class of their own, made from this one, with what they do again and again."""

    def __init__(self, name, make_console, **setup):
        self.name, self.make_console, self.setup = name, make_console, setup
        self.use(make_console(**setup))

    def use(self, console):
        """Goes on with this console."""
        self.console, self.restarts = console, False      # restarts: the console was told to, and this program runs no longer
        self.place = console.place
        self.log, self.side, self.kernel, self.hardware = console.log, console.side, console.kernel, console.hardware
        self.memory = self.side.memory

    def restart(self, **setup):
        """The next program runs on the console, after a restart. setup: what is different then. What was to outlive the restart is still there, if the
        kernel has a method for that (outlives)."""
        kept = self.kernel.outlives()
        self.side.close()
        self.log.append(('call', 'the next program', ()))
        self.use(self.make_console(log=self.log, **{**self.setup, **setup, **kept}))

    def call(self, name, *arguments):
        """Calls a function of the library and writes down everything that comes of it. Returns what the function returns, or None if the console restarts.
        arguments: numbers, floats, texts or bytes."""
        numbers = self.console.numbers(arguments)
        self.log.append(('call', name, tuple(given if isinstance(given, float) else same for given, same in zip(arguments, self.console.same(numbers)))))
        try:
            result = self.console.result_of(name, self.console.call(name, numbers))
        except Restart:
            self.console.note_changes()
            self.restarts = True
            return None
        self.console.note_changes()
        return result

    def wait(self, milliseconds):
        """The game does nothing for a while; its other threads go on."""
        try:
            self.console.pass_time(milliseconds)
        except Restart:
            self.restarts = True
        self.console.note_changes()
        self.log.append(('time', (self.kernel.now - START) // MILLISECOND))

    def disk(self, name, *arguments):
        """The kernel's file system does something with a disk: a function of the kernel that asks its driver. Returns the status."""
        self.log.append(('call', f'the kernel: {name}', self.console.same(arguments)))
        result = self.console.rest(getattr(self.kernel, name)(*arguments))
        self.log.append(('result', result))
        self.console.note_changes()
        return result

    def refuse_each_in_turn(self, work, answer, *names, after=lambda: None):
        """Does `work` again and again, and each time the kernel refuses one other call: first the first one, then the second, until each has had its turn.
        answer: the status that the library gets for that call. names: only calls of these functions count; without any, all count that return a status, but for
        NEVER_REFUSED. after: is done after each time, when the kernel refuses nothing. Returns how many calls were refused."""
        for count in range(MOST_TURNS):
            self.console.refusal = [count, answer, names]
            work()
            done, self.console.refusal = self.console.refusal is not None, None
            after()
            if done:
                return count
        raise Trouble('there is always one more call to refuse')

    def run_out_of_memory(self, work, after=lambda: None):
        """Does `work` again and again, first with a kernel that has no memory at all, then with memory for one piece more each time, until there is enough.
        after: is done after each time, when there is memory again. Returns for how many pieces there was memory at last."""
        for count in range(MOST_TURNS):
            self.kernel.rooms = count
            work()
            done, self.kernel.rooms = self.kernel.rooms >= 0, None
            after()
            if done:
                return count
        raise Trouble('there is never enough memory')

    def refuse_next(self, answer, *names):
        """The kernel answers the next call of these functions with this status and does nothing else."""
        self.console.refusal = [0, answer, names]

    def function(self, number, function):
        """Gives the library a function of the game to call. Returns its address."""
        self.console.game[number] = function
        return self.side.callback(number)

    def variable(self, name):
        """The address of a variable of the library."""
        return self.side.variables[name][0]

    def end(self):
        """What is written down when the run is over."""

    def expect(self, wrong, good):
        """Ends the run if something is not as it has to be. wrong: says what is wrong then, such as 'the file is still there', or only what was looked at."""
        if not good:
            raise Failed(wrong)


def runs_into(found, begin=None):
    """Makes the @run of a test, which puts a function into the dictionary `found` as a run with its name. begin: what is done with the Game before each run,
    such as to start the library; @run(start=False) leaves that out. Any other word in the parentheses is a setup of the console: @run(delay=5)."""
    def run(function=None, start=True, **setup):
        if function is None:
            return lambda f: run(f, start, **setup)

        def whole(g):
            if begin and start:
                begin(g)
            function(g)
        whole.setup, whole.__doc__ = setup, function.__doc__
        found[function.__name__] = whole
        return function
    return run


def one_run(library, name, command, reference):
    """Plays a run, in one of several processes. Returns the same as Runs.play, but the list packed: equal lists give equal bytes, and most are never
    unpacked."""
    failed, log = importlib.import_module('test_' + library).TESTS.play(name, command, reference)
    return failed, len(log), marshal.dumps(log, 2)


PLACES = Places(VARIABLES)


class Runs:
    """The tests of one library. runs: name -> function. console: its class."""
    unit = 'steps'
    game, console = Game, Console

    def __init__(self, library, runs, console=None):
        self.library, self.runs, self.console, self.parts = library, runs, console or self.console, list(runs)

    def prepare(self):
        """Builds what the original needs around it, before several processes ask for it."""

    def play(self, name, command, reference):
        """Plays a run with a build, or if `command` is None with the original, see Console. Returns what has failed, or an empty text, and the list."""
        function = self.runs[name]
        try:
            game = self.game(name, lambda **setup: self.console(command, reference, **setup), **function.setup)
        except RuntimeError as error:                  # the program has ended before the run began
            return str(error), []
        try:
            function(game)
            game.end()
            failed = ''
        except (Failed, Trouble) as error:
            failed = f'after {len(game.log)} entries: {error}'
        except Exception:
            failed = traceback.format_exc()
        game.side.close()
        return failed, game.log

    def words_of(self, entry):
        """The lines for an entry."""
        return [words_of(entry, places=PLACES)]

    def compare(self, ours, theirs):
        """Compares two lists. Returns where they differ, in words, or an empty text; and a remark on what is allowed to differ and does."""
        return first_difference(ours, theirs, self.words_of), ''

    def run(self, pool, parts, programs, has_original=True, reference=None):
        """Runs these runs with each build and with the original. programs: the name of a build -> (its program, the command in front of it or an empty list).
        Yields for each run its name, how many entries it has, and a dictionary: the kind -> (whether it is good, what is to say)."""
        kinds = {name: [*runner, program] for name, (program, runner) in programs.items()}
        reference = next((program for program, _ in programs.values() if not program.endswith('.exe') and not has_long_addresses(program)),
                         None) or reference or build.build(self.library)
        if has_original:
            self.prepare()
            kinds['original'] = None
        waiting = {name: {kind: pool.submit(one_run, self.library, name, command, reference) for kind, command in kinds.items()} for name in parts}
        for name, by_kind in waiting.items():
            found = {kind: result.result() for kind, result in by_kind.items()}
            right, results = list(kinds)[-1], {}
            _, count, theirs = found[right]
            for kind, (failed, _, ours) in found.items():
                other, remark = ('', '') if ours == theirs else self.compare(marshal.loads(ours), marshal.loads(theirs))
                said = [*([failed] if failed else []), *([f'differs from {right} at {other}'] if other else [])]
                results[kind] = not said, '; '.join(said) or remark
            yield name, count, results

    def show(self, name, program):
        """Prints one run in words. Returns whether it is good."""
        failed, log = self.play(name, [program], program)
        print('\n'.join(line for entry in log for line in self.words_of(entry)))
        print(failed or 'good')
        return not failed
