#!/usr/bin/env python3
"""Lists the places of a library that count on addresses with 32 bits, for whoever wants to bring it to 64: docs/NATIVE_64_BITS.md has a rule for each kind.

  python native/addresses.py wmadec            each place on a line of its own, with the line of the source, and at the end how many there are of each kind

Nothing is built. clang reads the sources of the library for x86-64, as native/build.py prepares them, and says what it finds. It does not see a size that
is written as a number, such as `byte place_for_a_timer[0x10]`; the records that have grown lead to those. One kind no compiler tells of, because it lies
between two sources: one declares a function with a number of 32 bits where the function itself has an address or a size."""
import collections
import concurrent.futures
import os
import re
import subprocess
import sys

import build

CUT, MADE, OFFSET, LONGER, DECLARED, OTHER = ('an address goes into 32 bits', '32 bits become an address', 'the offset of a member, no harm',
                                              'this record is longer', 'a function is declared with other lengths', 'the compiler does not take it')
KINDS = {'pointer-to-int-cast': CUT, 'void-pointer-to-int-cast': CUT, 'int-to-pointer-cast': MADE, 'int-to-void-pointer-cast': MADE}
# A number as long as an address, such as the handle of a file, that goes into a shorter variable. Of the other types with 64 bits clang says the same, but
# those are lengths, and distances within a record
PASSES_THROUGH = re.compile(r"loses integer precision: 'u?intptr_t'")
OPTIONS = ['-Wno-everything', '-Wpointer-to-int-cast', '-Wint-to-pointer-cast', '-Wshorten-64-to-32', '-DIS_LONGER(type)=0', '-ferror-limit=0', '-fsyntax-only']
FUNCTIONS = ['-w', '-O0', '-S', '-emit-llvm', '-o', '-']


def read(library, path, options):
    """Lets clang read one source of a library. Returns what it writes, and what it says."""
    copies = os.path.join(build.OUT, 'sources', library)
    name = os.path.relpath(path, build.ROOT)
    source = os.path.join(copies, name) if name.startswith('src' + os.sep) else path
    command = [word for word in build.command_for(path, library, os.path.join(copies, 'include'), 'x86-64', 'clang', [], False) if word != '-w']
    done = subprocess.run([*command, *options, source], capture_output=True, text=True)
    return done.stdout, done.stderr


def functions_in(library, path):
    """External functions in the compiler output, with their names, parameter and result types, definition flags and source files.
    Integers and pointers are listed by width in bits.
    They come from the form that clang gives a program in between, where each function has one line, such as `declare i32 @close_file(ptr noundef)`."""
    found = []
    for word, result, name, parameters in re.findall(r'^(define|declare) (.*?)@"?([\w.$]+)"?\((.*)', read(library, path, FUNCTIONS)[0], re.M):
        types = re.findall(r'(?:^|, )(\w+|\.\.\.)', re.sub(r'\)( |$).*', '', parameters)) + [result.split()[-1]]
        if ' internal ' not in f' {result}' and not name.startswith('llvm.'):
            found.append((name, ['64' if one in ('ptr', 'i64') else one.lstrip('i') for one in types], word == 'define', os.path.relpath(path, build.ROOT)))
    return found


def declared_otherwise(functions):
    """The places where a function is declared with a number of 32 bits for one of 64, or the other way round."""
    def words(lengths):
        return f'takes {", ".join(lengths[:-1]) or "nothing"} and returns {lengths[-1]}'
    own = {name: (lengths, file) for name, lengths, has_it, file in functions if has_it}
    for name, lengths, _, file in functions:
        right, where = own.get(name, (lengths, file))
        if len(right) == len(lengths) and any({one, other} == {'32', '64'} for one, other in zip(lengths, right)):
            yield file, 0, DECLARED, f'{name} {words(lengths)}; in {where} it {words(right)}'


def places_in(library, path):
    """What clang says about one source: a list of (file, line, kind, text of that line)."""
    said = read(library, path, OPTIONS)[1]
    found = []
    for file, line, message, text in re.findall(r'^(\S[^:\n]*):(\d+):\d+: (?:warning|error): (.*)\n\s*\d* \|(.*)', said, re.M):
        word = (re.findall(r'\[-W([\w-]+)\]$', message) or [''])[0]
        if word == 'shorten-64-to-32' and not PASSES_THROUGH.search(message):
            continue
        kind = CUT if word == 'shorten-64-to-32' else KINDS.get(word, OTHER)
        if kind == CUT and re.search(r'\)0\)->|OFFSET|_UP_TO\(|AROUND|OF_LINK', text):
            kind = OFFSET
        file = re.sub(r'^.*/sources/\w+/', '', os.path.relpath(file, build.ROOT) if file.startswith(build.ROOT) else file)
        text = text.strip()
        if 'layout_check' in message:
            kind, text = LONGER, (re.findall(r'CHECK_SIZE\((\w+)', text) or [text])[0]
        found.append((file, int(line), kind, text if kind != OTHER else f'{text}   ({message})'))
    return found


def main(words):
    if len(words) != 1 or words[0] not in build.LIBRARIES or not build.paths(words[0]):
        sys.exit(__doc__)
    library, parts = words[0], build.with_needs(words[0])
    for part in parts:
        build.prepare(part, os.path.join(build.OUT, 'sources', part))
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as pool:
        found = {place for places in pool.map(lambda path: places_in(library, path), build.paths(library)) for place in places}
        found.update(declared_otherwise([one for some in pool.map(lambda job: functions_in(*job), [(part, path) for part in parts for path in build.paths(part)])
                                         for one in some]))
    for file, line, kind, text in sorted(found):
        print(f'{file}:{line}: {kind}: {text}' if line else f'{file}: {kind}: {text}')
    count = collections.Counter(kind for _, _, kind, _ in found)
    print('\n' + (', '.join(f'{count[kind]} times {kind}' for kind in (CUT, MADE, OFFSET, LONGER, DECLARED, OTHER) if count[kind]) or 'nothing found'))


if __name__ == '__main__':
    main(sys.argv[1:])
