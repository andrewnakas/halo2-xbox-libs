"""The C versions on another processor. For every call that a test makes, the same call is made first in a program for the other processor
(other_processor.c), with the same numbers in memory; pointers and records have the form that they have there. What both leave behind is compared, but
for memory that a function gets by const pointers only: integers must be equal, and for floating point the largest difference is noted. The test
itself goes on to compare the results of this computer with the original."""
import ctypes
import glob
import math
import os
import re
import shutil
import struct
import subprocess

from compare import BUFFERS, Different

HERE = os.path.dirname(os.path.abspath(__file__))
IN_C = os.path.dirname(HERE)
ROOT = os.path.dirname(IN_C)

# name -> what it is, options for clang, the emulator that runs its programs here (None: the processor itself does)
PROCESSORS = {
    'arm64': ('ARM with 64 bits', ['--target=aarch64-linux-gnu', '-fuse-ld=lld'], 'qemu-aarch64'),
    'x86-32': ('x86 with 32 bits', ['-m32', '-msse2', '-mfpmath=sse'], None)}
# Functions of the tests that call C versions which have pointers to functions or numbers of 80 bits: the calls count for these.
CALLS_FOR = {'ftol2_of': ('crt_ftol2',), 'run_try_statements': ('except_handler', 'run_finally_blocks'), 'call_noting_block': ('call_frame_block',)}
# How far floating point may be off, as a part of the largest finite number of the result, whatever its sign.
MOST = {4: 1e-6, 8: 1e-15}

FOUND = {}      # C function -> [number of calls, largest difference, whether 0 stood for -0, number of calls that differ]


def folder(processor):
    return os.path.join(ROOT, 'build', 'in_c', processor)


def missing(processor):
    """Why the programs for a processor cannot be built or run on this computer, or an empty string."""
    what, options, emulator = PROCESSORS[processor]
    if emulator and not shutil.which(emulator):
        return f'{emulator} is not installed (on Debian or Ubuntu the package qemu-user)'
    os.makedirs(folder(processor), exist_ok=True)
    path = os.path.join(folder(processor), f'can_build.{os.getpid()}')       # two runs of the tests may ask at the same time
    with open(path + '.c', 'w') as f:
        f.write('#include <math.h>\n#include <stdio.h>\nint main(void) { return puts("yes") < 0 || isnan(sqrt(4.0)); }\n')
    try:
        subprocess.run([os.environ.get('CLANG', 'clang'), *options, '-static', path + '.c', '-lm', '-o', path], check=True, capture_output=True)
        subprocess.run([*([emulator] if emulator else []), path], check=True, capture_output=True)
    except (OSError, subprocess.CalledProcessError) as error:
        lines = (getattr(error, 'stderr', None) or str(error).encode()).decode(errors='replace').strip().splitlines()
        said = next((line for line in lines if 'error' in line), lines[0] if lines else error)
        return f'clang cannot build or run a program for {what} here: {said}'
    finally:
        for made in (path + '.c', path):
            if os.path.exists(made):
                os.remove(made)
    return ''


# ---- the calls, written in C ----

INTEGERS = ('int', 'short', 'unsigned int', 'unsigned short', 'unsigned char', 'size_t', 'uintptr_t', 'int16_t', 'int32_t', 'int64_t', 'uint8_t',
            'uint16_t', 'uint32_t', 'uint64_t', 'u8', 'u32', 's32')


def prototypes(path):
    """The functions of a C file that others can call: name -> (type of the result, types of the parameters)."""
    text = re.sub(r'//.*', '', open(path, encoding='utf-8').read())
    out = {}
    for result, name, parameters in re.findall(r'^(?!static\b)([A-Za-z_][\w ]*?[ *]+)(\w+)\(([^;{]*?)\)\s*\n\{', text, re.M):
        types = [re.sub(r'\s*\w+$', '', ' '.join(p.split())) for p in parameters.split(',')] if parameters.strip() != 'void' else []
        out[name] = result.strip(), types
    return out


def argument(kind, i):
    """C for argument i of a call as a value of this type, and how many numbers of the message it takes; None for a type that no test passes."""
    if kind.endswith('*'):
        return f'({kind})(uintptr_t)a[{i}]', 1
    if kind in INTEGERS:
        return f'({kind})a[{i}]', 1
    if kind in ('float', 'double'):
        return f'{kind}_of(a[{i}])', 1
    if kind == 's_vector':
        return f'(s_vector){{ (float *)(uintptr_t)a[{i}], (float *)(uintptr_t)a[{i + 1}], (int)a[{i + 2}] }}', 3
    return None


def write_calls(path, source, first):
    """Writes a C file with the functions of `source` and one function more for each that takes its arguments out of a message. Leaves out those with
    a parameter that no message has (`argument`) or a long double result, which no test calls directly. Returns the names of the others."""
    names, lines = [], [f'#include "{source}"', f'#include "{HERE}/other_processor.h"']
    for name, (result, types) in prototypes(source).items():
        taken, parts = 0, []
        for kind in types:
            part = argument(kind, taken)
            if part is None:
                break
            parts.append(part[0])
            taken += part[1]
        if len(parts) < len(types) or result == 'long double':
            continue
        call = f'{name}({", ".join(parts)})'
        body = {'void': f'{call};\n\treturn 0;', 'float': f'return bits_of_float({call});', 'double': f'return bits_of_double({call});'}.get(
            result, f'return (uint64_t)(uintptr_t){call};' if result.endswith('*') else f'return (uint64_t)(int64_t){call};')
        lines.append(f'uint64_t call_{first + len(names)}(const uint64_t *a);\nuint64_t call_{first + len(names)}(const uint64_t *a)\n{{\n\t(void)a;'
                     f'\n\t{body}\n}}')
        names.append(name)
    with open(path, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    return names


def plan(library, tables):
    """The functions and the variables of a library, in the order in which the program has them, with the types of the functions."""
    files = sorted(glob.glob(os.path.join(IN_C, library, '*.c'))) + glob.glob(os.path.join(HERE, library + '_support.c'))
    support = [name for path in files if path.endswith('_support.c')
               for name in re.findall(r'^(?!static )(?:\w+ )+\*?(g_\w+);', open(path, encoding='utf-8').read(), re.M)]
    types = {}
    for path in files:
        types.update(prototypes(path))
    return files, sorted(tables or {}) + sorted(set(support)), types


def build(library, tables, processor, flags):
    """Builds the program for one library."""
    top = folder(processor)
    os.makedirs(top, exist_ok=True)
    files, variables, _ = plan(library, tables)
    names, made = [], []
    for path in files:
        made.append(os.path.join(top, f'{library}_{os.path.basename(path)}'))
        names += write_calls(made[-1], path, len(names))
    lines = [f'#include "{HERE}/other_processor.h"']
    lines += [f'_Alignas(64) unsigned char {name}[{size}];' for name, size in (tables or {}).items()]
    lines += [f'extern unsigned char {name}[];' for name in variables if name not in (tables or {})]
    lines += [f'uint64_t call_{i}(const uint64_t *a);' for i in range(len(names))]
    lines += ['const call g_calls[] = { ' + ', '.join(f'call_{i}' for i in range(len(names))) + ' };', f'const int g_call_count = {len(names)};',
              'void *const g_variables[] = { ' + ', '.join([*variables, '0']) + ' };', f'const int g_variable_count = {len(variables)};']
    made.append(os.path.join(top, f'{library}_calls.c'))
    with open(made[-1], 'w') as f:
        f.write('\n'.join(lines) + '\n')
    with open(os.path.join(top, f'{library}.txt'), 'w') as f:
        f.write(' '.join(names) + '\n' + ' '.join(variables) + '\n')
    subprocess.run([os.environ.get('CLANG', 'clang'), '-std=c11', '-w', *PROCESSORS[processor][1], *flags, '-static', '-fno-builtin-memcpy',
                    os.path.join(HERE, 'other_processor.c'), *made, '-lm', '-o', os.path.join(top, library)], check=True)


# ---- the memory of both ----

def is_pointer(kind):
    return kind is ctypes.c_void_p or hasattr(kind, 'contents')


class Program:
    """The program for the other processor, and what is known about its memory."""

    def __init__(self, library, tables, processor):
        top = folder(processor)
        emulator = PROCESSORS[processor][2]
        self.what = PROCESSORS[processor][0]
        self.process = subprocess.Popen([*([emulator] if emulator else []), os.path.join(top, library)], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE)
        names, variables = (line.split() for line in open(os.path.join(top, f'{library}.txt')).read().split('\n')[:2])
        self.number = {name: i for i, name in enumerate(names)}
        self.pointer_size, self.memory, *addresses = struct.unpack(f'<{2 + len(variables)}Q', self.receive(8 * (2 + len(variables))))
        self.variables = {name: [None, None, address, None] for name, address in zip(variables, addresses)}   # type, address here, there, bytes there
        self.types = plan(library, tables)[2]
        self.pointers = {}      # memory that the C versions have allocated: address here -> address there

    def close(self):
        self.process.stdin.close()
        self.process.wait()
        self.process.stdout.close()

    def receive(self, size):
        data = self.process.stdout.read(size)
        if len(data) != size:
            raise Different(f'the program for {self.what} has stopped')
        return data

    def ask(self, number, arguments, writes, reads):
        """One message and its answer: the result and the bytes of each read."""
        parts = [struct.pack(f'<{4 + len(arguments)}Q', number, len(arguments), len(writes), len(reads), *arguments)]
        for address, data in writes:
            parts += [struct.pack('<2Q', address, len(data)), data]
        parts += [struct.pack('<2Q', address, size) for address, size in reads]
        message = b''.join(parts)
        self.process.stdin.write(struct.pack('<Q', len(message)) + message)
        self.process.stdin.flush()
        result = struct.unpack('<Q', self.receive(8))[0]
        return result, [self.receive(size) for _, size in reads]

    def layout(self, kind):
        """Size and alignment of a type there. Structures and arrays have the same members, but pointers may be shorter."""
        if is_pointer(kind):
            return self.pointer_size, self.pointer_size
        if hasattr(kind, '_fields_'):
            size = most = 1
            size = 0
            for _, member in kind._fields_:
                member_size, align = self.layout(member)
                size, most = (size + align - 1) // align * align + member_size, max(most, align)
            return (size + most - 1) // most * most, most
        if hasattr(kind, '_length_'):
            size, align = self.layout(kind._type_)
            return size * kind._length_, align
        size = ctypes.sizeof(kind)
        return size, min(size, self.pointer_size)

    def members(self, kind, here, there=0):
        """All numbers of a type: (type, address here, distance there). An array of numbers is one."""
        if hasattr(kind, '_fields_'):
            for name, member in kind._fields_:
                size, align = self.layout(member)
                there = (there + align - 1) // align * align
                yield from self.members(member, here + getattr(kind, name).offset, there)
                there += size
        elif hasattr(kind, '_length_') and (hasattr(kind._type_, '_fields_') or hasattr(kind._type_, '_length_') or is_pointer(kind._type_)):
            for i in range(kind._length_):
                yield from self.members(kind._type_, here + i * ctypes.sizeof(kind._type_), there + i * self.layout(kind._type_)[0])
        else:
            yield kind, here, there

    # ---- a call ----

    def place(self, call, address, kind, size, data):
        """Gives a piece of memory of this computer a place there for the time of a call, and returns the address."""
        call['next'] = (call['next'] + 63) // 64 * 64 + address % 64
        there = call['next']
        call['next'] += (size if kind is None else self.layout(kind)[0]) + 1
        call['places'][address] = there, kind, size
        call['writes'].append((there, data if kind is None else self.packed(call, kind, address)))
        return there

    def packed(self, call, kind, address):
        out = bytearray(self.layout(kind)[0])
        for member, here, there in self.members(kind, address):
            data = ctypes.string_at(here, ctypes.sizeof(member))
            if is_pointer(member):
                data = self.address_of(call, struct.unpack('<Q', data)[0]).to_bytes(self.pointer_size, 'little')
            out[there:there + len(data)] = data
        return bytes(out)

    def address_of(self, call, here):
        """The address there for one of this computer. What is no address at all, but a number in its place, stays as it is."""
        if not here:
            return 0
        for start, (there, kind, size) in call['places'].items():
            if start <= here < start + max(size, 1):
                return there + here - start
        found = BUFFERS.get(here)
        start = here
        if found is None:
            for start, found in list(BUFFERS.items()):
                if start <= here < start + ctypes.sizeof(found):
                    break
            else:
                return self.pointers.get(here, here)
        size = ctypes.sizeof(found)
        return self.place(call, start, None, size, ctypes.string_at(start, size)) + here - start

    def pointer(self, call, value):
        """The address there for an argument that is a pointer."""
        if value is None:
            return 0
        if isinstance(value, bytes):
            address = ctypes.cast(value, ctypes.c_void_p).value
            return call['places'][address][0] if address in call['places'] else self.place(call, address, None, len(value), value)
        value = getattr(value, '_obj', value)        # what byref() was made of
        if isinstance(value, ctypes.c_void_p) and not call['is_reference']:
            return self.address_of(call, value.value)
        if isinstance(value, int):
            return self.address_of(call, value)
        address, kind = ctypes.addressof(value), type(value)
        if address in call['places']:
            return call['places'][address][0]
        size = ctypes.sizeof(value)
        if hasattr(kind, '_length_') and not hasattr(kind._type_, '_fields_'):
            return self.place(call, address, None, size, bytes(value))
        return self.place(call, address, kind, size, None)

    def paired(self, name, function, result, kinds):
        """A function of this computer that makes its calls there, too."""
        number, (result_type, types) = self.number[name], self.types[name]
        entry = FOUND.setdefault(name, [0, 0.0, False, 0])

        def run(*values):
            before = entry[1]
            entry[1] = 0.0
            result = both(*values)
            entry[3] += entry[1] > 0
            entry[1] = max(entry[1], before)
            return result

        def both(*values):
            call = {'next': self.memory, 'places': {}, 'writes': []}
            arguments, kept, numbers = [], set(), {}
            for value, kind, in_c in zip(values, kinds, types):
                if in_c == 's_vector':
                    vector = [self.address_of(call, value.re), self.address_of(call, value.im), value.step & 0xffffffffffffffff]
                    numbers.update({start: 4 for start in call['places'] if start not in numbers})
                    arguments += vector
                elif in_c.endswith('*'):
                    before = set(call['places'])
                    call['is_reference'] = hasattr(value, '_obj')
                    there = self.pointer(call, value)
                    arguments.append(there)
                    size = {'float': 4, 's_complex': 4, 's_real_factor': 4, 'double': 8}.get(in_c.rstrip(' *').removeprefix('const '), 0)
                    new = set(call['places']) - before
                    numbers.update({start: size for start in new})
                    if in_c.startswith('const '):
                        kept |= new
                    else:                       # the function may write to memory that an argument before this one has as const
                        kept -= {start for start, (place, _, room) in call['places'].items() if place <= there < place + max(room, 1)}
                elif kind in (ctypes.c_float, ctypes.c_double):
                    arguments.append(int.from_bytes(bytes(kind(value)), 'little'))
                else:
                    arguments.append(int(getattr(value, 'value', value)) & 0xffffffffffffffff)
            for variable in self.variables.values():
                if variable[0] is not None:
                    data = self.packed(call, *variable[:2])
                    if data != variable[3]:
                        call['writes'].append((variable[2], data))
                        variable[3] = data
            reads = [(there, size if kind is None else self.layout(kind)[0]) for start, (there, kind, size) in call['places'].items()
                     if start not in kept]
            changing = [v for v in self.variables.values() if v[0] is not None]
            reads += [(v[2], len(v[3])) for v in changing]
            answer, after = self.ask(number, arguments, call['writes'], reads)

            ours = function(*values)
            entry[0] += 1
            what = f'{name} on {self.what}'
            if result_type.endswith('*'):
                here = ours if isinstance(ours, int) or ours is None else ctypes.cast(ours, ctypes.c_void_p).value
                self.same_pointer(call, what, here or 0, answer)
            elif result is ctypes.c_float:
                self.same_numbers(entry, what, 4, struct.pack('<f', ours), struct.pack('<I', answer))
            elif result is ctypes.c_double:
                self.same_numbers(entry, what, 8, struct.pack('<d', ours), struct.pack('<Q', answer))
            elif result is not None and (answer - ours) & (1 << 8 * ctypes.sizeof(result)) - 1:
                raise Different(f'{what} returns {answer:x}, not {ours}')
            for (start, (_, kind, size)), data in zip([p for p in call['places'].items() if p[0] not in kept], after):
                if kind is None:
                    self.same_numbers(entry, what, numbers.get(start, 0), ctypes.string_at(start, size), data)
                else:
                    self.same_structure(call, entry, what, kind, start, data)
            for variable, data in zip(changing, after[len(after) - len(changing):]):
                variable[3] = data
                self.same_structure(call, entry, what, variable[0], variable[1], data)
            return ours
        return run

    # ---- the comparison ----

    def same_pointer(self, call, what, here, there):
        """Two pointers mean the same: both null, the same number, or the same place in the memory of this call. If the one of this computer is not in
        that memory, both are taken for memory that the functions have allocated, and noted as a pair."""
        if here == there or any(start <= here <= start + size and place + here - start == there
                                for start, (place, _, size) in call['places'].items()):
            return
        if not here or not there:
            raise Different(f'{what}: only one of two pointers is null')
        if any(start <= here < start + size for start, (_, _, size) in call['places'].items()):
            raise Different(f'{what}: two pointers mean different places')
        self.pointers[here] = there

    def same_structure(self, call, entry, what, kind, address, data):
        for member, here, there in self.members(kind, address):
            if is_pointer(member):
                self.same_pointer(call, what, struct.unpack('<Q', ctypes.string_at(here, 8))[0],
                                  int.from_bytes(data[there:there + self.pointer_size], 'little'))
            else:
                size = ctypes.sizeof(member)
                number = {ctypes.c_float: 4, ctypes.c_double: 8}.get(member, 0)
                self.same_numbers(entry, what, number, ctypes.string_at(here, size), data[there:there + size])

    def same_numbers(self, entry, what, size, ours, theirs):
        """size: of a floating point number in it, or 0 if all bits must be equal."""
        if ours == theirs:
            return
        if not size:
            raise Different(f'{what}: other bytes than on this computer')
        count = len(ours) // size
        form = f'<{count}{"f" if size == 4 else "d"}'
        a, b = struct.unpack(form, ours[:count * size]), struct.unpack(form, theirs[:count * size])
        largest = max((abs(x) for x in a if math.isfinite(x)), default=0.0)
        for i, (x, y) in enumerate(zip(a, b)):
            if x == y:
                entry[2] = entry[2] or math.copysign(1.0, x) != math.copysign(1.0, y)
            elif not (math.isnan(x) and math.isnan(y)):
                difference = abs(x - y) / largest if largest else math.inf
                if not difference <= MOST[size]:
                    raise Different(f'{what}: number {i} is {y!r}, not {x!r} as on this computer')
                entry[1] = max(entry[1], difference)

    def compare_bytes(self, address, data, size):
        """Memory that a C version has allocated."""
        there = self.pointers[address]
        self.same_numbers([0, 0.0, False, 0], f'a table on {self.what}', size, data, self.ask(1 << 32, [], [], [(there, len(data))])[1][0])

    def compare_structure(self, kind, address):
        data = self.ask(1 << 32, [], [], [(self.pointers[address], self.layout(kind)[0])])[1][0]
        self.same_structure({'places': {}, 'next': self.memory, 'writes': []}, [0, 0.0, False, 0], f'a record on {self.what}', kind, address, data)
