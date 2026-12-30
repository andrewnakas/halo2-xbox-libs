#!/usr/bin/env python3
"""Builds a library of src/ with a compiler of today, together with the program that tries it out.

  python native/build.py zlib                       with clang, for x86 with 32 bits
  python native/build.py zlib --with gcc            with gcc, only for x86 with 32 bits
  python native/build.py zlib --for arm64           for another processor: x86-32, x86-64, arm32 or arm64
  python native/build.py zlib --option=-O0          one more option for the compiler; several are possible

The libraries: zlib, and xnet, the network. The result is in build/native/x86-32-clang, or as the processor and the compiler are called: libzlib.a for
your own program, and zlib, the program that the tests run. It prints both names. A second run compiles only what has changed.

The sources of src/ are built as they are, but for their assembly: .asm files and functions that are assembly have C versions in in_c/, and for each
other piece of assembly the folders `instead` have C, which is put in its place in a copy of the source (prepare). native/port.h is read in front of
every file. What only one library needs is in the folder with its name:

  program.c or .cpp, or console/    the program that tries it out, with all that a port has to give
  instead/                          C in place of its assembly
  include/                          headers that it needs besides
  tests/                            what native/run_tests.py runs
  other .c and .cpp files           belong to the library: what no source gives that is built here

docs/NATIVE.md says what a port has to give and what was compared."""
import concurrent.futures
import functools
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'build', 'native')
COMPILERS = 6                                 # at the same time

# What the sources expect of a compiler, whatever the processor: wchar_t with 16 bits and `char` with a sign; the same memory may be read as another
# type; numbers with a sign start over when they grow too large; and `if (this == 0)` is a real question.
OPTIONS = ['-O2', '-fshort-wchar', '-fsigned-char', '-fno-strict-aliasing', '-fwrapv', '-fno-delete-null-pointer-checks', '-ffunction-sections', '-w']
MORE_OPTIONS = {
    # the words of Visual C++; and numbers may stand at any address, as on the console, though a processor such as an ARM reads two at once only from some
    'clang': ['-fms-extensions', '-fmax-type-align=1'],
    # an `operator new` may give memory full of zeros, and the constructor counts on them. For gcc a new object has no value before its constructor
    'gcc': ['-fno-lifetime-dse']}
LANGUAGE = {'.c': ['-std=gnu99'], '.cpp': ['-std=gnu++11', '-Wno-narrowing', '-fno-exceptions', '-fno-rtti']}
# processor -> options for clang, options for gcc (None: only clang builds for it here), the emulator that runs its programs on another computer
PROCESSORS = {
    'x86-32': (['-m32'], ['-m32'], None),
    'x86-64': (['-m64', '-fPIE'], None, None),
    'arm32': (['--target=arm-linux-gnueabihf', '-fuse-ld=lld'], None, 'qemu-arm'),
    'arm64': (['--target=aarch64-linux-gnu', '-fuse-ld=lld', '-fPIE'], None, 'qemu-aarch64')}


class Library:
    """sources: files of src/NAME, as patterns; in_c: files of in_c/NAME that stand for assembly; options: more for the compiler; header: is read after
    port.h in front of each file; only_32_bits: it keeps addresses in numbers of 32 bits; method_pointers: its pointers to methods become those of
    native/xnet/include."""

    def __init__(self, sources, in_c=(), options=(), header=None, only_32_bits=False, method_pointers=False):
        self.sources, self.in_c, self.options, self.header = sources, in_c, list(options), header
        self.only_32_bits, self.method_pointers = only_32_bits, method_pointers


LIBRARIES = {
    # zlib is made for a `long` of any size, and its types have to be the same for whoever calls it
    'zlib': Library(['one_call.cpp', *(f'orig/{name}.c' for name in ('deflate', 'inflate', 'trees', 'zutil', 'adler32', 'infblock', 'inftrees', 'infcodes',
                                                                     'infutil', 'inffast'))], options=['-Dk_long_as_it_is']),
    # the old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4. Records of the network count on it
    'xnet': Library(['*.cpp'], ['*.c'], ['-malign-double'], header='method_pointers.h', only_32_bits=True, method_pointers=True),
}


def folders(library):
    """The folders of native/ for a library: that for all, and its own."""
    return [HERE, os.path.join(HERE, library)]


# ---- the copies of the sources

def pieces(path):
    """The C that stands for assembly in one source: (function or macro, number of the piece) -> its lines. Number 0 stands for the whole body of a
    function, and for a macro. The form of these files is explained in native/instead/README.md."""
    found, key = {}, None
    if os.path.exists(path):
        for line in open(path, encoding='utf-8').read().split('\n'):
            head = re.fullmatch(r'//== (?:#define (\w+)|(in front)|(\w+)(?:, (?:piece (\d+)|(all of it)))?)', line)
            if head:
                key = (head[1] or head[2], 0) if head[1] or head[2] else (head[3], 0 if head[5] else int(head[4] or 1))
                if key in found:
                    sys.exit(f'{path}: {line[5:]} stands there twice')
                found[key] = []
            elif line.startswith('//=='):
                sys.exit(f'{path}: a head that build.py does not know: {line}')
            elif key:
                found[key].append(line)
    return {key: '\n'.join(lines).strip('\n').split('\n') for key, lines in found.items()}


def without_comment(line):
    return line.split('//')[0]


def replaced(text, instead, name, elsewhere=()):
    """A source whose assembly is replaced. instead: what pieces() gives for it. elsewhere: functions that in_c/ has; where one of them is assembly here,
    only its declaration stays. The lines keep their numbers for the messages of the compiler."""
    lines, out, used = text.split('\n'), [], set()
    function, number, at = None, 0, 0
    if ('in front', 0) in instead:
        used.add(('in front', 0))
        out.append(f'#line 1 "in front of {name}"')
        out.extend(instead['in front', 0])
    out.append(f'#line 1 "{name}"')

    def put(key, end):
        """replaces the lines from `at` up to `end`"""
        if key not in instead:
            sys.exit(f'{name}:{at + 1}: there is no C for this assembly ({key[0]}, {"piece " + str(key[1]) if key[1] else "all of it"})')
        used.add(key)
        out.extend([f'#line 1 "instead of the assembly of {key[0]}"', *instead[key], f'#line {end + 1} "{name}"'])
        return end

    while at < len(lines):
        line = lines[at]
        macro = re.match(r'\s*#\s*define\s+(\w+)', line)
        if macro:
            end = at
            while lines[end].endswith('\\'):
                end += 1
            end += 1
            if (macro[1], 0) in instead:
                at = put((macro[1], 0), end)
                continue            # any other macro stays: with assembly in it only a source that uses it is refused, by the compiler
            out.extend(lines[at:end])
            at = end
            continue
        # a function in one line
        short = re.match(r'([^\s/#].*?\b(\w+)\([^{}]*\)\s*)\{.*\}$', line)
        if short and (short[2], 0) in instead:
            out.append(short[1] + '{')
            at = put((short[2], 0), at + 1)
            out.insert(-1, '}')
            continue
        if line.startswith('{'):
            # the function whose name stands in front of the first parenthesis above
            head = at - 1
            while head > 0 and lines[head] and not lines[head].startswith(('//', '}', '#')) and not lines[head - 1].endswith((';', '}')):
                head -= 1
            called = re.search(r'([\w:~]+)\s*\(', ' '.join(without_comment(l) for l in lines[head:at]))
            function, number = called[1] if called else None, 0
            if function in elsewhere and (function, 0) not in instead and any(l.startswith(('// @asm', '//@asm')) for l in lines[max(0, head - 3):at]):
                while not lines[at].startswith('}'):
                    at += 1
                at += 1
                out.extend([';', f'#line {at + 1} "{name}"'])
                function = None
                continue
            if function and (function, 0) in instead:
                end = at
                while not lines[end].startswith('}'):
                    end += 1
                out.append('{')
                at = put((function, 0), end)
                continue
        elif line.startswith('}'):
            function = None
        if re.match(r'\s*__asm\b', without_comment(line)):
            end = at
            while end < len(lines) and re.match(r'\s*__asm\b', without_comment(lines[end])):
                if re.match(r'\s*__asm\s*(\{.*)?$', without_comment(lines[end]).rstrip()):
                    while '}' not in without_comment(re.sub(r';.*', '', lines[end])):
                        end += 1
                end += 1
            number += 1
            at = put((function, number), end)
            continue
        if '__asm' in without_comment(line):
            sys.exit(f'{name}:{at + 1}: assembly in a form that build.py does not know: {line.strip()}')
        out.append(line)
        at += 1
    if set(instead) - used:
        sys.exit(f'{name} has no assembly for: ' + ', '.join(f'{f}, {n}' for f, n in sorted(set(instead) - used)))
    return '\n'.join(out)


# A pointer to a method: what the method returns, its class, the name (none in a cast), and the parameters
METHOD_POINTER = re.compile(r'\b((?:const )?\w+(?: \*)?)\s*\((\w+)::\*(\w*)\)\(([^()]*)\)')


def write_if_new(path, text):
    """Leaves a file alone that has this text already, so that nothing is compiled again because of it."""
    if not os.path.exists(path) or open(path, encoding='utf-8').read() != text:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as f:
            f.write(text)


def prepare(library, copies, fault=None):
    """Copies the headers and the sources of a library to the folder `copies`, with C in place of their assembly, and with the headers of `folders` in
    place of those with the same names. The old compiler writes numbers of 64 bits as 5i64; that becomes 5LL. In files that the library does not use the
    assembly may stay: nobody compiles them. fault: see build."""
    wanted, headers, elsewhere = {os.path.relpath(p, ROOT) for p in paths(library)}, {}, set()
    for path in paths(library):
        if not os.path.relpath(path, ROOT).startswith('src'):               # the functions that it has
            elsewhere.update(re.findall(r'^(?!static\b)[A-Za-z_][\w ]*?[ *]+(\w+)\([^;{]*?\)\s*\n\{', open(path, encoding='utf-8').read(), re.M))
    for folder in folders(library):
        for path in glob.glob(os.path.join(folder, 'include', '**', '*.h'), recursive=True):
            headers[os.path.relpath(path, folder)] = path
    files = dict(headers)
    for top in ('include', *sorted({'src/' + p.split(os.sep)[1] for p in wanted if p.startswith('src')})):
        for path in glob.glob(os.path.join(ROOT, top, '**', '*.*'), recursive=True):
            if path.endswith(('.c', '.cpp', '.h', '.def')):
                files.setdefault(os.path.relpath(path, ROOT), path)
    for name, path in files.items():
        text, instead = open(path, encoding='utf-8', errors='replace').read(), {}
        if name.startswith('include') and name not in headers:
            for folder in folders(library):
                instead.update(pieces(os.path.join(folder, 'instead', name)))
        elif name.startswith(f'src/{library}/'):
            instead = pieces(os.path.join(HERE, library, 'instead', os.path.relpath(name, f'src/{library}')))
        if instead or name in wanted:
            text = replaced(text, instead, name, elsewhere)
        text = re.sub(r'\b(0x[0-9a-fA-F]+|\d+)i64\b', r'\1LL', text)
        if LIBRARIES[library].method_pointers and name not in headers:
            text = METHOD_POINTER.sub(lambda m: f's_method_pointer<{m[2]}, {m[1]}({m[4]})> {m[3]}'.rstrip(), text)
        if fault and name.startswith(f'src/{library}/') and os.path.basename(name) == fault[0]:
            if text.count(fault[1]) != 1:
                raise RuntimeError(f'{name} has the text "{fault[1]}" {text.count(fault[1])} times')
            text = text.replace(fault[1], fault[2])
        write_if_new(os.path.join(copies, name), text)


def paths(library):
    """The files of a library that are compiled, in src/, in_c/ and native/."""
    found = []
    for folder, patterns in (('src', LIBRARIES[library].sources), ('in_c', LIBRARIES[library].in_c)):
        for pattern in patterns:
            files = sorted(glob.glob(os.path.join(ROOT, folder, library, pattern)))
            if not files:
                sys.exit(f'{folder}/{library}/{pattern} is not there')
            found += [f for f in map(os.path.normpath, files) if f not in found]
    own = sorted(glob.glob(os.path.join(HERE, library, '*.c*')))
    return found + [path for path in own if os.path.splitext(os.path.basename(path))[0] != 'program']


def program_of(library):
    """The files of the program that tries a library out."""
    return glob.glob(os.path.join(HERE, library, 'program.c*')) or sorted(glob.glob(os.path.join(HERE, library, 'console', '*.cpp')))


# ---- the compiler

def compiler_name(compiler):
    """CLANG and GCC in the environment can name others, such as clang-19."""
    return os.environ.get(compiler.upper(), compiler)


def static(processor, options=()):
    """The option for a program that needs no libraries. With 64 bits it is one that the system puts above the first 4 gigabytes, with its memory: there
    an address that a source keeps in 32 bits does not work by chance. The checks of the compilers (sanitizers) need the libraries of the system."""
    if any(option.startswith('-fsanitize') for option in options):
        return []
    return ['-static-pie' if processor.endswith('64') else '-static']


def missing(processor, compiler, library=None):
    """Why nothing can be built for a processor, or run on this computer; or an empty string."""
    if library and LIBRARIES[library].only_32_bits and processor != 'x86-32':
        return f'{library} is only for x86-32: it keeps addresses in numbers of 32 bits'
    with TRIED:                                   # several libraries may ask at the same time
        return try_compiler(processor, compiler)


TRIED = threading.Lock()


@functools.lru_cache
def try_compiler(processor, compiler):
    """Builds and runs a small program. Returns what is missing for it."""
    clang, gcc, emulator = PROCESSORS[processor]
    options = clang if compiler == 'clang' else gcc
    if options is None:
        return f'{compiler} is not used for {processor}'
    for tool in (compiler_name(compiler), emulator):
        if tool and not shutil.which(tool):
            return f'{tool} is not installed'
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        source, program = os.path.join(folder, 'trial.cpp'), os.path.join(folder, 'trial')
        with open(source, 'w') as f:
            f.write('#include <math.h>\n#include <stdio.h>\nint main() { return puts("yes") < 0 || sqrt(4.0) != 2.0; }\n')
        for command in ([compiler_name(compiler), *options, *static(processor), source, '-lm', '-o', program],
                        [*([emulator] if emulator else []), program]):
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                said = (done.stderr.strip().splitlines() or ['it ends with an error'])[0]
                return f'{compiler} cannot build or run a program for {processor} here: {said}'
    return ''


def make(command, path, what):
    """Runs a command that makes the file `path`, which gets a name of its own first: so nobody sees it unfinished."""
    own = f'{path}.{os.getpid()}'
    done = subprocess.run([part.replace(path, own) for part in command], capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(f'{what}:\n{(done.stderr or done.stdout).strip()[:3000]}')
    os.replace(own, path)


def compile_one(path, command, folder, what=''):
    """Compiles one file, unless its object is newer than all that it was made of and was made with the same command. Returns the object."""
    mark = hashlib.sha1(' '.join([*command, path]).encode()).hexdigest()[:12]
    base = os.path.join(folder, 'objects', f'{os.path.basename(path)}.{mark}')
    if os.path.exists(base + '.o') and os.path.exists(base + '.d'):
        made = os.path.getmtime(base + '.o')
        parts = re.sub(r'\\\n', ' ', open(base + '.d').read()).split(': ', 1)[1].split()
        if all(os.path.exists(p) and os.path.getmtime(p) <= made for p in parts):
            return base + '.o'
    os.makedirs(os.path.dirname(base), exist_ok=True)
    make([*command, '-MMD', '-MF', base + '.d', '-c', path, '-o', base + '.o'], base + '.o', f'{os.path.relpath(path, ROOT)} does not go through{what}')
    return base + '.o'


def build(library, processor='x86-32', compiler='clang', options=(), fault=None, pool=None):
    """Builds a library and its program. Returns the path of the program. `fault`: (name of a source, a text in it, what is put there instead), to see
    whether the tests find it; the result is then in a folder of its own. `pool` runs the compilers; without one it makes its own."""
    if pool is None:
        with concurrent.futures.ThreadPoolExecutor(COMPILERS) as own:
            return build(library, processor, compiler, options, fault, own)
    top = os.path.join(OUT, '-'.join([f'{processor}-{compiler}', *(re.sub(r'\W+', '_', option).strip('_') for option in options)]))
    copies = os.path.join(OUT, 'sources', library)
    if fault:
        top = os.path.join(OUT, f'fault_in_{library}')
        copies = os.path.join(top, 'sources')
    prepare(library, copies, fault)

    def start(path, is_program=False):
        source = path
        if os.path.relpath(path, ROOT).startswith('src' + os.sep):
            source = os.path.join(copies, os.path.relpath(path, ROOT))
        command = command_for(path, library, os.path.join(copies, 'include'), processor, compiler, options, is_program)
        return pool.submit(compile_one, source, command, top, f' with {compiler} for {processor}')
    parts, main = [start(path) for path in paths(library)], [start(path, True) for path in program_of(library)]
    archive, program = os.path.join(top, f'lib{library}.a'), os.path.join(top, library)
    make([shutil.which('llvm-ar') or 'ar', 'rcs', archive, *(p.result() for p in parts)], archive, os.path.basename(archive))
    make([compiler_name(compiler), *PROCESSORS[processor][compiler != 'clang'], *options, *static(processor, options), '-Wl,--gc-sections',
          *(p.result() for p in main), archive, '-lstdc++', '-o', program], program, f'{library} with {compiler} for {processor} does not link')
    return program


def command_for(path, library, include, processor, compiler, options, is_program):
    """The compiler with all of its options for one file. include: the copies of the headers."""
    command = [compiler_name(compiler), *PROCESSORS[processor][compiler != 'clang'], *OPTIONS, *MORE_OPTIONS[compiler], *LANGUAGE[os.path.splitext(path)[1]]]
    if not os.path.relpath(path, ROOT).startswith('in_c'):
        command += ['-I', include, '-include', os.path.join(HERE, 'port.h')]
        if LIBRARIES[library].header:
            command += ['-include', os.path.join(include, LIBRARIES[library].header)]
        if is_program:
            command += ['-I', os.path.join(HERE, 'tests'), '-I', os.path.join(HERE, library, 'console')]
    return [*command, *LIBRARIES[library].options, *options]


def main(arguments):
    processor, compiler, options, wanted = 'x86-32', 'clang', [], []
    while arguments:
        word = arguments.pop(0)
        if word in ('--for', '--with') and arguments:
            value = arguments.pop(0)
            processor, compiler = (value, compiler) if word == '--for' else (processor, value)
        elif word.startswith('--option='):
            options.append(word.split('=', 1)[1])
        else:
            wanted.append(word)
    if not wanted or set(wanted) - set(LIBRARIES) or processor not in PROCESSORS or compiler not in ('clang', 'gcc'):
        sys.exit(__doc__)
    for library in wanted:
        reason = missing(processor, compiler, library)
        if reason:
            sys.exit(reason)
        try:
            program = build(library, processor, compiler, options)
        except RuntimeError as error:
            sys.exit(str(error))
        print(os.path.relpath(os.path.join(os.path.dirname(program), f'lib{library}.a'), ROOT))
        print(os.path.relpath(program, ROOT))


if __name__ == '__main__':
    main(sys.argv[1:])
