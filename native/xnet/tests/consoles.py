"""Tests of the network: consoles on a made-up cable (world.py) run a program of native/xnet/programs or native/xonline/programs, and the tests compare
their logs, including times. Memory comparisons allow for addresses and are skipped for 64-bit builds. xonline takes all of this from here.

A run is a function that gets a Run. It puts machines and consoles on the cable, says what happens to the packets, lets the time pass, and says what
the consoles have to notice; so it is a test even without the original. At the end of a test stands TESTS = Consoles(name of the library, its runs), which
native/run_tests.py runs, and FAULTS for its --faults."""
import importlib
import struct
import traceback

import build
import kept_memory
from native_console import NativeConsole, setup_record
from packet_words import told
from world import World

DATE = 130_000_000_000_000_000              # of all consoles at the start: in 2012; the library takes no date before 2002 for a good one


def mac(last):
    return bytes([0, 0x50, 0xf2, 0, 0, last])


class Failed(Exception):
    pass


class Runs(dict):
    """The runs of one file: @run puts a function into it, under its name."""

    def __call__(self, function):
        self.update({function.__name__: function})
        return function

    def update(self, runs):
        repeated = self.keys() & runs.keys()
        if repeated:
            raise ValueError(f'duplicate runs: {sorted(repeated)}')
        super().update(runs)


class Run:
    """One run. make: gives a new console for a name."""

    def __init__(self, name, make):
        self.name, self.make, self.world = name, make, World()
        self.common = {}                    # what holds for all consoles of this run, as for console()
        self.left_behind = 0                # so many blocks of memory the library never gives back, as the original; None: that is not looked at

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
        """What holds at the end of each run: the remaining consoles report the end of their programs, none reports a stop and each
        kind of misfortune in the rows has occurred. Check the count left in use unless left_behind is None."""
        if self.world.stopped:
            raise Failed(self.world.stopped)
        if not self.world.consoles:
            raise Failed(f'{self.name} has no console')
        for name, row in self.world.fates.items():
            met = {kind[1] for _, who, kind, _ in self.world.log if who == name and kind[0] == 'F'}
            if set(row) - met - {'.'}:
                raise Failed(f'the row of {name} was not reached: {row}')
        for name, *_ in self.world.consoles:
            self.expect(name, 'the program has ended')
            for note in self.world.notes(name):
                if self.left_behind is not None and note.startswith('stopped;') and not note.endswith(f'still in use: {self.left_behind}'):
                    raise Failed(f'{name} has left memory behind: {note}')


def one_run(library, name, command, around=None):
    """One run, in one of several processes. command: see NativeConsole. around: from console_around_the_original(); with both, console a has the
    original and the others the build. Returns what has failed, or an empty text, the log, and whether more than one console remains."""
    def make(console):
        if around and (not command or console == 'a'):
            return importlib.import_module(importlib.import_module('test_' + library).TESTS.original).OriginalConsole(around)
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
    has_others = len(run.world.consoles) > 1
    run.world.close()
    return failed, run.world.log, has_others


def words_at(entry, place):
    """A word of an entry of the kind M, as a text."""
    word = kept_memory.pairs_of(entry[3]).get(place)
    return 'nothing new' if word is None else f'{word:#x}'


def first_difference(ours, theirs, devices):
    """Where two logs differ first, in words. For a packet with the first byte that is not the same, for another device with the first line. devices: see
    told() in packet_words.py."""
    consoles = kept_memory.Consoles(), kept_memory.Consoles()
    for place in range(max(len(ours), len(theirs))):
        a, b = (log[place] if place < len(log) else None for log in (ours, theirs))
        if a and b and a[:3] == b[:3] and a[2] == 'M':
            other = kept_memory.differs(a[1], a[3], b[3], consoles)
            if other is None:
                continue
            return f'entry {place + 1}: {next(told([a], devices))}, but not in the same way: the first is at {other:#x} of the pool, {words_at(a, other)} and {words_at(b, other)}'
        if a != b:
            texts = [next(told([entry], devices)).split('\n') if entry else ['nothing more'] for entry in (a, b)]
            line = next((i for i, (x, y) in enumerate(zip(*texts)) if i and x != y), min(map(len, texts)))
            lines = [f'entry {place + 1}:'] + ['    ' + '\n    '.join([text[0], *text[line:line + 1]]) for text in texts]
            if a and b and a[2][0] == b[2][0] == 'F' and a[3] != b[3]:
                at = next((i for i, (x, y) in enumerate(zip(a[3], b[3])) if x != y), min(len(a[3]), len(b[3])))
                lines.append(f'    the packets differ from byte {at} on: {a[3][at:at + 8].hex(" ")} and {b[3][at:at + 8].hex(" ")}')
            return '\n'.join(lines)
    return ''


class Consoles:
    """The tests of one library. runs: name -> function. original: the module with the console that has the original in it: its class OriginalConsole and
    the function console_around_the_original. devices: see told() in packet_words.py."""
    unit = 'packets and notes'

    def __init__(self, library, runs, original='original_console', devices=()):
        self.library, self.runs, self.parts, self.original, self.devices = library, runs, list(runs), original, dict(devices)

    def run(self, pool, parts, programs, has_original=True):
        """Runs these runs with each build and, if available, the original and mixed pairs. `mixed` has the original and the first build, and
        each build with 64 bits has such a pair, too. Only runs ending with several consoles get pairs. programs: the name of a build -> (its
        program, the command in front of it or an empty list). Yields for each run its name, how many log entries it has apart from memory, and a
        dictionary: the kind -> (whether it is good, what is to say)."""
        kinds = {name: ([*runner, program],) for name, (program, runner) in programs.items()}
        if has_original:
            around = importlib.import_module(self.original).console_around_the_original(self.library)
            built = {f'mixed-{name}' if number else 'mixed': name for number, name in enumerate(kinds) if number == 0 or build.has_64_bits(name)}
            pairs = {pair: (*kinds[name], around) for pair, name in built.items()}
            kinds['original'] = None, around
        else:
            built, pairs = {}, {}
        waiting = {name: {kind: pool.submit(one_run, self.library, name, *consoles) for kind, consoles in kinds.items()} for name in parts}
        right = list(kinds)[-1]
        for name, by_kind in waiting.items():
            if pairs and by_kind[right].result()[2]:
                by_kind.update({kind: pool.submit(one_run, self.library, name, *consoles) for kind, consoles in pairs.items()})
        for name, by_kind in waiting.items():
            found = {kind: result.result()[:2] for kind, result in by_kind.items()}
            results = {}
            for kind, (failed, log) in found.items():
                other = found[right][1]
                if build.has_64_bits(built.get(kind, kind)):           # these tell nothing of their memory
                    log, other = ([entry for entry in one if entry[2] != 'M'] for one in (log, other))
                try:
                    difference, remark = first_difference(log, other, self.devices), ''
                    if difference and build.has_64_bits(built.get(kind, kind)):
                        difference, remark = first_difference(self.without_addresses(log), self.without_addresses(other), self.devices), 'equal but for addresses'
                except struct.error as error:
                    results[kind] = False, f'incomplete log entry: {error}'
                    continue
                said = [failed] if failed else []
                if difference:
                    said.append(f'differs from {right} at {difference}')
                results[kind] = not said, '; '.join(said) or remark
            yield name, sum(entry[2] != 'M' for entry in found[right][1]), results

    def without_addresses(self, log):
        """A log without what may be another number with 64 bits: addresses behind records of a library, which are longer then. Here there are none."""
        return log

    def show(self, name, program):
        """Prints one run in words. Returns whether it is good."""
        failed, log, _ = one_run(self.library, name, [program])
        print('\n'.join(told(log, self.devices)))
        print(failed or 'good')
        return not failed
