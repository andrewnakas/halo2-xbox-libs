"""Runs of the libraries that need a kernel and threads: a made-up game calls the library, and everything that comes of it is compared with the original.

A run is a function that gets a Game. It calls functions of the library as a game does, lets the time pass, and says what the library has to answer; so it
is a test even without the original. What happens is written down in a list of entries:

    ('call', name, arguments)      what the game calls
    ('result', value)              what the function has returned
    ('kernel', name, arguments)    the library has called this function of the kernel, or of another library
    ('thread', number)             another thread goes on
    ('memory', address, bytes)     memory that has changed: the variables of the library, what the kernel has given out, what belongs to the game
    ('note', text)                 what the kernel has done
    ('time', milliseconds)         so much time has passed since the start

At the end of a test stands TESTS = Runs(name of the library, its runs, its Console), which native/run_tests.py runs, and FAULTS for its --faults."""
import importlib
import marshal
import os
import struct
import sys
import traceback
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from console_memory import GAME, HEAP, NEAR, PHYSICAL  # noqa: E402
from native_side import NativeSide, map_of  # noqa: E402
from system_kernel import BYTE, IN_CX_AND_DX, MILLISECOND, PAGE, START, TEXT, SystemKernel, Trouble  # noqa: E402

MOST_VALUES = 14                                       # k_most_values of console.h: a function with more arguments does without the last ones
MOST_EVENTS = 50_000                                   # a run with more would never end: the longest one has 5,300
PIECE, AT_ONCE = 256, 0x4000                            # bytes: memory is compared piece by piece, and first so many bytes at once


class Failed(Exception):
    """The run has not seen what it has to see."""


class Hardware:
    """What does something by itself while the time passes. Here that is nothing."""
    works = False                                      # something happens in it, millisecond by millisecond

    def __init__(self, console):
        self.console = console

    def frame(self):
        """A millisecond passes."""


class Console:
    """The kernel, the hardware and the threads for one side, and the list of what happens. A library has a class of its own for what it calls besides."""
    kernel, hardware = SystemKernel, Hardware
    others = {}                                        # functions of the executable that the test answers for: name -> address
    callbacks = {}                                     # number of a function of the game -> how many arguments it gets
    callback_bytes = {}                                # number of such a function -> the places of the arguments of which only the lowest byte counts
    methods = ()                                       # numbers of those that are methods: the first argument is the object, which the original has in ecx
    places = {}                                        # functions of the library that get arguments in registers: name -> where each one goes
    addresses = {}                                     # and those whose address docs/words does not have
    first = ()                                         # functions of the executable that run before all others
    without_result = ()                                # functions that return nothing: what they leave in eax means nothing
    one_byte = ()                                      # functions whose result is a byte: the rest of eax means nothing
    instructions = ()                                  # of the original that the test carries out, see EmulatedSide
    values_of_the_game = False                         # the library calculates with values that the game has, see NativeSide
    quiet = ()                                         # functions of the kernel that only one side calls: they are not written down

    def __init__(self, program, reference, **setup):
        """program: of a build, or None for the original; then reference is the program of a build that says which variables are to be compared."""
        self.log, self.setup = [], setup
        self.functions, self.marks = self.kernel.names_and_counts(), self.kernel.marks()
        names = sorted(self.functions)
        self.hardware = self.hardware(self)
        if program:
            self.side = NativeSide(program, tuple(names), self.values_of_the_game)
        else:
            from emulated_side import EmulatedSide
            self.side = EmulatedSide(names, self, self.others, map_of(reference, tuple(names))[0], self.first, self.instructions)
        self.events = 0                                # how many there were, see event
        self.rests = False                             # the first thread of the game does nothing
        self.game = {}                                 # number -> function of the game
        self.placed = GAME
        self.seen = {}                                 # address of a piece of memory -> its bytes, and the same after Sameness
        self.kernel = self.kernel(self, self.log.append, **setup)
        self.prepare()
        self.note_changes(quietly=True)

    def prepare(self):
        """What a library needs before it is called for the first time."""

    # ---- for emulated_side.py: where a function finds its arguments

    def of_library(self, name, count):
        """The address of a function of the library, None if docs/words has it, and the place of each of its arguments: a register or the stack."""
        places = self.places.get(name)
        return self.addresses.get(name), places.split()[:count] if places else ['stack'] * count

    def of_kernel(self, name):
        """How a function that the test answers for gets its arguments, see `convention` in EmulatedSide."""
        return self.functions.get(name, 0), name in IN_CX_AND_DX, name in self.kernel.caller_takes_off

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
        return getattr(self.kernel, name)(*values)

    def same(self, values):
        """Numbers as they are written down: addresses that differ on the two sides are replaced, see Sameness."""
        return tuple(self.side.sameness.value(value & 0xffffffff) for value in values)

    def invoke(self, target, *arguments):
        """The kernel has a function of the library called at once, on the thread that stopped last. Returns its result."""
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
        if name not in self.without_result:
            self.log.append(('result', self.side.sameness.value(value)))
        return value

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
        """Puts bytes, or whole numbers, into memory of the game. Returns the address."""
        if not isinstance(data, (bytes, bytearray)):
            data = struct.pack(f'<{len(data)}I', *(value & 0xffffffff for value in data))
        address = (self.placed + align - 1) // align * align
        self.placed = address + max(len(data), 1)
        self.side.memory.write(address, data)
        return address

    def numbers(self, arguments):
        """The arguments of a call as numbers. Texts and bytes are put into memory of the game, and their addresses given."""
        return [self.place(value.encode('latin-1') + b'\0') if isinstance(value, str) else self.place(value) if isinstance(value, bytes) else value & 0xffffffff
                for value in arguments]

    # ---- what has changed in memory

    def note_changes(self, quietly=False):
        """Writes down which bytes have changed in the variables of the library, in what the kernel has given out and in what belongs to the game."""
        memory = self.side.memory
        regions = [(address, address + size) for address, size in sorted(self.side.variables.values())]
        regions += [(HEAP[0], self.kernel.highest['heap']), (GAME, self.placed), (PHYSICAL[0] + PAGE, self.kernel.highest['physical'])]
        for first, end in regions:
            shift = memory.place(first) - first
            for start in range(first, end, AT_ONCE):
                now = memory.bytes[start + shift:min(start + AT_ONCE, end) + shift]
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
            if old[piece:piece + PIECE] == new[piece:piece + PIECE]:
                continue
            for i in range(piece, min(piece + PIECE, len(new)), 4):
                if old[i:i + 4] != new[i:i + 4]:
                    if end != i:
                        if first is not None:
                            self.log.append(('memory', address + first, new[first:end]))
                        first = i
                    end = i + 4
        if first is not None:
            self.log.append(('memory', address + first, new[first:end]))


class Game:
    """One run."""

    def __init__(self, name, make_console, **setup):
        self.name, self.make_console, self.setup = name, make_console, setup
        self.console = console = make_console(**setup)
        self.place = console.place
        self.log, self.side, self.kernel, self.hardware = console.log, console.side, console.kernel, console.hardware
        self.memory = self.side.memory

    def call(self, name, *arguments):
        """Calls a function of the library and writes down everything that comes of it. Returns what the function returns. arguments:
        numbers, texts or bytes."""
        arguments = self.console.numbers(arguments)
        self.log.append(('call', name, self.console.same(arguments)))
        result = self.console.result_of(name, self.console.call(name, arguments))
        self.console.note_changes()
        return result

    def wait(self, milliseconds):
        """The game does nothing for a while; its other threads go on."""
        self.console.pass_time(milliseconds)
        self.console.note_changes()
        self.log.append(('time', (self.kernel.now - START) // MILLISECOND))

    def function(self, number, function):
        """Gives the library a function of the game to call. Returns its address."""
        self.console.game[number] = function
        return self.side.callback(number)

    def variable(self, name):
        """The address of a variable of the library."""
        return self.side.variables[name][0]

    def expect(self, wrong, good):
        """Ends the run if something is not as it has to be. wrong: says what is wrong then, such as 'the file is still there', or only what was looked at."""
        if not good:
            raise Failed(wrong)


def runs_into(found, begin=None):
    """Makes the @run of a test, which puts a function into the dictionary `found` as a run with its name. begin: what is done with the Game before each run,
    such as to start the library. A word in the parentheses is a setup of the console: @run(delay=5)."""
    def run(function=None, **setup):
        if function is None:
            return lambda f: run(f, **setup)

        def whole(g):
            if begin:
                begin(g)
            function(g)
        whole.setup, whole.__doc__ = setup, function.__doc__
        found[function.__name__] = whole
        return function
    return run


def play(library, name, program, reference):
    """Plays a run. Returns what has failed, or an empty text, and the list."""
    tests = importlib.import_module('test_' + library).TESTS
    function = tests.runs[name]
    game = Game(name, lambda **setup: tests.console(program, reference, **setup), **function.setup)
    try:
        function(game)
        failed = ''
    except (Failed, Trouble) as error:
        failed = f'after {len(game.log)} entries: {error}'
    except Exception:
        failed = traceback.format_exc()
    game.side.close()
    return failed, game.log


def one_run(library, name, program, reference):
    """The same in one of several processes, with the list packed: equal lists give equal bytes, and most are never unpacked."""
    failed, log = play(library, name, program, reference)
    return failed, len(log), marshal.dumps(log, 2)


def words_of(entry):
    """An entry as text."""
    kind, *what = entry
    if kind in ('call', 'kernel'):
        values = ', '.join(f'{value:x}' if isinstance(value, int) else repr(value) for value in what[1])
        return f'{"" if kind == "call" else "    "}{what[0]}({values})'
    if kind == 'memory':
        more = f' .., {len(what[1])} bytes, check sum {zlib.crc32(what[1]):08x}' if len(what[1]) > 128 else ''
        return f'    memory {what[0]:08x}: {what[1][:128].hex(" ", 4)}{more}'
    if kind == 'result':
        return f'    returns {what[0]:x}'
    if kind == 'time':
        return f'after {what[0]} ms'
    if kind == 'thread':
        return f'thread {what[0]} goes on'
    return f'    {what[0]}'


def difference(ours, theirs):
    """Where two lists differ first, in words, or an empty text."""
    for at in range(max(len(ours), len(theirs))):
        a, b = (log[at] if at < len(log) else None for log in (ours, theirs))
        if a != b:
            if a and b and a[:2] == b[:2] and a[0] == 'memory':          # only what differs
                same = next((i for i in range(0, min(len(a[2]), len(b[2])), 4) if a[2][i:i + 4] != b[2][i:i + 4]), 0)
                a, b = (('memory', what[1] + same, what[2][same:same + 32]) for what in (a, b))
            call = next((entry for entry in reversed(ours[:at + 1]) if entry[0] in ('call', 'time')), None)
            sides = [f'      {whose}: {(words_of(entry) if entry else "nothing more").strip()[:400]}' for whose, entry in (('it', a), ('the other', b))]
            return '\n'.join([f'entry {at + 1}' + (f', in {words_of(call)}' if call else ''), *sides])
    return ''


class Runs:
    """The tests of one library. runs: name -> function. console: its class."""
    unit = 'steps'

    def __init__(self, library, runs, console):
        self.library, self.runs, self.console, self.parts = library, runs, console, list(runs)

    def run(self, pool, parts, programs, has_original=True):
        """Runs these runs with each build and with the original. programs: the name of a build -> (its program, no emulator). Yields for each run its name,
        how many entries it has, and a dictionary: the kind -> (whether it is good, what is to say)."""
        kinds = {name: program for name, (program, _) in programs.items()}
        reference = next(iter(kinds.values()))
        if has_original:
            kinds['original'] = None
        waiting = {name: {kind: pool.submit(one_run, self.library, name, program, reference) for kind, program in kinds.items()} for name in parts}
        for name, by_kind in waiting.items():
            found = {kind: result.result() for kind, result in by_kind.items()}
            right, results = list(kinds)[-1], {}
            _, count, theirs = found[right]
            for kind, (failed, _, ours) in found.items():
                said = [failed] if failed else []
                if ours != theirs:
                    said.append(f'differs from {right} at {difference(marshal.loads(ours), marshal.loads(theirs))}')
                results[kind] = not said, '; '.join(said)
            yield name, count, results

    def show(self, name, program):
        """Prints one run in words. Returns whether it is good."""
        failed, log = play(self.library, name, program, program)
        print('\n'.join(words_of(entry) for entry in log))
        print(failed or 'good')
        return not failed
