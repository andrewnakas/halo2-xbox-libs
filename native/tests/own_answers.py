"""Checks with answers from Python or the example programs themselves."""
import random
import struct
import subprocess
import zlib

from beside import TIME_LIMIT, block, number


def answer(program, message):
    done = subprocess.run([program], input=message, capture_output=True, timeout=TIME_LIMIT, check=True)
    return done.stdout


def compression(program):
    """Use Python's zlib on the other end of each transfer. Two encoders can choose different matches."""
    import test_zlib
    rng = random.Random(2004)
    for level in range(-1, 10):
        for kind in test_zlib.KINDS:
            plain = test_zlib.sample(rng, kind, rng.choice((1, 259, 9000, 70000)))
            room = len(plain) + 256
            own = number(level & 1)
            packed = answer(program, number(1) + number(level) + number(room) + own + block(plain))
            status, size, capacity = struct.unpack_from('<III', packed)
            if (status, capacity, len(packed)) != (0, room, room + 16) or size > room or packed[-4:] != number(0):
                return f'packing {kind} at level {level} returned {status}, length {size}, capacity {capacity} or left memory in use'
            reader = zlib.decompressobj()
            if reader.decompress(packed[12:12 + size]) != plain or not reader.eof or reader.unused_data:
                return f'Python could not recover {kind} at level {level}'
            size = number(len(plain))
            unpacked = answer(program, number(0) + number(0) + size + own + block(zlib.compress(plain, level)))
            if unpacked != number(0) + size + block(plain) + number(0):
                return f'unpacking {kind} at level {level} differs'
    return ''


def cases(program, group):
    """Run one family in a single process. Report the first case with a different reply."""
    inputs = list(group())
    result = answer(program, b''.join(message for _, message, _ in inputs))
    at = 0
    for name, _, expected in inputs:
        if result[at:at + len(expected)] != expected:
            return f'{name} differs'
        at += len(expected)
    return '' if at == len(result) else f'extra output from {group.__name__}'


def numbers_and_sorting(program):
    """Exercise run_whole_numbers and run_sort of native/libcmt/program.cpp."""
    for n in (-(1 << 63), -2147483648, -21, 0, 19, 2147483647, 1 << 32, (1 << 63) - 1):
        if answer(program, number(2) + block(f'  {n:+d} end\0'.encode())) != number(n) + block(struct.pack('<q', n)):
            return f'wrong integer for {n}'
    rng = random.Random(2004)
    for width in (4, 7, 32):
        rows = {i: number(i) + rng.randbytes(width - 4) for i in rng.sample(range(-1000, 1000), 251)}
        found = answer(program, number(5) + number(width) + block(b''.join(rows.values())))
        if found != block(b''.join(rows[i] for i in sorted(rows))):
            return f'wrong order or contents of {width}-byte records'
    return ''


def words(program, group):
    _, message, [(_, expected)] = group(None, None, 0)
    actual = answer(program, message)
    if actual == expected:
        return ''
    at = next((i for i, (a, b) in enumerate(zip(actual, expected)) if a != b), min(len(actual), len(expected)))
    return f'{group.__name__} at byte {at} expected {expected[at:at+48]!r}, got {actual[at:at+48]!r}'


def groups(library):
    """Named checks for a single program, shared by the ordinary run and the fault search."""
    if library == 'libcmt':
        import own_numbers
        tests = (own_numbers.printing, own_numbers.scanning, own_numbers.strings, own_numbers.mathematics)
        return {'numbers_and_sorting': numbers_and_sorting, **{test.__name__: lambda program, f=test: cases(program, f) for test in tests}}
    if library == 'zlib':
        import own_streams
        return {'compression': compression, 'streams': lambda program: own_streams.check(program, answer)}
    if library == 'gamepads':
        from test_gamepads import gamepads
        return {'gamepads': lambda program: words(program, gamepads)}
    return {}


# A result of each program in native/pc/tests/runs. The usual test also compares every line and file with a 32-bit build.
PC = {
    'files': 'written: 1, 33 bytes',
    'folders': 'made twice: 0, error 183',
    'saved_games': 'U:\\A952A1093F22\\hero.sav: 1, error 0',
    'next_program': 'written: 0',
    'program_on_the_disc': 'read: 0, title 64',
    'threads': 'the score: 455',
    'mutexes': 'given back: 1, error 0',
    'pages': 'two pages: 1',
    'heap': '313 bytes: 1 313',
    'streams': 'at 5550',
    'memory_of_c': 'longer: 50000, it has its content: 1',
    'mathematics': 'sinh is as on the console: 1',
    'network_heap': '10114 bytes: 1 10240, in the heap: 1',
    'sound': 'a buffer: 0',
}


def pc_runs(programs):
    """With a 32-bit reference, also compare every line and file as in the full suite."""
    import test_pc_runs
    reference = next((kind for kind in programs if kind.startswith('x86-32-')), None)
    for part, wanted in PC.items():
        logs = {kind: test_pc_runs.play(part, [program]) for kind, (program, _) in programs.items()}
        for kind, lines in logs.items():
            if lines[-1] != f'it ends with {test_pc_runs.GOOD_ENDS.get(part, 0)}' or wanted not in lines:
                yield f'{kind} {part} expected {wanted!r}, got {lines[0][:100]!r}, {lines[-1]}'
            elif reference and kind != reference:
                wrong = test_pc_runs.difference(part, lines, logs[reference], kind.endswith('gcc') or reference.endswith('gcc'))
                if wrong:
                    yield f'{kind} {part} {wrong}'
