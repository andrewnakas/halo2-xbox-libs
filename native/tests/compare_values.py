"""Compares the variables that a library has read from the executable, or calculated, with those of the original, together with
native/tests/compare_values.h. Use addresses from the sources and build.addresses_of_variables when known. Otherwise use the list address. The
numbers go to the program through a pipe, and only counts come back."""
import functools
import glob
import os
import re
import struct
import subprocess

import build
from beside import block, cases, number

SIZES = {'char': 1, 'uint8_t': 1, 'int8_t': 1, 'uint16_t': 2, 'int16_t': 2, 'uint32_t': 4, 'int32_t': 4, 'int': 4, 'float': 4, 'double': 8}
MEMBERS = {'b': 1, 'w': 2, 'd': 4, 'a': 4, 't': 4}
NAME, COUNT, ADDRESS = r'(\w+)', r'([^,()]+)', r'(0x[0-9a-f]+)'


class Executable:
    """The user's executable. It is read in the same way as the memory of the original while that runs, because the functions below take either."""
    @staticmethod
    def read(address, size):
        from beside import original
        return original.image.rd(address, size)


@functools.lru_cache(None)
def known_addresses():
    """The variables by name: from config/globals.csv, and from lines such as `// @symbol _g_pair_16_low_sizes 0x42d4b8` in the sources."""
    found = {}
    for path in glob.glob(os.path.join(build.ROOT, 'src', '**', '*.*'), recursive=True) + glob.glob(os.path.join(build.ROOT, 'include', '*.h')):
        with open(path, encoding='utf-8', errors='replace') as file:
            found.update((name.lstrip('_'), int(address, 16)) for name, address in re.findall(r'@symbol (_g_\w+) 0x([0-9a-f]+)', file.read()))
    return {**found, **build.addresses_of_variables('d3d8')}


@functools.lru_cache(None)
def lines_of(folder):
    """The lines in the files of a folder of native/: a list of (name, how many, bytes of a number or None, form, the address that the line says). The macros of a
    file that make several lines are written out."""
    found = []
    for path in sorted(glob.glob(os.path.join(build.HERE, folder, '*from_executable.c*')) + glob.glob(os.path.join(build.HERE, folder, 'variables.c*'))):
        with open(path, encoding='utf-8') as file:
            text = re.sub(r'\\\n', ' ', file.read())
        for macro, parameters, body in re.findall(r'^#define (\w+)\(([^)]*)\)(.*(?:RECORDS|NUMBERS)\(.*)', text, re.M):
            names = [name.strip() for name in parameters.split(',') if name.strip() != '...']      # what `...` stands for is in no line
            for call in re.findall(rf'^\s*{macro}\((.*)\)$', text, re.M):
                values = [value.strip() for value in call.split(',')]
                made = body
                for name, value in zip(names, values):
                    made = re.sub(rf'(?:##)?\b{name}\b(?:##)?', lambda _, value=value: value, made)
                text += '\n' + re.sub(r';\s|(?<=\))\s+(?=RECORDS|WRITABLE)', ';\n', made)
        text = re.sub(r'^#define.*', '', text, flags=re.M)
        found += [(name, eval(count), SIZES[kind], '', int(address, 16)) for kind, name, count, address
                  in re.findall(rf'^\s*NUMBERS\((\w+), {NAME}, {COUNT}, {ADDRESS}\)', text, re.M)]
        found += [(name, eval(count), None, form, int(address, 16)) for name, count, address, form
                  in re.findall(rf'^\s*RECORDS\({NAME}, {COUNT}, {ADDRESS}, "(\w+)"\)', text, re.M)]
        found += [(name, eval(count), SIZES[kind], '', int(address, 16)) for kind, name, count, address
                  in re.findall(rf'^\s*CALCULATED\((\w+), {NAME}, [^,]+, {COUNT}, {ADDRESS}\)', text, re.M)]
    return found


def text_at(o, address):
    """A text with the 0 at its end; nothing for the address 0."""
    if address and hasattr(o, 'text'):
        return o.text(address) + b'\0'
    text = b''
    while address and not text.endswith(b'\0'):
        text += o.read(address + len(text), 1)
    return text


def bytes_of(o, address, count, size, form):
    """What the original has of a variable: its numbers, or of records the numbers and texts one behind the other."""
    if size:
        return o.read(address, count * size)
    found, packed, form = b'', form.startswith('p'), form.lstrip('p')
    for _ in range(count):
        for kind in form:
            address = address if packed else -(-address // MEMBERS[kind]) * MEMBERS[kind]
            value = o.read(address, MEMBERS[kind])
            address += MEMBERS[kind]
            found += text_at(o, struct.unpack('<I', value)[0]) if kind == 't' else value if kind != 'a' else b''
        largest = max(MEMBERS[kind] for kind in form)
        address = address if packed else -(-address // largest) * largest
    return found


def in_the_executable(name):
    """What the executable has in a variable of the lists, for a test whose made-up files and servers need the same: the bytes of its numbers, or its texts."""
    for folder in build.LIBRARIES:
        for line, count, size, form, address in lines_of(folder):
            if line == name:
                address = known_addresses().get(name, address)
                if size:
                    return Executable.read(address, count * size)
                record = sum(MEMBERS[kind] for kind in form.lstrip('p'))                # none with a text has a gap
                at = sum(MEMBERS[kind] for kind in form.lstrip('p').partition('t')[0])
                return [text_at(Executable, *struct.unpack('<I', Executable.read(address + record * i + at, 4)))[:-1].decode('latin-1') for i in range(count)]
    raise KeyError(name)


def variables_of(folders):
    """Each folder in a comparison must supply at least one variable."""
    for folder in folders:
        lines = lines_of(folder)
        if not lines:
            raise ValueError(f'no variables to compare in {folder}')
        yield from lines


def values_of(*folders):
    """A group of one case for the test of a library: all variables of these folders. The program answers it with compare_values."""
    @cases(1)
    def values(o, r, turn):
        lines, message = list(variables_of(folders)), b''
        for name, count, size, form, address in lines:
            message += block(name.encode()) + block(bytes_of(o, known_addresses().get(name, address), count, size, form))
        answer = [('variables with other numbers or texts', 0), ('variables that the test does not know', 0)]
        return f'{len(lines)} variables', number(-1) + number(len(lines)) + message, answer
    return values


def compare_in(command, *folders):
    """The same for a program that takes no such messages in between, as the consoles of the network: started with the word `values` it only does this. Returns what
    is wrong, or an empty text."""
    _, message, answer = values_of(*folders)(Executable, None, 0)
    done = subprocess.run([*command, 'values'], input=message[len(number(-1)):], capture_output=True)
    if done.returncode or len(done.stdout) != 4 * len(answer):
        return f'it ends with {done.returncode}: {done.stderr.decode(errors="replace").strip()}'
    found = zip((what for what, _ in answer), struct.unpack(f'<{len(answer)}I', done.stdout))
    return ', '.join(f'{count} {what}' for what, count in found if count)


def run_of_values(*folders):
    """A run for a library on native/system (runs.py there): each variable of these folders has to be on both sides what the executable says. Whoever has another one
    is named, but not what it holds. With 64 bits the test skips all record comparisons and checks only arrays of numbers."""
    def values(g):
        for name, count, size, form, address in variables_of(folders):
            place = known_addresses().get(name, address)
            if size:
                same = g.side.read(place, count * size) == Executable.read(place, count * size)
            else:
                same = g.side.is_whole or bytes_of(g.side, place, count, size, form) == bytes_of(Executable, place, count, size, form)
            g.expect(f'{name} is not that of the original', same)
    return values
