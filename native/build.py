#!/usr/bin/env python3
"""Builds a library of src/ with a compiler of today, together with the program that tries it out.

  python native/build.py zlib                       with clang, for x86 with 32 bits
  python native/build.py zlib --with gcc            with gcc, only for x86: with 32 bits, or with 64 if --for says x86-64 or x86-64-windows
  python native/build.py zlib --for arm64           for another processor: x86-32, x86-64, arm32 or arm64
  python native/build.py zlib --for x86-64-windows  for Windows with 64 bits, or with x86-32-windows for one with 32: with clang and the headers and libraries
                                                    of MinGW
  python native/build.py zlib --option=-O0          one more option for the compiler; several are possible
  python native/build.py title --own=my/main.cpp    a file of yours in place of the one with the same name in the made-up console or among the programs,
                                                    or besides, if there is none; several are possible. The result has a folder of its own
  python native/build.py pc --own=my/hello.cpp      your program on the kernel of native/pc, in place of the whole example: docs/NATIVE_PC.md. A folder stands
                                                    for its .c and .cpp files, without those for another system: --own=native/pc/duet

The libraries: values, which reads what the others need from your executable; zlib; xnet, the network; xonline, the online service; d3d8, graphics; dsound,
sound; bink, films; wmadec, music; xvoice, the two codecs for voices, and voice, the engine around them; libcmt, the mathematics, printing and texts of the C
library, and crt, what of it needs the system: files, memory and threads; xapilib, what a game calls instead of Windows; xpp, gamepads and other devices of
USB; other, the heap for the network code of the game; xonlines, signature files; and initializers, constants that are calculated before the game starts.
Two are no libraries. title is a small program that uses four of them at the same time, see docs/NATIVE_TITLE.md. gamepads is xpp with a console for a program
that has gamepads of its own to offer, see docs/NATIVE_GAME.md. The result is in build/native/x86-32-clang, or as the processor and the compiler are called:
libzlib.a for your own program, and zlib, the program that the tests run. The printed paths can omit dependencies. Follow needs in LIBRARIES for those.

prepare adapts copies of src/ for the host compiler. C replaces assembly, with whole functions from in_c/ and smaller pieces from the folders named instead.
The compiler reads native/port.h first except for in_c/. A file whose name ends in _on_linux or _on_windows is only built for that system.
What only one library needs is in the folder with its name:

  program.c or .cpp                 the program that tries it out; more of it is in files whose names begin with program_
  console/                          a made-up console around the library, for one that needs more than memory and data: what a port replaces. The
                                    kernel is in native/console for whole programs, or in native/system where the test compares each step
  programs/                         in place of program.c: the programs that run on such a console, if there are many
  instead/                          C in place of its assembly. A library that has some sources of another one (`folder`) takes what that one has here, too
  include/                          headers in place of those of the console or of the old compiler, and those that it needs besides
  tests/                            what native/run_tests.py runs
  from_executable.c or .cpp         the list of what the library takes from your executable: values/values.h says how
  variables.c or .cpp               the other variables that no source defines: what begins empty, points to others or is calculated
  other .c and .cpp files           belong to the library, too: what no source gives that is built here
  alone/                            of libcmt: what `crt` gives otherwise, for a program without that (alone_files)
  lists.ld                          for your own program: tells the linker how to put the lists of the library together

docs/NATIVE.md says what a port has to give, and docs/NATIVE_TESTS.md what was compared."""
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

import assembly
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
# an unrounded number where the original reads the rounded one back from an array, and the third from loops with several numbers at once, which have 24
# bits. Not for in_c/, which stands for code that rounds each step, and not for programs and their consoles, whose made-up chips calculate the same
# whoever has built them.
WITH_53_BITS = {'clang': ['-ffp-eval-method=double'], 'gcc': ['-mfpmath=387', '-fno-tree-pre', '-fno-tree-vectorize']}
# In place of -w: the compiler refuses to cut an address to 32 bits, to make one of a number that long, and to hand a SHORT_POINTER to a function that takes
# any number of arguments, because that would read a whole address there
REFUSE_SHORT_ADDRESSES = ['-Wno-everything', '-Werror=pointer-to-int-cast', '-Werror=int-to-pointer-cast', '-Werror=class-varargs']
LANGUAGE = {'.c': ['-std=gnu99'], '.cpp': ['-std=gnu++11', '-Wno-narrowing', '-fno-exceptions', '-fno-rtti']}
X86_32 = ['-m32', '-msse2', '-mfpmath=sse']
# No lock for the static variables of a function: it would need the library of C++
WITHOUT_LOCKS = '-fno-threadsafe-statics'
# For Windows with 64 bits also no tables with which this system goes back through the stack after an exception, because they would keep each function in the
# program, also unused ones
WINDOWS_64 = [WITHOUT_LOCKS, '-fno-asynchronous-unwind-tables', '-fno-unwind-tables']
# processor -> options for clang, options for gcc (None: only clang builds for it here), the command in front of a program that runs it on another computer or
# system. Linux puts the libraries of Wine at another address each time, now and then where the console has its memory: setarch -R keeps it from that.
# The last option for an ARM with 32 bits: C++ has rules of its own there, by which the size of an element also stands in front of an array. With those of all
# other processors only the number of elements does, as on the console
PROCESSORS = {
    'x86-32': (X86_32, X86_32, []),
    'x86-64': (['-m64', '-fPIE'], ['-m64', '-fPIE'], []),
    'arm32': (['--target=arm-linux-gnueabihf', '-fuse-ld=lld', '-fc++-abi=itanium'], None, ['qemu-arm']),
    'arm64': (['--target=aarch64-linux-gnu', '-fuse-ld=lld', '-fPIE'], None, ['qemu-aarch64']),
    'x86-32-windows': (['--target=i686-w64-mingw32', '-msse2', '-mfpmath=sse', WITHOUT_LOCKS], None, ['setarch', '-R', 'wine']),
    'x86-64-windows': (['--target=x86_64-w64-mingw32', *WINDOWS_64], WINDOWS_64, ['setarch', '-R', 'wine'])}
# MinGW brings what clang needs for Windows: headers, libraries and the linker. How the names of its tools begin for each processor, and the package with it
MINGW = {'x86-32-windows': ('i686-w64-mingw32', 'gcc-mingw-w64-i686'), 'x86-64-windows': ('x86_64-w64-mingw32', 'g++-mingw-w64-x86-64')}
# tool -> the package of Debian and Ubuntu that has it
PACKAGES = {'clang': 'clang', 'gcc': 'gcc', 'lld-link': 'lld', 'nm': 'binutils', 'qemu-arm': 'qemu-user', 'qemu-aarch64': 'qemu-user', 'setarch': 'util-linux',
            'wine': 'wine', **{f'{begin}-gcc': package for begin, package in MINGW.values()}}
# processor -> the packages that a compiler needs besides, with the libraries of C and C++; 13 is the version of gcc
PARTS = {'x86-32': 'g++-multilib', 'x86-64': 'g++', 'arm32': 'lld and libstdc++-13-dev-armhf-cross', 'arm64': 'lld and libstdc++-13-dev-arm64-cross',
         **{processor: package for processor, (_, package) in MINGW.items()}}


@dataclasses.dataclass
class Library:
    """How one library is built."""
    sources: list = ()                       # files of src/NAME, as patterns
    in_c: list = ()                          # files of in_c/NAME that stand for assembly
    options: list = ()                       # more for the compiler
    folder: str = ''                         # another NAME for these files
    header: str = ''                         # is read after port.h in front of each source, but not of the program
    needs: list = ()                         # libraries whose folders of native/ and whose functions this one takes, too
    layout: list = ()                        # options for these libraries as well, because they have to agree on them: they are then built once more, see
                                             # archive_name
    only_32_bits: bool = False               # it is not built by itself with 64 bits, see not_made_for
    whole_addresses: bool = False            # it keeps addresses in 32 bits only with the words of include/short_addresses.h: with 64 the compiler refuses any
                                             # other place
    not_on: dict = dataclasses.field(default_factory=dict)            # processor -> why it is not built for it
    method_pointers: bool = False            # its pointers to methods become those of native/xnet/include
    waits: str = ''                          # what an empty loop does in each round. On the console such a loop waits for a chip, which goes on by itself
    whole: bool = False                      # all of its files are linked, also those that nobody names
    # the program that tries it out
    also: list = ()                          # names of more programs beside program.c
    programs: list = ()                      # libraries whose folders `programs` it takes, too
    shared: list = ()                        # more files of native/ that belong to the library, as patterns there: parts of consoles that it uses as they are
    console: list = ()                       # the files of its console, as patterns in native/, for one that is put together from parts of others
    on_system: bool = False                  # it runs on the console of native/system, and not on that of native/console
    fixed_places: bool = False               # its variables lie where they are in the original, see `places`. With 64 bits they are too long for that, and the
                                             # test asks the compiler how long they are: native/layouts.py
    more_places: dict = dataclasses.field(default_factory=dict)       # addresses of variables that config/globals.csv does not have
    symbols: dict = dataclasses.field(default_factory=dict)           # addresses at which its console itself puts a variable
    own_is_all: bool = False                 # the files of --own stand in place of its whole program, and not only of those with the same names
    asked: list = ()                         # functions of other libraries which the program can answer itself: a call of one of them comes to __wrap_NAME
                                             # there, and __real_NAME is the function


# The old compiler puts numbers of 64 bits at multiples of 8, these two on Linux with 32 bits at multiples of 4. Records of the network, of the sound
# library and of the graphics library count on it. For another processor nobody needs the option.
EIGHTS = ['-malign-double']
# For fixed_places: each variable gets a section of its own, by whose name the linker finds it. For an ARM clang does not put several into one with -O3, and gcc
# does not count on a variable to lie at a multiple of 32
FIXED_PLACES = {'clang': ['-fdata-sections', '-mno-global-merge'], 'gcc': ['-fdata-sections', '-malign-data=abi']}
# The sound chip shares all 64 MB of a console, and the last 16 of them are the kernel's pool: native/dsound/include/chip.h
CHIP_WITH_64_MB = ['-Dk_chip_memory_size=0x4000000', '-Dk_chip_pool=0x3000000']
# of native/console: native/system takes these files, too
FOR_BOTH = 'registers.cpp', 'registers_on_linux.cpp', 'registers_on_windows.cpp', 'registers_on_arm.cpp'
# functions of native/pc/system.h for which a test has some of its own: native/pc/tests/clock_of_a_test.cpp
CLOCK = ['system_time', 'system_date', 'system_sleep', 'system_call_each_millisecond']
# With these options the compiler describes all types in a program for layouts.py, also a class of which only somebody else has the methods
DESCRIBE_RECORDS = {'clang': ['-g', '-fstandalone-debug'], 'gcc': ['-g', '-femit-class-debug-always']}
# The word tells the console of a library that it is the build with 32 bits that never runs: only layouts.py reads it
ONLY_DESCRIBED = '-Dk_only_described'
# why some libraries are not built for Windows. As parts of native/pc all of them run there
C_NAMES = {'x86-32-windows': 'it has functions of the C library, and Windows has these itself, with the same names'}
LIBRARIES = {
    # what fills variables in from your executable. Each library with a list of them, from_executable.c, needs it, and so do the programs on the made-up
    # consoles. The option lets a program with 32 bits open a file of more than 2 gigabytes, such as the image of a disc, to say what is wrong with it
    'values': Library(options=['-D_FILE_OFFSET_BITS=64'], also=['executable_check']),
    # zlib is made for a `long` of any size, and its types have to be the same for whoever calls it
    'zlib': Library(['one_call.cpp', *(f'orig/{name}.c' for name in ('deflate', 'inflate', 'trees', 'zutil', 'adler32', 'infblock', 'inftrees', 'infcodes',
                                                                     'infutil', 'inffast'))], options=['-Dk_long_as_it_is']),
    'xnet': Library(['*.cpp'], ['*.c'], EIGHTS, header='method_pointers.h', needs=['values'], whole_addresses=True, method_pointers=True),
    # with the files for signatures, and with the sorting of the C library, because the order of equal entries shows. That has the name which it has in libcmt,
    # so that no other `qsort` takes its place, such as that of the system
    'xonline': Library(['*.cpp', '../xonlines/*.cpp', '../xapilib/signatures.cpp', '../xapilib/content.cpp', '../libcmt/sort.cpp'],
                       options=[*EIGHTS, '-Dqsort=crt_qsort'],
                       header='method_pointers.h', needs=['xnet'], whole_addresses=True, method_pointers=True, programs=['xnet'],
                       shared=['xonlines/variables.cpp']),
    # without sound_output.c, which plays through the sound library and is built with it. The other files that are not here are included by these. The
    # option lets other files call an inline function that is not static, as the old compiler does: the game calls such a one
    'bink': Library([name + '.c' for name in ('block_reader', 'clock', 'convert_all', 'fft', 'memory', 'memory_reserve', 'mmx', 'movie', 'movie_file',
                                              'picture_decoder', 'track_decoder', 'transform', 'worker')], ['*.c'], ['-fgnu89-inline'], needs=['values'],
                    whole_addresses=True),
    # two functions of the decoder stand in the sound library; native/wmadec/rest.c takes in_c/wmadec/output_fast.c in
    'wmadec': Library(['*.c', 'audio_file.cpp', '../dsound/audio_decoder.c'], ['transform.c'], needs=['values']),
    'xvoice': Library(['chat_*.c', 'speech_*.c', 'speech_memory.cpp', '../libcmt/row_product.cpp'], ['*.c'], needs=['values']),
    # with the driver of the chip
    'd3d8': Library(['*.cpp'], ['math.c'], EIGHTS, header='graphics_words.h', needs=['values'], whole_addresses=True, on_system=True, fixed_places=True,
                    # those that the game uses, too: the linker knows them by the names that include/d3d8_lib.h says
                    more_places={f'data_{address:x}': address for address in (0x404dd0, 0x404fe0, 0x407488, 0x407490, 0x407498, 0x407738, 0x408648)}),
    # the mathematics, and the printing and reading of numbers and texts. All public names begin with crt_, see native/libcmt/include/crt_names.h
    'libcmt': Library([name + '.cpp' for name in ('print', 'print_format', 'print_format_wide', 'scan_format', 'integers_from_text', 'float_to_text',
                                                  'text_to_float', 'float_80_bits', 'characters', 'character_classes', 'stream_data', 'float_control',
                                                  'math', 'math_errors', 'strings', 'wide_strings', 'sort')],
                      ['math_*.c', 'strings.c', 'strstr.c', 'strchr.c', 'compare_ascii.c', 'mul_div.c'], ['-fdata-sections'], header='crt_names.h',
                      needs=['values']),
    # with the sound output of bink
    'dsound': Library(['*.cpp', '../libcmt/audio_flags.cpp', '../bink/sound_output.c'], options=[*EIGHTS, WITHOUT_LOCKS],
                      whole_addresses=True, needs=['bink'], also=['tune', 'in_a_program', 'chip_alone'], waits='chip_wait();'),
    # files, threads, memory, time, saved games: what the game calls instead of Windows
    'xapilib': Library(['*.cpp'], options=EIGHTS, header='base_names.h', needs=['libcmt'], only_32_bits=True, whole_addresses=True, fixed_places=True,
                       on_system=True, not_on=C_NAMES),
    # and the part of the C library that needs it: files and streams, the heap, locks, the data of a thread, the start and the end. The last three files are
    # in libcmt as well, but ask the host for memory there
    'crt': Library([name + '.cpp' for name in ('heap', 'file_handles', 'files', 'streams', 'stream_position', 'locks', 'thread_data', 'program_end', 'time',
                                               'random_numbers', 'code_pages', 'stream_data', 'print_format', 'print_format_wide')],
                   folder='libcmt', options=EIGHTS, header='crt_system_names.h', needs=['xapilib'], only_32_bits=True, whole_addresses=True,
                   fixed_places=True, on_system=True, not_on=C_NAMES),
    # the heap that the game makes for its network code, and three small files: what is left of the physics library's code, and one object of the heap library
    'other': Library(['heap*.cpp', 'havok_default_filter.cpp', 'forwarding.cpp', '../initializers/library_objects.cpp'], options=EIGHTS, header='heap_names.h',
                     needs=['xapilib'], only_32_bits=True, whole_addresses=True, fixed_places=True, on_system=True, not_on=C_NAMES),
    # signature files for content, and the state of the network cable
    'xonlines': Library(['*.cpp'], options=EIGHTS, header='base_names.h', needs=['xapilib'], only_32_bits=True, whole_addresses=True, fixed_places=True,
                        on_system=True, not_on=C_NAMES),
    # what runs before the game, but only what calculates: constants, angles, masks and tables
    'initializers': Library(['header_constants.cpp', 'field_of_view.cpp', 'game_constants.cpp', 'behavior_masks.cpp', 'game_tables.cpp'], options=EIGHTS,
                            header='sections.h', needs=['values'], whole_addresses=True, fixed_places=True, on_system=True, whole=True,
                            not_on={'x86-32-windows': 'it calls htons as a function of C, and that of Windows has another form'}),
    # USB with gamepads, memory units and headsets. native/xpp/variables.cpp has its drivers, and native/xpp/lists.ld puts the list of them together
    'xpp': Library(['*.cpp'], options=EIGHTS, header='sections.h', needs=['values'], whole_addresses=True, fixed_places=True, on_system=True, whole=True,
                   asked=['usb_allocate_at_start']),       # see usb_functions.cpp
    # USB inside a program that has gamepads of its own to offer: a port. Its console has the USB controller in C, and no test looks at its steps
    'gamepads': Library(options=EIGHTS, header='sections.h', needs=['xpp'], layout=['-Dk_for_a_program'], whole_addresses=True,
                        console=['console/*.cpp', 'gamepads/console/*.cpp', 'xpp/chip/*.c']),
    # the voice engine around the codecs, which carries voices between headsets and the network
    'voice': Library([name + '.cpp' for name in ('voice_engine', 'voice_modes', 'voice_codecs', 'voice_memory', 'chat_mode', 'mail_mode', 'local_talker',
                                                 'remote_talker', 'microphone_input', 'packet_queue', 'queue_start', 'codec_stack',
                                                 'chat_codec_entries')],
                     folder='xvoice', options=EIGHTS, header='sections.h', needs=['xvoice', 'xpp'], whole_addresses=True, fixed_places=True, on_system=True,
                     whole=True, not_on={'x86-32-windows': 'there a method gets its object in a register, and the made-up headset looks for it on the stack'},
                     asked=['chat_encoder_open', 'chat_encoder_close', 'chat_decoder_open', 'chat_decoder_close', 'chat_codec_encode_16khz',
                            'chat_codec_decode', 'chat_codec_make_voice_effect', 'speech_encoder_create', 'speech_encoder_set_up', 'speech_encoder_encode',
                            'speech_encoder_flush', 'speech_encoder_delete', 'speech_decoder_create', 'speech_decoder_init', 'speech_decoder_begin_flush',
                            'speech_decoder_decode', 'speech_decoder_get_samples', 'speech_decoder_delete']),
    # the console's kernel on the PC's own system, with the sound chip and the end of a cable: docs/NATIVE_PC.md. Its program is native/pc/example
    'pc': Library(options=[*EIGHTS, '-D_FILE_OFFSET_BITS=64'], header='method_pointers.h', needs=['crt', 'dsound', 'xnet'], layout=CHIP_WITH_64_MB,
                  whole_addresses=True, method_pointers=True, console=['pc/example/*.cpp'], own_is_all=True,
                  shared=['console/deferred_calls.cpp', 'console/interrupts.cpp', 'console/memory.cpp', 'console/texts.cpp',
                          'console/texts_on_linux.cpp', 'dsound/console/chip.c', 'dsound/console/mixer.c', 'xnet/console/ciphers.cpp',
                          'xnet/console/cable_driver.cpp', 'xnet/console/online_client.cpp']),
    # that kernel under the runs of native/system: native/pc/tests/steps.cpp says which functions it answers itself
    'pc_steps': Library(options=EIGHTS, header='base_names.h', needs=['pc', 'other', 'xonlines'], layout=CHIP_WITH_64_MB, only_32_bits=True,
                        console=['pc/tests/*.cpp', *(f'system/console/{name}.cpp' for name in ('main', 'memory', 'system_on_linux', 'system_on_windows')),
                                 *(f'console/{name}' for name in FOR_BOTH), 'xapilib/console/base_functions.cpp', 'crt/console/crt_functions.cpp',
                                 'xonlines/console/online_functions.cpp'],
                        asked=[*CLOCK, '_Z13own_variablesv', '_Z10kernel_logPKcz']),
    # and with a program that says in words what comes of its steps, for each processor: native/pc/tests/runs/runs.h
    'pc_runs': Library(options=EIGHTS, header='method_pointers.h', needs=['other', 'xonlines', 'pc'], layout=CHIP_WITH_64_MB, whole_addresses=True,
                       method_pointers=True, console=['pc/tests/runs/*.cpp', 'pc/tests/clock_of_a_test.cpp', 'pc/example/talk.cpp'],
                       asked=[*CLOCK, 'system_cable_open', 'system_cable_send', 'system_cable_take', 'XcRC4Key_36d1ee'],
                       not_on={'x86-32-windows': 'there pc_steps compares the same functions, and more of them'}),
    # no library, but a small made-up title that uses four of them at the same time. Its console has the kernel, the network, the disk and the sound chip of
    # theirs, and the graphics chip; its layout says how much memory it has, and that the sound chip shares it. The record of the sound chip begins with that
    # memory, and so lies where the graphics library expects it: with 32 bits at the address in `symbols`, with 64 at that in the layout
    'title': Library(options=EIGHTS, header='method_pointers.h', needs=['xonline', 'dsound', 'd3d8'],
                     layout=[*CHIP_WITH_64_MB, '-Dk_chip_has_a_place=0x200092340000'], whole_addresses=True, method_pointers=True,
                     console=['console/*.cpp', *(f'xnet/console/{name}.cpp' for name in ('main', 'notes', 'kept_memory', 'system', 'ciphers', 'cable_driver')),
                              'xonline/console/*.cpp', 'dsound/console/chip.c', 'dsound/console/mixer.c', 'd3d8/chip/*.c', 'title/console/*.c*'],
                     symbols={'g_chip': 0x80000000}),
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


def files_at(*pattern, **options):
    """The files that a pattern names, but not the scratch copies that a tool or its user has put beside a source: docs/GUIDE.md, tools/layout.py."""
    return sorted(path for path in glob.glob(os.path.join(*pattern), **options) if not os.path.basename(path).startswith(('w_', 'zz_')))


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
        for path in files_at(ROOT, top, '**', '*.*', recursive=True):
            if path.endswith(('.c', '.cpp', '.h', '.def')):
                files.setdefault(os.path.relpath(path, ROOT), path)
    included = [name for path in paths(library) for name in re.findall(r'^#include "(\w+\.cpp)"', open(path, encoding='utf-8', errors='replace').read(), re.M)]
    for name, path in files.items():
        text, instead = open(path, encoding='utf-8', errors='replace').read(), {}
        if name.startswith('include') and name not in headers:
            for folder in folders(library):
                instead.update(assembly.pieces(os.path.join(folder, 'instead', name)))
        elif name.startswith(source):
            owners = (library, LIBRARIES[library].folder) if name in wanted else (library,)
            places = [os.path.join(HERE, owner, 'instead', os.path.relpath(name, source)) for owner in owners]
            instead = assembly.pieces(next(filter(os.path.exists, places), ''))
        if instead or name in wanted:
            text = assembly.replaced(text, instead, name, elsewhere)
        text = in_todays_words(text)
        if LIBRARIES[library].method_pointers and name not in headers:
            text = METHOD_POINTER.sub(lambda m: f's_method_pointer<{m[2]}, {m[1]}({m[4]})> {m[3]}'.rstrip(), text)
        if included.count(os.path.basename(name)) > 1:
            text = FUNCTION.sub('__attribute__((used, noinline)) inline ', text)
        if LIBRARIES[library].waits and name.startswith(source):
            text = re.sub(r'(\bwhile \(.*\)) \{\}', rf'\1 {LIBRARIES[library].waits}', text)
        if fault and name.startswith(source) and os.path.basename(name) == fault[0]:
            text = with_fault(text, name, [*map(in_todays_words, fault)])
        write_if_new(os.path.join(copies, name), text)


def system_of(processor):
    return 'windows' if processor.endswith('windows') else 'linux'


def has_64_bits(processor):
    """Whether its addresses have 64 bits, and not 32. The name of a build, such as arm64-clang, will do as well."""
    return '64' in processor


def is_described(library, processor):
    """Whether the compiler describes the records of a library, so that the test knows where their members lie (layouts.py). A library on native/system needs
    that with 64 bits, where its records are longer than in the original."""
    return LIBRARIES[library].on_system and has_64_bits(processor)


def for_system(files, system):
    """Without the files that are made for another system: NAME_on_linux.cpp and NAME_on_windows.cpp. With system=None none of either is left."""
    return [path for path in files if (re.search(r'_on_(linux|windows)\.', os.path.basename(path)) or [None, system])[1] == system]


def sources_of(own, system):
    """What --own=NAME stands for: the file, or of a folder the sources that are not made for another system."""
    if not os.path.isdir(own):
        return [own]
    return for_system(sorted(path for path in glob.glob(os.path.join(own, '*')) if os.path.splitext(path)[1] in LANGUAGE), system)


def paths(library, system='linux'):
    """The files of a library that are compiled, in src/, in_c/ and native/."""
    found = []
    for folder, patterns in (('src', LIBRARIES[library].sources), ('in_c', LIBRARIES[library].in_c)):
        for pattern in patterns:
            files = files_at(ROOT, folder, LIBRARIES[library].folder or library, pattern)
            if not files:
                sys.exit(f'{folder}/{library}/{pattern} is not there')
            found += [f for f in map(os.path.normpath, files) if f not in found]
    own = for_system(sorted(glob.glob(os.path.join(HERE, library, '*.c*'))) + [os.path.join(HERE, path) for path in LIBRARIES[library].shared], system)
    return found + [path for path in own if os.path.splitext(os.path.basename(path))[0] not in ('program', *LIBRARIES[library].also)
                    and not os.path.basename(path).startswith('program_')]


ALONE = 'liblibcmt_alone.a'                            # stands behind all other archives, so the linker takes from it only what none of these has


def alone_files(library):
    """The files of native/libcmt/alone, which go into the archive ALONE: for a library that takes libcmt and not crt, which has the same functions."""
    needed = with_needs(library)
    return sorted(glob.glob(os.path.join(HERE, 'libcmt', 'alone', '*.cpp'))) if 'libcmt' in needed and 'crt' not in needed else []


def consoles(library):
    """The folders with the parts of the made-up console around a library and with the programs that run on it, or none if it needs no console."""
    if LIBRARIES[library].console:
        return [*dict.fromkeys(os.path.join(HERE, os.path.dirname(pattern)) for pattern in LIBRARIES[library].console), os.path.join(HERE, library, 'programs')]
    own = [folder for folder in (os.path.join(folder, 'console') for folder in folders(library)[1:]) if os.path.isdir(folder)]
    own += [folder for folder in (os.path.join(HERE, part, 'programs') for part in [*LIBRARIES[library].programs, library]) if os.path.isdir(folder)]
    shared = [os.path.join(HERE, 'console'), *([os.path.join(HERE, 'system', 'console')] if LIBRARIES[library].on_system else [])]
    return [*shared, *own] if own else []


def console_of(library, system='linux'):
    """The files of the made-up console around a library. Of two with one name the own one counts, not that of the library which is needed."""
    if LIBRARIES[library].console:
        patterns = [*LIBRARIES[library].console, f'{library}/programs/*.cpp']
        return for_system([path for pattern in patterns for path in sorted(glob.glob(os.path.join(HERE, pattern)))], system)
    files = {os.path.basename(path): path for folder in consoles(library) for path in sorted(glob.glob(os.path.join(folder, '*.c*')))}
    left_out = os.path.join(HERE, 'console') if LIBRARIES[library].on_system else ''
    return for_system([path for name, path in files.items() if name in FOR_BOTH or os.path.dirname(path) != left_out], system)


def programs_of(library):
    """The programs that try a library out: name -> its own file, or none if it is made of the console alone. The first one is that of the tests."""
    found = {name: glob.glob(os.path.join(HERE, library, name + '.c*')) for name in ('program', *LIBRARIES[library].also)}
    found['program'] += sorted(glob.glob(os.path.join(HERE, library, 'program_*.c*')))
    return {library if name == 'program' else name: files for name, files in found.items()}


# ---- where the variables lie

def addresses_of_variables(library):
    """The variables of the original by name, from config/globals.csv, and those that only this library names."""
    with open(os.path.join(ROOT, 'config', 'globals.csv'), encoding='utf-8') as f:
        found = {row.split(',')[1]: int(row.split(',')[0], 16) for row in f.read().split('\n')[1:] if row}
    return {**found, **LIBRARIES[library].more_places}


LEADING = {'linux': '', 'windows': '_'}                       # what stands in front of each name of C for the linker, with 32 bits


# With fixed_places the code of the program lies behind the variables, at an address that data hardly ever looks like: the test takes such numbers for
# functions. On Windows, where a program is one piece, room has to be left in front of the memory of the console: the system puts its own things there. The
# emulator of an ARM with 32 bits keeps all addresses between the first and the last byte of a program for it, so there it lies in front of that memory, too
CODE = {'linux': 0xa5d00000, 'windows': 0x10a5000, 'arm32': 0x10a5000}
FIRST_PAGE = {'arm32': 0x200000}                             # of the program, where the usual one is one of the console


def fixed_addresses(library, archives, processor, path):
    """The options for the linker with which some variables lie at certain addresses: those in `symbols`, and with fixed_places all that the original has, too.
    archives: of the libraries whose variables these are, built for Linux. path: where a script for the linker can lie. With 64 bits no variable of `symbols`
    can lie so far away."""
    system = system_of(processor)
    at = [f'-Wl,--defsym={LEADING[system]}{name}={address:#x}' for name, address in LIBRARIES[library].symbols.items() if not has_64_bits(processor)]
    if LIBRARIES[library].fixed_places:
        places(library, archives, system, path)
        at += [f'-Wl,-T,{path}', f'-Wl,-Ttext={CODE.get(processor, CODE[system]):#x}']
        at += [f'-Wl,--image-base={FIRST_PAGE[processor]:#x}'] if processor in FIRST_PAGE else []
    return at + (['-Wl,--disable-dynamicbase'] if at and system == 'windows' else [])


def others_variables(library, archives, path):
    """The option for the linker with which the variables of other libraries and of the game are there that these archives use, where they cannot have the
    addresses of the original. Each gets twice the room that it has there, which goes up to the next one, or is as much as native_side.py reads: a record of
    addresses is twice as long here. Of one that holds addresses the test has to know the type: if the library does not tell, the variable is defined in its
    console."""
    known, only_used, defined = addresses_of_variables(library), set(), set()
    for line in subprocess.run(['nm', *archives], capture_output=True, text=True, check=True).stdout.split('\n'):
        found = re.fullmatch(r'[0-9a-f ]* (\w) (\w+)', line)
        if found and found[2] in known:
            (only_used if found[1] == 'U' else defined).add(found[2])
    after = dict(zip(sorted(known.values()), sorted(known.values())[1:]))
    lines = [f'\t\t. = ALIGN(8); PROVIDE({name} = .); . += {2 * min(after.get(known[name], known[name] + 4) - known[name], 0x4000):#x};'
             for name in sorted(only_used - defined)]
    if not lines:
        return []
    write_if_new(path, '\n'.join(['SECTIONS', '{', '\t.of_others (NOLOAD) : ALIGN(16)', '\t{', *lines, '\t}', '}', 'INSERT AFTER .bss;', '']))
    return [f'-Wl,-T,{path}']


def places(library, archives, system, path):
    """Writes a script for the linker that puts the variables of these archives at the addresses which they have in the original, so that a pointer to one is
    the same number on both sides. Variables of other libraries and of the game, which these archives only use, are said to be there, too. Only for the
    program of the tests: no library counts on it."""
    known = addresses_of_variables(library)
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
                section = columns[6]
                if system == 'windows':          # clang has two more bytes in front of a name that LINKED_AS gives
                    own = re.sub(r'^\.(data\.rel\.ro|data\.rel|rodata|data|bss)\.', '', section)
                    section = f'.*[.$]{own} .*[.$]?_{own}' if own != section else own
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

def compiler_name(compiler, processor=''):
    """CLANG and GCC in the environment can name others, such as clang-19. The gcc for Windows is that of MinGW."""
    if compiler == 'gcc' and processor in MINGW:
        return MINGW[processor][0] + '-gcc'
    return os.environ.get(compiler.upper(), compiler)


def static(processor, options=()):
    """The option for a program that needs no libraries. With 64 bits it is one that the system puts above the first 4 gigabytes, with its memory: there
    an address that a source keeps in 32 bits does not work by chance. The checks of the compilers (sanitizers) need the libraries of the system. All functions
    of these are looked up at the start: later it could be in the middle of an access to a chip."""
    if any(option.startswith('-fsanitize') for option in options):
        # With 32 bits many variables lie at the addresses of the original, so the program stays where it is built for. The last option: clang would offer all
        # functions to the libraries of the system, and so keep those that nobody calls. They want others that are not there
        return ['-pie' if has_64_bits(processor) else '-no-pie', '-Wl,-z,now', '-Wl,--no-export-dynamic']
    if system_of(processor) == 'windows':
        # With 32 bits: the console has memory above 2 gigabytes. With 64: a function such as Sleep has the same name for the linker whether a console has it or
        # Windows, and the console, which comes first, is meant. The few files that call that of Windows ask for it by a name of its own, __imp_Sleep
        return ['-static', '-Wl,--allow-multiple-definition' if has_64_bits(processor) else '-Wl,--large-address-aware']
    return ['-static-pie' if has_64_bits(processor) else '-static']


# What the programs need besides the C library: `delete` on Linux; on Windows the clock (clock_gettime, nanosleep), and for native/pc sockets, pauses and noise
LIBRARIES_OF = {'linux': ['-lstdc++'], 'windows': ['-lwinpthread', '-lws2_32', '-lwinmm', '-ladvapi32']}


def not_made_for(library, processor):
    """Why a library cannot be built for a processor, on whatever computer; or an empty string."""
    if LIBRARIES[library].only_32_bits and not processor.startswith('x86-32'):
        why = ('its test needs 32 bits; docs/NATIVE_64_BITS.md says how it runs with 64' if LIBRARIES[library].whole_addresses
               else 'it keeps addresses in numbers of 32 bits')
        return f'{library} is only for an x86 with 32 bits: {why}'
    if processor in LIBRARIES[library].not_on:
        return f'{library} is not built for {processor}: {LIBRARIES[library].not_on[processor]}'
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


def not_installed(tool):
    """The sentence for a tool that is not there, with the package that has it."""
    return f'{tool} is not installed' + (f' (on Debian or Ubuntu the package {PACKAGES[tool]})' if tool in PACKAGES else '')


@functools.lru_cache
def try_compiler(processor, compiler, run=True):
    """Return the reason a trial fails, or an empty string. For record layouts, only compile and link."""
    clang, gcc, runner = PROCESSORS[processor]
    options = clang if compiler == 'clang' else gcc
    if options is None:
        return f'{compiler} is not used for {processor}'
    for tool in (compiler_name(compiler, processor), 'nm', *(word for word in runner if run and not word.startswith('-'))):
        if not shutil.which(tool):
            return not_installed(tool)
    if processor in MINGW and not shutil.which(MINGW[processor][0] + '-ld'):
        return (f'MinGW, which has the headers, the libraries and the linker for Windows with {64 if has_64_bits(processor) else 32} bits, is not installed'
                f' (on Debian or Ubuntu the package {MINGW[processor][1]})')
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        source, program = os.path.join(folder, 'trial.cpp'), os.path.join(folder, 'trial' + suffix(processor))
        with open(source, 'w') as f:
            f.write('#include <math.h>\n#include <stdio.h>\nint main() { return puts("yes") < 0 || sqrt(4.0) != 2.0; }\n')
        compile_and_link = [compiler_name(compiler, processor), *options, *static(processor), source,
                            '-lm', *LIBRARIES_OF[system_of(processor)], '-o', program]
        hint = f' (on Debian or Ubuntu the build needs {PARTS[processor]})'
        trials = [(compile_and_link, 'compiling or linking failed', hint)]
        if run:
            trials.append(([*runner, program], 'linked but execution failed', ''))
        for command, stage, advice in trials:
            problem = f'{compiler} trial for {processor}: {stage}'
            try:
                done = subprocess.run(command, capture_output=True, text=True)
            except OSError as error:
                return f'{problem}: {error}{advice}'
            if done.returncode:
                status = f'signal {-done.returncode}' if done.returncode < 0 else f'exit status {done.returncode}'
                lines = done.stderr.strip().splitlines() or ['no diagnostic on standard error']
                said = next((line for line in lines if 'error' in line), lines[0])          # the lines in front only say which file was read from where
                return f'{problem} ({status}): {said}{advice}'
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


def parts_of(made):
    """The files that an object of compile_one was made of: the source and its headers."""
    with open(made[:-2] + '.d') as f:
        return re.sub(r'\\\n', ' ', f.read()).split(': ', 1)[1].split()


def compile_one(path, command, folder, what=''):
    """Compiles one file, unless its object is newer than all that it was made of and was made with the same command. Returns the object."""
    mark = hashlib.sha1(' '.join([*command, path]).encode()).hexdigest()[:12]
    base = os.path.join(folder, 'objects', f'{os.path.basename(path)}.{mark}')
    if os.path.exists(base + '.o') and os.path.exists(base + '.d'):
        made = os.path.getmtime(base + '.o')
        if all(os.path.exists(p) and os.path.getmtime(p) <= made for p in parts_of(base + '.o')):
            return base + '.o'
    os.makedirs(os.path.dirname(base), exist_ok=True)
    make([*command, '-MMD', '-MF', base + '.d', '-c', path, '-o', base + '.o'], base + '.o', f'{os.path.relpath(path, ROOT)} does not go through{what}')
    return base + '.o'


def pack(archive, objects):
    """Puts objects into an archive. They come as Futures of compile_one."""
    make([shutil.which('llvm-ar') or 'ar', 'rcs', archive, *(p.result() for p in objects)], archive, os.path.basename(archive))


def archive_name(part, library):
    """The file for a library, `part`, that is built for another one or for itself. With the layout of a title it is not the one that others use."""
    return f'lib{part}_for_{library}.a' if LIBRARIES[library].layout else f'lib{part}.a'


PREPARED = {}                                          # folder with copies that this process has made -> the fault in them: so it makes each only once


def how_to_compile(path, part, library, copies, processor, compiler, options=(), is_program=False):
    """The source that is compiled for a file of `part`, a library that `library` needs or is itself, and the command for that. copies: the folder with the copies
    of all sources."""
    source, own = path, os.path.join(copies, part)
    if os.path.relpath(path, ROOT).startswith('src' + os.sep):
        source = os.path.join(own, os.path.relpath(path, ROOT))
    return source, command_for(path, part, os.path.join(own, 'include'), processor, compiler, [*LIBRARIES[library].layout, *options], is_program)


def compile_all(library, processor, compiler, options, fault, pool, own_files, top):
    """Starts the compilers for a library, for all that it needs, and for its programs. The parameters are those of `build`; top: the folder for the results.
    Returns the objects, each as a result of the pool that is still to come: library -> those of it, a library in front of those that it needs; those of
    alone_files; program -> those of its own files; and those around each program, which are the console and the files of --own that have no counterpart."""
    copies, system, faults, parts = os.path.join(top if fault else OUT, 'sources'), system_of(processor), {}, {}
    if fault:
        where, name = os.path.split(fault[0])
        faults = {where or library: (name, *fault[1:])}

    def start(path, part, is_program=False):
        source, command = how_to_compile(path, part, library, copies, processor, compiler, options, is_program)
        if fault and os.path.relpath(path, HERE) == fault[0]:           # a file of native/
            source, command = os.path.join(copies, part, os.path.basename(path)), [*command, '-iquote', os.path.dirname(path)]
            write_if_new(source, with_fault(open(path, encoding='utf-8').read(), part, fault))
        return pool.submit(compile_one, source, command, top, f' with {compiler} for {processor}')
    for part in with_needs(library):
        folder, wanted = os.path.join(copies, part), faults.get(part)
        if PREPARED.get(folder, 'nothing') != wanted:
            prepare(part, folder, wanted)
            PREPARED[folder] = wanted
        parts[part] = [start(path, part) for path in paths(part, system)]
    left = {os.path.basename(path): os.path.abspath(path) for path in own_files}
    programs = {name: [start(left.pop(os.path.basename(path), path), library, True) for path in files] for name, files in programs_of(library).items()}
    around = [] if own_files and LIBRARIES[library].own_is_all else console_of(library, system)
    around = [start(left.pop(os.path.basename(path), path), library, True) for path in around]
    around += [start(path, library, True) for path in [*left.values(), *for_system([os.path.join(HERE, 'tests', 'program_on_windows.c')], system)]]
    alone = [start(path, 'libcmt') for path in alone_files(library)]
    return {part: objects for part, objects in reversed(parts.items()) if objects}, alone, programs, around


def scripts_for_the_linker(library, processor, archives, top, build_for_linux):
    """The options for the linker that say where variables lie, and that put the lists of the libraries together. archives: library -> its archive.
    build_for_linux: builds the same for an x86 with 32 bits on Linux and returns the path of the program."""
    fixed = [archive for part, archive in archives.items() if LIBRARIES[part].fixed_places or '-fdata-sections' in LIBRARIES[part].options]
    if LIBRARIES[library].fixed_places and system_of(processor) == 'windows' and not is_described(library, processor):
        there = os.path.dirname(build_for_linux())                       # archives for Windows do not say how long a variable is; those for Linux do
        fixed = [os.path.join(there, os.path.basename(archive)) for archive in fixed]
    path = os.path.join(top, f'places-{library}.ld')
    at = others_variables(library, fixed, path) if is_described(library, processor) else fixed_addresses(library, fixed, processor, path)
    if LIBRARIES[library].fixed_places and not is_described(library, processor):       # then the script for the variables has the lists, too
        return at
    lists = [os.path.join(HERE, part, 'lists.ld') for part in with_needs(library)]
    return at + [f'-Wl,-T,{path}' for path in lists if os.path.exists(path)]


def link(library, processor, compiler, options, program, objects, archives, alone, at):
    """Links a program. objects: its own ones and those of the console; archives: library -> its archive; alone: the path of ALONE, or an empty string; at:
    what scripts_for_the_linker gives."""
    linked = [word for part, archive in archives.items()
              for word in (['-Wl,--whole-archive', archive, '-Wl,--no-whole-archive'] if LIBRARIES[part].whole else [archive])]
    linked = ['-Wl,--start-group', *linked, '-Wl,--end-group']          # the kernel of native/pc calls the libraries, and they call it
    linked += [alone] if alone else []
    unused = '-Wl,--no-gc-sections' if LIBRARIES[library].whole else '-Wl,--gc-sections'      # whether functions that nobody calls stay
    asked = [f'-Wl,--wrap={name}' for part in with_needs(library) for name in LIBRARIES[part].asked]
    make([compiler_name(compiler, processor), *PROCESSORS[processor][compiler != 'clang'], *options, *static(processor, options), unused, *at, *asked,
          *objects, *linked, '-lm', *LIBRARIES_OF[system_of(processor)], '-o', program], program,
         f'{os.path.basename(program)} with {compiler} for {processor} does not link')


def build(library, processor='x86-32', compiler='clang', options=(), fault=None, pool=None, own_files=()):
    """Builds a library and its programs. Returns the path of the one that the tests run. `fault`: (name of a source, a text in it, what is put there instead),
    to see whether the tests find it; the result is then in a folder of its own. A source of a library that this one needs is named as in src/, such as
    xnet/channels.cpp, or in native/, such as pc/files.cpp or console/memory.cpp. `pool` runs the compilers; without one it makes its own. own_files: see
    --own at the top."""
    if pool is None:
        with concurrent.futures.ThreadPoolExecutor(COMPILERS) as own:
            return build(library, processor, compiler, options, fault, own, own_files)
    top = os.path.join(OUT, '-'.join([f'{processor}-{compiler}', *(re.sub(r'\W+', '_', option).strip('_') for option in options)]) + '-own' * bool(own_files))
    if fault:
        top = os.path.join(OUT, f'fault_in_{library}')
    # the archives
    parts, alone, programs, around = compile_all(library, processor, compiler, options, fault, pool, own_files, top)
    archives = {part: os.path.join(top, archive_name(part, library)) for part in parts}
    for part, archive in archives.items():
        pack(archive, parts[part])
    path_of_alone = os.path.join(top, ALONE) if alone else ''
    if alone:
        pack(path_of_alone, alone)
    # the programs
    at = scripts_for_the_linker(library, processor, archives, top, lambda: build(library, 'x86-32', compiler, options, pool=pool, own_files=own_files))
    if system_of(processor) == 'windows' and has_64_bits(processor):
        at.append('-Wl,--wrap=main')                                     # see native/tests/program_on_windows.c
        # in a copy with a fault Windows puts what it can below 4 gigabytes: there an address that was cut works by chance, unless the program sees to it
        at += ['-Wl,--disable-high-entropy-va'] if fault else []
    for name, own in programs.items():
        program, objects = os.path.join(top, name + suffix(processor)), [p.result() for p in own + around]
        link(library, processor, compiler, options, program, objects, archives, path_of_alone, at)
        made_of = [layouts.__file__, *objects, *(p.result() for p in sum(parts.values(), []))]
        if is_described(library, processor) and not is_newer(program + '.layouts', made_of):
            if options:                 # they change no record, but without optimization the compiler describes no function that is only called
                shutil.copy2(build(library, processor, compiler, pool=pool, own_files=own_files) + '.layouts', program + '.layouts')
                continue
            # layouts.write reads the console's record layouts from this 32-bit program. It never runs the program.
            as_on_the_console = build(library, 'x86-32', compiler, [*DESCRIBE_RECORDS[compiler], ONLY_DESCRIBED], pool=pool)
            layouts.write(program, as_on_the_console, program + '.layouts', addresses_of_variables(library))
    return os.path.join(top, library + suffix(processor))


def command_for(path, library, include, processor, compiler, options, is_program):
    """The compiler with all of its options for one file. include: the copies of the headers."""
    command = [compiler_name(compiler, processor), *PROCESSORS[processor][compiler != 'clang'], *OPTIONS, *MORE_OPTIONS[compiler],
               *LANGUAGE[os.path.splitext(path)[1]]]
    if not os.path.relpath(path, ROOT).startswith('in_c'):
        header = LIBRARIES[library].header
        command += [*([] if is_program else WITH_53_BITS[compiler]), '-I', include, '-I', os.path.join(HERE, 'values'), '-I', os.path.join(HERE, 'tests'),
                    '-include', os.path.join(HERE, 'port.h')]
        if header and (path.endswith('.cpp') if LIBRARIES[library].method_pointers else not is_program):         # that one is C++
            command += ['-include', os.path.join(include, header)]
        beside = consoles(library) if is_program else dict.fromkeys(os.path.join(HERE, os.path.dirname(name)) for name in LIBRARIES[library].shared)
        command += [word for folder in beside for word in ('-I', folder)]
    if LIBRARIES[library].fixed_places:
        command += FIXED_PLACES[compiler]
    if is_described(library, processor):
        command += DESCRIBE_RECORDS[compiler]
    if LIBRARIES[library].whole_addresses and has_64_bits(processor) and compiler == 'clang':
        command = [word for word in command if word != '-w'] + REFUSE_SHORT_ADDRESSES
    own = [option for option in LIBRARIES[library].options if processor == 'x86-32' or option not in EIGHTS]          # Windows does so by itself
    return [*command, *own, *options]


def wrong_word(wanted, processor, compiler):
    """A sentence on the first word that names nothing, with those that do; or an empty string."""
    for kind, words, known in (('library', wanted, LIBRARIES), ('processor', [processor], PROCESSORS), ('compiler', [compiler], ('clang', 'gcc'))):
        for word in words:
            if word not in known:
                return f'There is no {kind} {word}. These are there: {", ".join(known)}.'
    return ''


def main(arguments):
    if '--help' in arguments:
        return print(__doc__)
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
    if not wanted or wrong_word(wanted, processor, compiler):
        sys.exit(wrong_word(wanted, processor, compiler) or __doc__)
    sources = {own: sources_of(own, system_of(processor)) for own in own_files}
    for own, files in sources.items():
        if not os.path.exists(own) or not files:
            sys.exit(f'{own} ' + ('has no .c or .cpp file for this system' if os.path.exists(own) else 'is not there'))
    own_files = [path for files in sources.values() for path in files]
    for library in wanted:
        reason = missing(processor, compiler, library)
        if reason:
            sys.exit(reason)
        try:
            program = build(library, processor, compiler, options, own_files=own_files)
        except RuntimeError as error:
            sys.exit(str(error))
        own = with_needs(library) if LIBRARIES[library].layout else [library]
        archives = [archive_name(part, library) for part in own if paths(part)] + [ALONE] * bool(alone_files(library))
        for name in archives + [name + suffix(processor) for name in programs_of(library)]:
            print(os.path.relpath(os.path.join(os.path.dirname(program), name), ROOT))


if __name__ == '__main__':
    main(sys.argv[1:])
