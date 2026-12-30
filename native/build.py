#!/usr/bin/env python3
"""Builds a library of src/ with a compiler of today, together with the program that tries it out.

  python native/build.py zlib                       with clang, for x86 with 32 bits
  python native/build.py zlib --with gcc            with gcc, only for x86: with 32 bits, or with 64 if --for says x86-64
  python native/build.py zlib --for arm64           for another processor: x86-32, x86-64, arm32 or arm64
  python native/build.py zlib --for x86-32-windows  for Windows with 32 bits, with clang and the headers and libraries of MinGW
  python native/build.py zlib --option=-O0          one more option for the compiler; several are possible
  python native/build.py pc --own=my/hello.cpp      your program on the kernel of native/pc, in place of the example: docs/NATIVE_PC.md

The libraries: zlib; xnet, the network; libcmt, strings and sorting of the C library; xapilib, what a game calls instead of Windows: files, waiting, memory
and time; other, the heap for the network code of the game; xonline, the unpacking of downloads; xonlines, signature files; initializers, constants that are
calculated before the game starts; voice, the engine that carries voices; and pc, the kernel of the console on the system of a PC, see docs/NATIVE_PC.md. The
result is in build/native/x86-32-clang, or as the processor and the compiler are called: libzlib.a for your own program, and zlib, the program that the tests
run. It prints the names. A second run compiles only what has changed.

The sources of src/ are built as they are, but for their assembly: .asm files and functions that are assembly have C versions in in_c/, and for each
other piece of assembly the folders `instead` have C, which is put in its place in a copy of the source (prepare). native/port.h is read in front of
every file. A file whose name ends in _on_linux or _on_windows is only built for that system. What only one library needs is in the folder with its name:

  program.c or .cpp                 the program that tries it out
  console/                          a made-up console around the library, for one that needs more than memory and data: what a port replaces. The
                                    kernel is in native/console for whole programs, or in native/system where the test compares each step
  programs/                         in place of program.c: the programs that run on such a console, if there are many
  instead/                          C in place of its assembly. A library that has some sources of another one (`folder`) takes what that one has here, too
  include/                          headers in place of those of the console or of the old compiler, and those that it needs besides
  tests/                            what native/run_tests.py runs
  other .c and .cpp files           belong to the library: what no source gives that is built here. variables.cpp has the variables that src/ only declares

docs/NATIVE.md says what a port has to give and what was compared."""
import concurrent.futures
import dataclasses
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

import layouts

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'build', 'native')
COMPILERS = 6                                 # at the same time

# What the sources expect of a compiler, whatever the processor: wchar_t with 16 bits and `char` with a sign; the same memory may be read as another
# type; numbers with a sign start over when they grow too large; `if (this == 0)` is a real question; and no rounding is left out. Many records end with an
# array that has one entry in its declaration and more in memory: the checks that some makers of Linux switch on in gcc would end the program there.
OPTIONS = ['-O2', '-fshort-wchar', '-fsigned-char', '-fno-strict-aliasing', '-fwrapv', '-fno-delete-null-pointer-checks', '-ffp-contract=off',
           '-ffunction-sections', '-U_FORTIFY_SOURCE', '-w']
MORE_OPTIONS = {
    # the words of Visual C++; and numbers may stand at any address, as on the console, though a processor such as an ARM reads two at once only from some
    'clang': ['-fms-extensions', '-fmax-type-align=1'],
    # an `operator new` may give memory full of zeros, and the constructor counts on them. For gcc a new object has no value before its constructor
    'gcc': ['-fno-lifetime-dse']}
# How the sources of src/ calculate. The old compiler gave their expressions to the coprocessor, which keeps 53 bits between the steps, also where the
# numbers are floats. So does clang with this option on any processor. gcc needs the coprocessor for it; the second option keeps it from going on with
# an unrounded number where the original reads the rounded one back from an array. Not for in_c/, which stands for code that rounds each step, and not
# for programs and their consoles, whose made-up chips calculate the same whoever has built them.
WITH_53_BITS = {'clang': ['-ffp-eval-method=double'], 'gcc': ['-mfpmath=387', '-fno-tree-pre']}
# In place of -w: the compiler refuses to cut an address to 32 bits, to make one of a number that long, and to hand a SHORT_POINTER to a function that takes
# any number of arguments, because that would read a whole address there
REFUSE_SHORT_ADDRESSES = ['-Wno-everything', '-Werror=pointer-to-int-cast', '-Werror=int-to-pointer-cast', '-Werror=class-varargs']
LANGUAGE = {'.c': ['-std=gnu99'], '.cpp': ['-std=gnu++11', '-Wno-narrowing', '-fno-exceptions', '-fno-rtti']}
X86_32 = ['-m32', '-msse2', '-mfpmath=sse']
# processor -> options for clang, options for gcc (None: only clang builds for it here), the command in front of a program that runs it on another computer or
# system. Linux puts the libraries of Wine at another address each time, now and then where the console has its memory: setarch -R keeps it from that
PROCESSORS = {
    'x86-32': (X86_32, X86_32, []),
    'x86-64': (['-m64', '-fPIE'], ['-m64', '-fPIE'], []),
    'arm32': (['--target=arm-linux-gnueabihf', '-fuse-ld=lld'], None, ['qemu-arm']),
    'arm64': (['--target=aarch64-linux-gnu', '-fuse-ld=lld', '-fPIE'], None, ['qemu-aarch64']),
    'x86-32-windows': (['--target=i686-w64-mingw32', '-msse2', '-mfpmath=sse', '-fno-threadsafe-statics'], None,
                       ['setarch', '-R', 'wine'])}


@dataclasses.dataclass
class Library:
    """How one library is built."""
    sources: list = ()                       # files of src/NAME, as patterns
    in_c: list = ()                          # files of in_c/NAME that stand for assembly
    options: list = ()                       # more for the compiler
    folder: str = ''                         # another NAME for these files
    header: str = ''                         # is read after port.h in front of each source, but not of the program
    needs: list = ()                         # libraries whose folders of native/ and whose functions this one takes, too
    only_32_bits: bool = False               # it is not built by itself with 64 bits, see not_made_for
    whole_addresses: bool = False            # it keeps addresses in 32 bits only with the words of include/short_addresses.h: with 64 the compiler refuses any
                                             # other place
    not_on_windows: str = ''                 # why it is not built for Windows
    not_on_arm32: str = ''                   # the same for an ARM with 32 bits
    method_pointers: bool = False            # its pointers to methods become those of native/xnet/include
    whole: bool = False                      # all of its files are linked, also those that nobody names
    # the program that tries it out
    shared: list = ()                        # more files of native/ that belong to the library, as patterns there: parts of consoles that it uses as they are
    console: list = ()                       # the files of its console, as patterns in native/, for one that is put together from parts of others
    on_system: bool = False                  # it runs on the console of native/system, and not on that of native/console
    fixed_places: bool = False               # its variables lie where they are in the original, see `places`. With 64 bits they are too long for that, and the
                                             # test asks the compiler how long they are: native/layouts.py
    own_alone: bool = False                  # the files of --own stand in place of its whole program, and not only of those with the same names
    asked: list = ()                         # functions of other libraries which the program can answer itself: a call of one of them comes to __wrap_NAME
                                             # there, and __real_NAME is the function


# The old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4. Records of the network and of the kernel
# count on it. For another processor nobody needs the option.
EIGHTS = ['-malign-double']
# For fixed_places: each variable gets a section of its own, by whose name the linker finds it, and gcc does not count on it to lie at a multiple of 32
FIXED_PLACES = {'clang': ['-fdata-sections'], 'gcc': ['-fdata-sections', '-malign-data=abi']}
# of native/console: native/system takes these files, too
FOR_BOTH = 'registers.cpp', 'registers_on_linux.cpp', 'registers_on_windows.cpp', 'registers_on_arm.cpp'
# functions of native/pc/system.h for which a test has some of its own: native/pc/tests/clock_of_a_test.cpp
CLOCK = ['system_time', 'system_date', 'system_sleep', 'system_call_each_millisecond']
# With these options the compiler describes all types in a program for layouts.py, also a class of which only somebody else has the methods
DESCRIPTION = {'clang': ['-g', '-fstandalone-debug'], 'gcc': ['-g', '-femit-class-debug-always']}
# The word tells the console of a library that it is the build with 32 bits that never runs: only layouts.py reads it
DESCRIBED = '-Dk_only_described'
# why a library is not built for Windows
C_NAMES = 'it has functions of the C library, and Windows has these itself, with the same names'
LIBRARIES = {
    # zlib is made for a `long` of any size, and its types have to be the same for whoever calls it
    'zlib': Library(['one_call.cpp', *(f'orig/{name}.c' for name in ('deflate', 'inflate', 'trees', 'zutil', 'adler32', 'infblock', 'inftrees', 'infcodes',
                                                                     'infutil', 'inffast'))], options=['-Dk_long_as_it_is']),
    'xnet': Library(['*.cpp'], ['*.c'], EIGHTS, header='method_pointers.h', whole_addresses=True, method_pointers=True),
    # of the C library what needs no table: strings, sorting, and a product that is divided. All public names begin with crt_, see
    # native/libcmt/include/crt_names.h
    'libcmt': Library(['characters.cpp', 'strings.cpp', 'wide_strings.cpp', 'sort.cpp'], ['strings.c', 'strstr.c', 'strchr.c', 'compare_ascii.c', 'mul_div.c'],
                      ['-fdata-sections'], header='crt_names.h', not_on_windows=C_NAMES),
    # files, waiting, memory, time and settings: what the game calls instead of Windows. The files that are not here need names of drives and folders
    'xapilib': Library([name + '.cpp' for name in ('disk', 'errors', 'file_io', 'file_names', 'heap_blocks', 'heap_create', 'heap_segments', 'kernel_objects',
                                                   'memory', 'physical_memory', 'power_down', 'sections', 'settings', 'signatures', 'text',
                                                   'threads', 'time')],
                       options=EIGHTS, header='base_names.h', needs=['libcmt'], only_32_bits=True, whole_addresses=True, fixed_places=True, on_system=True,
                       not_on_windows=C_NAMES),
    # the heap that the game makes for its network code
    'other': Library(['heap*.cpp'], options=EIGHTS, header='base_names.h', needs=['xapilib'], only_32_bits=True, whole_addresses=True, fixed_places=True,
                     on_system=True, not_on_windows=C_NAMES),
    # of the online library what unpacks a download; the rest needs tables of the executable
    'xonline': Library(['lzx.cpp', 'lzx_start.cpp'], options=EIGHTS, header='method_pointers.h', needs=['xnet'], whole_addresses=True, method_pointers=True),
    # signature files for content, and the state of the network cable
    'xonlines': Library(['*.cpp'], options=EIGHTS, header='base_names.h', needs=['xapilib'], only_32_bits=True, whole_addresses=True, fixed_places=True,
                        on_system=True, not_on_windows=C_NAMES),
    # what runs before the game, but only what calculates: constants, angles, masks and tables
    'initializers': Library(['header_constants.cpp', 'field_of_view.cpp', 'game_constants.cpp', 'behavior_masks.cpp', 'game_tables.cpp'], options=EIGHTS,
                            header='sections.h', whole_addresses=True, fixed_places=True, on_system=True, whole=True,
                            not_on_windows='it calls htons as a function of C, and that of Windows has another form'),
    # the voice engine around the codecs, which carries voices between headsets and the network
    'voice': Library([name + '.cpp' for name in ('voice_engine', 'voice_modes', 'voice_codecs', 'voice_memory', 'chat_mode', 'mail_mode', 'local_talker',
                                                 'remote_talker', 'microphone_input', 'packet_queue', 'queue_start', 'codec_stack')],
                     folder='xvoice', options=EIGHTS, whole_addresses=True, fixed_places=True, on_system=True, whole=True,
                     not_on_windows='a method gets its object in a register there, and the console of the tests does not know that',
                     not_on_arm32='there two numbers stand in front of the elements of an array, not one, so each element lies elsewhere than on the console'),
    # the console's kernel on the PC's own system, with the end of a cable: docs/NATIVE_PC.md. Its program is native/pc/example
    'pc': Library(options=[*EIGHTS, '-D_FILE_OFFSET_BITS=64'], header='method_pointers.h', needs=['xapilib', 'xnet'], whole_addresses=True,
                  method_pointers=True, console=['pc/example/*.cpp'], own_alone=True,
                  shared=['console/deferred_calls.cpp', 'console/interrupts.cpp', 'console/memory.cpp', 'xnet/console/ciphers.cpp',
                          'xnet/console/cable_driver.cpp', 'xnet/console/online_client.cpp']),
    # that kernel under the runs of native/system: native/pc/tests/steps.cpp says which functions it answers itself
    'pc_steps': Library(options=EIGHTS, header='base_names.h', needs=['pc', 'other', 'xonlines'], only_32_bits=True,
                        console=['pc/tests/*.cpp', *(f'system/console/{name}.cpp' for name in ('main', 'memory', 'system_on_linux', 'system_on_windows')),
                                 *(f'console/{name}' for name in FOR_BOTH), 'xapilib/console/base_functions.cpp', 'xonlines/console/online_functions.cpp'],
                        asked=[*CLOCK, '_Z13own_variablesv', '_Z10kernel_logPKcz']),
    # and with a program that says in words what comes of its steps, for each processor: native/pc/tests/runs/runs.h
    'pc_runs': Library(options=EIGHTS, header='method_pointers.h', needs=['other', 'xonlines', 'pc'], whole_addresses=True,
                       method_pointers=True, console=['pc/tests/runs/*.cpp', 'pc/tests/clock_of_a_test.cpp', 'pc/example/talk.cpp'],
                       asked=[*CLOCK, 'system_cable_open', 'system_cable_send', 'system_cable_take', 'XcRC4Key_36d1ee'],
                       not_on_windows='there pc_steps compares the same functions, and more of them'),
}


def with_needs(library):
    """The library and all that it needs, those that are needed first."""
    found = []
    for needed in LIBRARIES[library].needs:
        found += [part for part in with_needs(needed) if part not in found]
    return [*found, library]


def folders(library):
    """The folders of native/ for a library: that for all, those of the libraries which it needs, and its own."""
    return [HERE, *(os.path.join(HERE, part) for part in with_needs(library))]


# ---- the copies of the sources

def pieces(path):
    """The C that stands for assembly in one source: (function or macro, number of the piece) -> its lines. Number 0 stands for the whole body of a
    function, for a macro, and for one line of the source. The form of these files is explained in native/instead/README.md."""
    found, key = {}, None
    if os.path.exists(path):
        for line in open(path, encoding='utf-8').read().split('\n'):
            head = re.fullmatch(r'//== (?:#define (\w+)|(in front|in struct \w+)|line: (.+)|([\w:]+)(?:, (?:piece (\d+)|(all of it)))?)', line)
            if head:
                whole = head[1] or head[2] or head[3]
                key = (whole, 0) if whole else (head[4], 0 if head[6] else int(head[5] or 1))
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
        if (line, 0) in instead:
            at = put((line, 0), at + 1)
            continue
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
        record = f'in {without_comment(line).rstrip()}'
        if (record, 0) in instead:                    # more members in front of the first one
            out.extend([line, '{'])
            at = put((record, 0), at + 2)
            continue
        # a function in one line
        short = re.match(r'([^\s/#].*?\b(\w+)\([^{}]*\)\s*)\{.*\}$', without_comment(line).rstrip())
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
            called = re.search(r'([\w:~]+)\s*\(', re.sub(r'__declspec\([^()]*\)', '', ' '.join(without_comment(l) for l in lines[head:at])))
            function, number = called[1] if called else None, 0
            in_c = function in elsewhere or f'crt_{function}' in elsewhere           # those of the C library have this prefix there
            if in_c and (function, 0) not in instead and any(l.startswith(('// @asm', '//@asm')) for l in lines[max(0, head - 3):at]):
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


# The head of a function, or of a method outside of its class, that has a body and can be called from other files
FUNCTION = re.compile(r'^(?!static|inline|__forceinline|typedef|extern|struct|class)(?=(?:\w[\w *&]*[ *&])?(?:\w+::)?(?:\w+|operator=)\([^;\n]*$)', re.M)
# A pointer to a method: what the method returns, its class, the name (none in a cast), and the parameters
METHOD_POINTER = re.compile(r'\b((?:const )?\w+(?: \*)?)\s*\((\w+)::\*(\w*)\)\(([^()]*)\)')


def write_if_new(path, text):
    """Leaves a file alone that has this text already, so that nothing is compiled again because of it."""
    if not os.path.exists(path) or open(path, encoding='utf-8').read() != text:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as f:
            f.write(text)


def with_fault(text, name, fault):
    """A source with the fault, see build."""
    if text.count(fault[1]) != 1:
        raise RuntimeError(f'{name} has the text "{fault[1]}" {text.count(fault[1])} times')
    return text.replace(fault[1], fault[2])


def in_todays_words(text):
    """A source with numbers of 64 bits as compilers of today take them. The old one writes them as 5i64, which becomes 5LL. A `long long` becomes __int64,
    because port.h gives `long` another meaning where it has 64 bits, and `unsigned __int64` a word that gcc knows as well."""
    text = re.sub(r'\b(0x[0-9a-fA-F]+|\d+)i64\b', r'\1LL', text)
    return re.sub(r'\blong long\b', '__int64', text).replace('unsigned __int64', 'unsigned_int64')


def prepare(library, copies, fault=None):
    """Copies the headers and the sources of a library to the folder `copies`, with C in place of their assembly, and with the headers of `folders` in place of
    those with the same names. If several sources include one, its functions stand in several objects: `inline` lets the linker take any of them, and `used`
    has each object keep them for other files. In files that the library does not use the assembly may stay: nobody compiles them. fault: see build."""
    wanted, headers, elsewhere = {os.path.relpath(p, ROOT) for p in paths(library)}, {}, set()
    for path in paths(library):
        if not os.path.relpath(path, ROOT).startswith('src'):               # the functions that it has
            elsewhere.update(re.findall(r'^(?!static\b)[A-Za-z_][\w ]*?[ *]+(\w+)\([^;{]*?\)\s*\n\{', open(path, encoding='utf-8').read(), re.M))
    for folder in folders(library):
        for path in glob.glob(os.path.join(folder, 'include', '**', '*.h'), recursive=True):
            headers[os.path.relpath(path, folder)] = path
    files, source = dict(headers), f'src/{LIBRARIES[library].folder or library}/'
    for top in ('include', *sorted({'src/' + p.split(os.sep)[1] for p in wanted if p.startswith('src')})):
        for path in glob.glob(os.path.join(ROOT, top, '**', '*.*'), recursive=True):
            if path.endswith(('.c', '.cpp', '.h', '.def')):
                files.setdefault(os.path.relpath(path, ROOT), path)
    included = [name for path in paths(library) for name in re.findall(r'^#include "(\w+\.cpp)"', open(path, encoding='utf-8', errors='replace').read(), re.M)]
    for name, path in files.items():
        text, instead = open(path, encoding='utf-8', errors='replace').read(), {}
        if name.startswith('include') and name not in headers:
            for folder in folders(library):
                instead.update(pieces(os.path.join(folder, 'instead', name)))
        elif name.startswith(source):
            owners = (library, LIBRARIES[library].folder) if name in wanted else (library,)
            places = [os.path.join(HERE, owner, 'instead', os.path.relpath(name, source)) for owner in owners]
            instead = pieces(next(filter(os.path.exists, places), ''))
        if instead or name in wanted:
            text = replaced(text, instead, name, elsewhere)
        text = in_todays_words(text)
        if LIBRARIES[library].method_pointers and name not in headers:
            text = METHOD_POINTER.sub(lambda m: f's_method_pointer<{m[2]}, {m[1]}({m[4]})> {m[3]}'.rstrip(), text)
        if included.count(os.path.basename(name)) > 1:
            text = FUNCTION.sub('__attribute__((used, noinline)) inline ', text)
        if fault and name.startswith(source) and os.path.basename(name) == fault[0]:
            text = with_fault(text, name, [*map(in_todays_words, fault)])
        write_if_new(os.path.join(copies, name), text)


def system_of(processor):
    return 'windows' if processor.endswith('windows') else 'linux'


def for_system(files, system):
    """Without the files that are made for another system: NAME_on_linux.cpp and NAME_on_windows.cpp. With system=None none of either is left."""
    return [path for path in files if (re.search(r'_on_(linux|windows)\.', os.path.basename(path)) or [None, system])[1] == system]


def paths(library, system='linux'):
    """The files of a library that are compiled, in src/, in_c/ and native/."""
    found = []
    for folder, patterns in (('src', LIBRARIES[library].sources), ('in_c', LIBRARIES[library].in_c)):
        for pattern in patterns:
            files = sorted(glob.glob(os.path.join(ROOT, folder, LIBRARIES[library].folder or library, pattern)))
            if not files:
                sys.exit(f'{folder}/{library}/{pattern} is not there')
            found += [f for f in map(os.path.normpath, files) if f not in found]
    own = for_system(sorted(glob.glob(os.path.join(HERE, library, '*.c*'))), system) + [os.path.join(HERE, path) for path in LIBRARIES[library].shared]
    return found + [path for path in own if os.path.splitext(os.path.basename(path))[0] != 'program']


def consoles(library):
    """The folders with the parts of the made-up console around a library and with the programs that run on it, or none if it has a program of its own."""
    if program_of(library):
        return []
    if LIBRARIES[library].console:
        return [*dict.fromkeys(os.path.join(HERE, os.path.dirname(pattern)) for pattern in LIBRARIES[library].console), os.path.join(HERE, library, 'programs')]
    own = [folder for folder in (os.path.join(folder, 'console') for folder in folders(library)[1:]) if os.path.isdir(folder)]
    own += [folder for folder in [os.path.join(HERE, library, 'programs')] if os.path.isdir(folder)]
    return [os.path.join(HERE, 'console'), *([os.path.join(HERE, 'system', 'console')] if LIBRARIES[library].on_system else []), *own]


def console_of(library, system='linux'):
    """The files of the made-up console around a library. Of two with one name the own one counts, not that of the library which is needed."""
    if LIBRARIES[library].console:
        patterns = [*LIBRARIES[library].console, f'{library}/programs/*.cpp']
        return for_system([path for pattern in patterns for path in sorted(glob.glob(os.path.join(HERE, pattern)))], system)
    files = {os.path.basename(path): path for folder in consoles(library) for path in sorted(glob.glob(os.path.join(folder, '*.c*')))}
    left_out = os.path.join(HERE, 'console') if LIBRARIES[library].on_system else ''
    return for_system([path for name, path in files.items() if name in FOR_BOTH or os.path.dirname(path) != left_out], system)


def program_of(library):
    """The file of the program that tries a library out, in a list, or none if a console with its programs does that."""
    return glob.glob(os.path.join(HERE, library, 'program.c*'))


# ---- where the variables lie

def addresses_of_variables():
    """The variables of the original by name, from config/globals.csv."""
    with open(os.path.join(ROOT, 'config', 'globals.csv'), encoding='utf-8') as f:
        return {row.split(',')[1]: int(row.split(',')[0], 16) for row in f.read().split('\n')[1:] if row}


LEADING = {'linux': '', 'windows': '_'}                       # what stands in front of each name of C for the linker


# With fixed_places the code of the program lies behind the variables, at an address that data hardly ever looks like: the test takes such numbers for
# functions. On Windows, where a program is one piece, room has to be left in front of the memory of the console: the system puts its own things there. The
# emulator of an ARM with 32 bits keeps all addresses between the first and the last byte of a program for it, so there it lies in front of that memory, too
CODE = {'linux': 0xa5d00000, 'windows': 0x10a5000, 'arm32': 0x10a5000}
FIRST_PAGE = {'arm32': 0x200000}                             # of the program, where the usual one is one of the console


def fixed_addresses(library, archives, processor, path):
    """The options for the linker with which with fixed_places all variables that the original has, too, lie at the same addresses. archives: of the libraries
    whose variables these are, built for Linux. path: where a script for the linker can lie."""
    if not LIBRARIES[library].fixed_places:
        return []
    system = system_of(processor)
    places(library, archives, system, path)
    at = [f'-Wl,-T,{path}', f'-Wl,-Ttext={CODE.get(processor, CODE[system]):#x}']
    at += [f'-Wl,--image-base={FIRST_PAGE[processor]:#x}'] if processor in FIRST_PAGE else []
    return at + (['-Wl,--disable-dynamicbase'] if system == 'windows' else [])


def others_variables(library, archives, path):
    """The option for the linker with which the variables of other libraries and of the game are there that these archives use, where they cannot have the
    addresses of the original. Each gets as much room as there is up to the next one, at most so much as native_side.py reads. One that holds addresses needs
    more, and the test has to know its type: such a one is defined in the console of the library."""
    known, only_used, defined = addresses_of_variables(), set(), set()
    for line in subprocess.run(['nm', *archives], capture_output=True, text=True, check=True).stdout.split('\n'):
        found = re.fullmatch(r'[0-9a-f ]* (\w) (\w+)', line)
        if found and found[2] in known:
            (only_used if found[1] == 'U' else defined).add(found[2])
    after = dict(zip(sorted(known.values()), sorted(known.values())[1:]))
    lines = [f'\t\tPROVIDE({name} = .); . += {min(after.get(known[name], known[name] + 4) - known[name], 0x4000):#x};' for name in sorted(only_used - defined)]
    if not lines:
        return []
    write_if_new(path, '\n'.join(['SECTIONS', '{', '\t.of_others (NOLOAD) : ALIGN(16)', '\t{', *lines, '\t}', '}', 'INSERT AFTER .bss;', '']))
    return [f'-Wl,-T,{path}']


def places(library, archives, system, path):
    """Writes a script for the linker that puts the variables of these archives at the addresses which they have in the original, so that a pointer to one is
    the same number on both sides. Variables of other libraries and of the game, which these archives only use, are said to be there, too. Only for the
    program of the tests: no library counts on it."""
    known = addresses_of_variables()
    found, only_used, member = {}, set(), ''
    for line in subprocess.run(['nm', '--format=sysv', *archives], capture_output=True, text=True, check=True).stdout.split('\n'):
        member = re.sub(r'^Symbols from .*\[(.*)\.\w+\.o\]:$', r'\1', line) if line.startswith('Symbols from') else member
        columns = [column.strip() for column in line.split('|')]
        if len(columns) == 7 and columns[2] == 'U' and columns[0] in known:
            only_used.add(columns[0])
        if len(columns) == 7 and columns[3] == 'OBJECT':
            name = re.sub(r'^_ZL\d+|^_ZZ.*E\d+(?=\D)', '', columns[0])     # one that only its file sees, or only a function
            if name in known:
                # Two files can have sections with one name; and if two have the variable, the linker takes the first one. An object is called FILE.MARK.o, see
                # compile_one. For Windows the mark is another one, and the sections .bss.g_device and .rodata.g_device are .bss$g_device and .rdata$g_device
                section = columns[6] if system == 'linux' else re.sub(r'^\.(data\.rel\.ro|data\.rel|rodata|data|bss)\.', '.*[.$]', columns[6])
                found.setdefault(known[name], (int(columns[4], 16), f'*:{member}.*({section})'))
    lines, first, end = ['SECTIONS', '{'], None, 0
    for address, (size, place) in sorted(found.items()):
        if address & ~0xfff > end and (first is None or system == 'linux'):          # pages without variables come before it: a new section of the program
            lines += ['\t}'] if first is not None else []
            first = address & ~0xfff
            lines += [f'\t.variables_{first:x} {first:#x} : SUBALIGN(1)', '\t{']
        lines.append(f'\t\t. = ABSOLUTE({address:#x}); KEEP({place})')      # without ABSOLUTE lld and the linker of GNU count from different places
        end = address + size + 0xfff & ~0xfff
    lines += ['\t}'] if found else []
    if system == 'windows':                                              # sections follow each other there: this one has no contents
        lines.append(f'\t.up_to_the_code {end:#x} (NOLOAD) : {{ . = {CODE[system] - end:#x}; }}')
    lines += ['}', 'INSERT BEFORE .text;']
    write_if_new(path, '\n'.join([*lines, *(f'PROVIDE({LEADING[system]}{name} = {known[name]:#x});' for name in sorted(only_used)), '']))


# ---- the compiler

def compiler_name(compiler):
    """CLANG and GCC in the environment can name others, such as clang-19."""
    return os.environ.get(compiler.upper(), compiler)


def static(processor, options=()):
    """The option for a program that needs no libraries. With 64 bits it is one that the system puts above the first 4 gigabytes, with its memory: there
    an address that a source keeps in 32 bits does not work by chance. The checks of the compilers (sanitizers) need the libraries of the system. All functions
    of these are looked up at the start: later it could be in the middle of an access to a chip."""
    if any(option.startswith('-fsanitize') for option in options):
        return ['-Wl,-z,now']
    if system_of(processor) == 'windows':
        return ['-static', '-Wl,--large-address-aware']                        # the console has memory above 2 gigabytes
    return ['-static-pie' if processor.endswith('64') else '-static']


# What the programs need besides the C library: `delete` on Linux; on Windows the clock (clock_gettime, nanosleep), and for native/pc sockets, pauses and noise
LIBRARIES_OF = {'linux': ['-lstdc++'], 'windows': ['-lwinpthread', '-lws2_32', '-lwinmm', '-ladvapi32']}


def not_made_for(library, processor):
    """Why a library cannot be built for a processor, on whatever computer; or an empty string."""
    if LIBRARIES[library].only_32_bits and not processor.startswith('x86-32'):
        why = ('its test needs 32 bits; docs/NATIVE_64_BITS.md says how it runs with 64' if LIBRARIES[library].whole_addresses
               else 'it keeps addresses in numbers of 32 bits')
        return f'{library} is only for an x86 with 32 bits: {why}'
    if processor == 'arm32' and LIBRARIES[library].not_on_arm32:
        return f'{library} is not built for an ARM with 32 bits: {LIBRARIES[library].not_on_arm32}'
    if system_of(processor) == 'windows' and LIBRARIES[library].not_on_windows:
        return f'{library} is not built for Windows: {LIBRARIES[library].not_on_windows}'
    return ''


def missing(processor, compiler, library=None):
    """Why nothing can be built for a processor, or run on this computer; or an empty string."""
    if library and not_made_for(library, processor):
        return not_made_for(library, processor)
    with TRIED:                                   # several libraries may ask at the same time
        return try_compiler(processor, compiler)


TRIED = threading.Lock()


def build_to_compare_with(library, pool=None):
    """The build for x86 with 32 bits: by clang, or by gcc where there is no clang. Returns what `build` returns."""
    return build(library, compiler='gcc' if missing('x86-32', 'clang') else 'clang', pool=pool)


def suffix(processor):
    """What the name of a program ends with."""
    return '.exe' if system_of(processor) == 'windows' else ''


@functools.lru_cache
def try_compiler(processor, compiler):
    """Builds and runs a small program. Returns what is missing for it."""
    clang, gcc, runner = PROCESSORS[processor]
    options = clang if compiler == 'clang' else gcc
    if options is None:
        return f'{compiler} is not used for {processor}'
    for tool in (compiler_name(compiler), *(word for word in runner if not word.startswith('-'))):
        if not shutil.which(tool):
            return f'{tool} is not installed'
    if system_of(processor) == 'windows' and not shutil.which('i686-w64-mingw32-ld'):
        return 'MinGW, which has the headers, the libraries and the linker for Windows with 32 bits, is not installed'
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        source, program = os.path.join(folder, 'trial.cpp'), os.path.join(folder, 'trial' + suffix(processor))
        with open(source, 'w') as f:
            f.write('#include <math.h>\n#include <stdio.h>\nint main() { return puts("yes") < 0 || sqrt(4.0) != 2.0; }\n')
        for command in ([compiler_name(compiler), *options, *static(processor), source, '-lm', '-o', program],
                        [*runner, program]):
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                said = (done.stderr.strip().splitlines() or ['it ends with an error'])[0]
                return f'{compiler} cannot build or run a program for {processor} here: {said}'
    return ''


def make(command, path, what):
    """Runs a command that makes the file `path`, which gets a name of its own first: so nobody sees it unfinished."""
    own = f'{path}.{os.getpid()}.{threading.get_ident()}'
    done = subprocess.run([part.replace(path, own) for part in command], capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(f'{what}:\n{(done.stderr or done.stdout).strip()[:3000]}')
    os.replace(own, path)


def is_newer(path, parts):
    """Whether a file is there and none of those that it is made of is newer."""
    return os.path.exists(path) and all(os.path.getmtime(part) <= os.path.getmtime(path) for part in parts)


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


PREPARED = {}                                          # folder with copies that this process has made -> the fault in them: so it makes each only once


def build(library, processor='x86-32', compiler='clang', options=(), fault=None, pool=None, own_files=()):
    """Builds a library and its programs. Returns the path of the one that the tests run. `fault`: (name of a source, a text in it, what is put there instead),
    to see whether the tests find it; the result is then in a folder of its own. A source of a library that this one needs is named as in src/, such as
    xnet/channels.cpp, or in native/, such as pc/files.cpp or console/memory.cpp. `pool` runs the compilers; without one it makes its own. own_files: see
    --own at the top."""
    if pool is None:
        with concurrent.futures.ThreadPoolExecutor(COMPILERS) as own:
            return build(library, processor, compiler, options, fault, own, own_files)
    top = os.path.join(OUT, '-'.join([f'{processor}-{compiler}', *(re.sub(r'\W+', '_', option).strip('_') for option in options)]) + '-own' * bool(own_files))
    copies, system = os.path.join(OUT, 'sources'), system_of(processor)
    if fault:
        top = os.path.join(OUT, f'fault_in_{library}')
        copies = os.path.join(top, 'sources')
        where, name = os.path.split(fault[0])
        faults = {where or library: (name, *fault[1:])}
    parts = {}

    def start(path, part, is_program=False):
        source, own, beside = path, os.path.join(copies, part), []
        if os.path.relpath(path, ROOT).startswith('src' + os.sep):
            source = os.path.join(own, os.path.relpath(path, ROOT))
        elif fault and os.path.relpath(path, HERE) == fault[0]:         # a file of native/
            source, beside = os.path.join(own, os.path.basename(path)), ['-iquote', os.path.dirname(path)]
            write_if_new(source, with_fault(open(path, encoding='utf-8').read(), part, fault))
        command = command_for(path, part, os.path.join(own, 'include'), processor, compiler, [*options, *beside], is_program)
        return pool.submit(compile_one, source, command, top, f' with {compiler} for {processor}')
    for part in with_needs(library):
        folder, wanted = os.path.join(copies, part), faults.get(part) if fault else None
        if PREPARED.get(folder, 'nothing') != wanted:
            prepare(part, folder, wanted)
            PREPARED[folder] = wanted
        parts[part] = [start(path, part) for path in paths(part, system)]
    left = {os.path.basename(path): os.path.abspath(path) for path in own_files}
    alone = own_files and LIBRARIES[library].own_alone
    around = [start(left.pop(os.path.basename(path), path), library, True) for path in [*program_of(library), *([] if alone else console_of(library, system))]]
    around += [start(path, library, True) for path in [*left.values(), *for_system([os.path.join(HERE, 'tests', 'program_on_windows.c')], system)]]
    parts = {part: objects for part, objects in reversed(parts.items()) if objects}
    archives = {part: os.path.join(top, f'lib{part}.a') for part in parts}
    for part, archive in archives.items():
        objects = [p.result() for p in parts[part]]
        make([shutil.which('llvm-ar') or 'ar', 'rcs', archive, *objects], archive, os.path.basename(archive))
    fixed = [archive for part, archive in archives.items() if LIBRARIES[part].fixed_places or '-fdata-sections' in LIBRARIES[part].options]
    if LIBRARIES[library].fixed_places and system == 'windows':            # its archives do not say how long a variable is; those for Linux do
        there = os.path.dirname(build(library, 'x86-32', compiler, options, pool=pool, own_files=own_files))
        fixed = [os.path.join(there, os.path.basename(archive)) for archive in fixed]
    is_described = LIBRARIES[library].on_system and processor.endswith('64')
    if is_described:
        at = others_variables(library, fixed, os.path.join(top, f'places-{library}.ld'))
    else:
        at = fixed_addresses(library, fixed, processor, os.path.join(top, f'places-{library}.ld'))
    linked = [word for part, archive in archives.items()
              for word in (['-Wl,--whole-archive', archive, '-Wl,--no-whole-archive'] if LIBRARIES[part].whole else [archive])]
    linked = ['-Wl,--start-group', *linked, '-Wl,--end-group']          # the kernel of native/pc calls the libraries, and they call it
    if is_described or not LIBRARIES[library].fixed_places:              # else the script above has the lists of the libraries, too
        lists = [os.path.join(HERE, part, 'lists.ld') for part in with_needs(library)]
        at += [f'-Wl,-T,{path}' for path in lists if os.path.exists(path)]
    unused = '-Wl,--no-gc-sections' if LIBRARIES[library].whole else '-Wl,--gc-sections'      # whether functions that nobody calls stay
    program = os.path.join(top, library + suffix(processor))
    make([compiler_name(compiler), *PROCESSORS[processor][compiler != 'clang'], *options, *static(processor, options), unused, *at,
          *(f'-Wl,--wrap={asked}' for asked in LIBRARIES[library].asked), *(p.result() for p in around), *linked, '-lm', *LIBRARIES_OF[system],
          '-o', program], program, f'{library} with {compiler} for {processor} does not link')
    if is_described and not is_newer(program + '.layouts', [layouts.__file__, *(p.result() for p in around + sum(parts.values(), []))]):
        if options:                     # they change no record, but without optimization the compiler describes no function that is only called
            shutil.copy2(build(library, processor, compiler, pool=pool, own_files=own_files) + '.layouts', program + '.layouts')
        else:
            as_on_the_console = build(library, 'x86-32', compiler, [*DESCRIPTION[compiler], DESCRIBED], pool=pool)
            layouts.write(program, as_on_the_console, program + '.layouts', addresses_of_variables())
    return program


def command_for(path, library, include, processor, compiler, options, is_program):
    """The compiler with all of its options for one file. include: the copies of the headers."""
    command = [compiler_name(compiler), *PROCESSORS[processor][compiler != 'clang'], *OPTIONS, *MORE_OPTIONS[compiler], *LANGUAGE[os.path.splitext(path)[1]]]
    if not os.path.relpath(path, ROOT).startswith('in_c'):
        header = LIBRARIES[library].header
        command += [*([] if is_program else WITH_53_BITS[compiler]), '-I', include, '-I', os.path.join(HERE, 'tests'), '-include', os.path.join(HERE, 'port.h')]
        if header and (path.endswith('.cpp') if LIBRARIES[library].method_pointers else not is_program):         # that one is C++
            command += ['-include', os.path.join(include, header)]
        beside = consoles(library) if is_program else dict.fromkeys(os.path.join(HERE, os.path.dirname(name)) for name in LIBRARIES[library].shared)
        command += [word for folder in beside for word in ('-I', folder)]
    if LIBRARIES[library].fixed_places:
        command += FIXED_PLACES[compiler]
    if LIBRARIES[library].on_system and processor.endswith('64'):
        command += DESCRIPTION[compiler]
    if LIBRARIES[library].whole_addresses and processor.endswith('64') and compiler == 'clang':
        command = [word for word in command if word != '-w'] + REFUSE_SHORT_ADDRESSES
    own = [option for option in LIBRARIES[library].options if processor == 'x86-32' or option not in EIGHTS]          # Windows does so by itself
    return [*command, *own, *options]


def main(arguments):
    processor, compiler, options, own_files, wanted = 'x86-32', 'clang', [], [], []
    while arguments:
        word = arguments.pop(0)
        if word in ('--for', '--with') and arguments:
            value = arguments.pop(0)
            processor, compiler = (value, compiler) if word == '--for' else (processor, value)
        elif word.startswith('--option='):
            options.append(word.split('=', 1)[1])
        elif word.startswith('--own='):
            own_files.append(word.split('=', 1)[1])
        else:
            wanted.append(word)
    if not wanted or set(wanted) - set(LIBRARIES) or processor not in PROCESSORS or compiler not in ('clang', 'gcc'):
        sys.exit(__doc__)
    for path in own_files:
        if not os.path.isfile(path):
            sys.exit(f'{path} is not there')
    for library in wanted:
        reason = missing(processor, compiler, library)
        if reason:
            sys.exit(reason)
        try:
            program = build(library, processor, compiler, options, own_files=own_files)
        except RuntimeError as error:
            sys.exit(str(error))
        own = with_needs(library) if LIBRARIES[library].own_alone else [library]       # who writes a program for it links these, too
        for name in [f'lib{part}.a' for part in own if paths(part)] + [library + suffix(processor)]:
            print(os.path.relpath(os.path.join(os.path.dirname(program), name), ROOT))


if __name__ == '__main__':
    main(sys.argv[1:])
