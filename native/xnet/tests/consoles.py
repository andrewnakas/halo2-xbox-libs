"""Tests of the network: consoles on a made-up cable (world.py) run a program of native/xnet/programs, and everything that they send and notice is compared,
byte for byte and with its time.

A run is a function that gets a Run. It puts machines and consoles on the cable, says what happens to the packets, lets the time pass, and says what
the consoles have to notice; so it is a test even without the original. At the end of a test stands TESTS = Consoles(name of the library, its runs), which
native/run_tests.py runs, and FAULTS for its --faults."""
import importlib
import traceback

import build
from native_console import NativeConsole, setup_record
from packet_words import told
from world import World

DATE = 130_000_000_000_000_000              # of all consoles at the start: in 2012; the library takes no date before 2002 for a good one


def mac(last, first=0):
    return bytes([first, 0x50, 0xf2, 0, 0, last])


class Failed(Exception):
    pass


class Run:
    """One run. make: gives a new console for a name."""

    def __init__(self, name, make):
        self.name, self.make, self.world = name, make, World()
        self.common = {}                    # what holds for all consoles of this run, as for console()
        self.left_behind = 0                # so many blocks of memory the library never gives back, as the original

    def console(self, name, role=0, program=None, cable=0, **setup):
        number = len(self.world.consoles) + 1
        given = dict(self.common, mac=mac(number), noise=number, date=DATE)
        given.update(setup)
        self.world.add_console(name, self.make(name), setup_record(program or self.name, role, **given), cable)

    def two(self, **setup):
        """The usual two consoles, a and b, on one cable."""
        self.console('a', 0, **setup)
        self.console('b', 1, **setup)

    def run(self, seconds):
        """Goes on until all programs have ended, at most for some seconds."""
        self.world.run(seconds, until=lambda w: all('the program has ended' in w.notes(entry[0]) for entry in w.consoles))

    def expect(self, name, *texts):
        """These texts have to be in the notes of a console, in this order. Others may be between them."""
        notes, at = self.world.notes(name), 0
        for text in texts:
            while at < len(notes) and text not in notes[at]:
                at += 1
            if at == len(notes):
                raise Failed(f'{name} has not noted "{text}"')
            at += 1

    def packets(self, name, wanted=lambda frame: True):
        """The packets that a machine has sent, with their times."""
        return [(time, data) for time, who, kind, data in self.world.log if who == name and kind[0] == 'F' and wanted(data)]

    def finish(self):
        """What holds at the end of each run: all programs have ended, nothing has stopped a console, no memory is left behind that the
        original gives back, and each kind of misfortune that a row names has come to pass."""
        if self.world.stopped:
            raise Failed(self.world.stopped)
        for name, row in self.world.fates.items():
            met = {kind[1] for _, who, kind, _ in self.world.log if who == name and kind[0] == 'F'}
            if set(row) - met - {'.'}:
                raise Failed(f'the row of {name} was not reached: {row}')
        for name, *_ in self.world.consoles:
            self.expect(name, 'the program has ended')
            for note in self.world.notes(name):
                if note.startswith('stopped;') and not note.endswith(f'still in use: {self.left_behind}'):
                    raise Failed(f'{name} has left memory behind: {note}')


def one_run(library, name, command, around=None):
    """One run, in one of several processes. command: see NativeConsole. around: from console_around_the_original(); with both the first console has the
    original and the other one the build. Returns what has failed, or an empty text, and the log."""
    def make(console):
        if around and (not command or console == 'a'):
            return importlib.import_module('original_console').OriginalConsole(around)
        return NativeConsole(command)
    run = Run(name, make)
    try:
        importlib.import_module('test_' + library).TESTS.runs[name](run)
        run.finish()
        failed = ''
    except Failed as error:
        failed = str(error)
    except Exception:
        failed = traceback.format_exc()
    run.world.close()
    return failed, run.world.log


def first_difference(ours, theirs):
    """Where two logs differ first, in words, for a packet with the first byte that is not the same."""
    for place in range(max(len(ours), len(theirs))):
        a, b = (log[place] if place < len(log) else None for log in (ours, theirs))
        if a != b:
            lines = [f'entry {place + 1}:'] + ['    ' + next(told([entry]) if entry else iter(['nothing more'])) for entry in (a, b)]
            if a and b and a[2][0] == b[2][0] == 'F' and a[3] != b[3]:
                at = next((i for i, (x, y) in enumerate(zip(a[3], b[3])) if x != y), min(len(a[3]), len(b[3])))
                lines.append(f'    the packets differ from byte {at} on: {a[3][at:at + 8].hex(" ")} and {b[3][at:at + 8].hex(" ")}')
            return '\n'.join(lines)
    return ''


class Consoles:
    """The tests of one library. runs: name -> function."""
    unit = 'packets and notes'

    def __init__(self, library, runs):
        self.library, self.runs, self.parts = library, runs, list(runs)

    def run(self, pool, parts, programs, has_original=True):
        """Runs these runs with each build, with the original, and with one console of each kind: `mixed` has the original and the first build, and each build
        with 64 bits has such a pair, too. programs: the name of a build -> (its program, the command in front of it or an empty list). Yields for each run
        its name, how many packets and notes it has, and a dictionary: the kind -> (whether it is good, what is to say)."""
        kinds = {name: ([*runner, program],) for name, (program, runner) in programs.items()}
        if has_original:
            around = importlib.import_module('original_console').console_around_the_original(self.library)
            built = {f'mixed-{name}' if number else 'mixed': name for number, name in enumerate(kinds) if number == 0 or build.has_64_bits(name)}
            kinds.update({pair: (*kinds[name], around) for pair, name in built.items()}, original=(None, around))
        waiting = {name: {kind: pool.submit(one_run, self.library, name, *consoles) for kind, consoles in kinds.items()} for name in parts}
        for name, by_kind in waiting.items():
            found = {kind: result.result() for kind, result in by_kind.items()}
            right, results = list(kinds)[-1], {}
            for kind, (failed, log) in found.items():
                difference = first_difference(log, found[right][1])
                said = [failed] if failed else []
                if difference:
                    said.append(f'differs from {right} at {difference}')
                results[kind] = not said, '; '.join(said)
            yield name, len(found[right][1]), results

    def without_addresses(self, log):
        """A log without what may be another number with 64 bits: addresses behind records of a library, which are longer then. Here there are none."""
        return log

    def show(self, name, program):
        """Prints one run in words. Returns whether it is good."""
        failed, log = one_run(self.library, name, [program])
        print('\n'.join(told(log)))
        print(failed or 'good')
        return not failed
