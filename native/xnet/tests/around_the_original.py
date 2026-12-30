"""Builds the console of native/xnet/console a second time, around the original library: with the calling conventions of the old compiler, so that it can
call the original and be called by it. The result is a file of Windows that only original_console.py loads, into the memory of its emulator."""
import concurrent.futures
import os
import re
import subprocess

import build

PLACE = 0x10000000                              # where that console lies in memory, far behind the original
OPTIONS = ['--target=i686-pc-windows-msvc', '-fms-extensions', '-std=c++14', '-fno-rtti', '-fno-threadsafe-statics', '-O2', '-fno-builtin',
           '-fno-strict-aliasing', '-w', '-nostdinc', '-Xclang', '-fno-wchar', '-isystem', os.path.join(build.ROOT, 'docs', 'second_compiler'),
           '-I', os.path.join(build.ROOT, 'include'), '-I', os.path.join(build.HERE, 'xnet', 'include'),
           '-include', os.path.join(build.HERE, 'xnet', 'console', 'for_the_original.h')]


def bare_name(symbol):
    """The name of a function in the source, from the one that the old compiler makes of it: _recv@16, @KfLowerIrql@4, ?run@s_driver@@UAEXPAX@Z."""
    if symbol.startswith('?'):
        return symbol[1:].split('@')[0]
    return re.sub(r'@\d+$', '', symbol[1:])


def find_address(symbol, addresses):
    """Where the function or variable of the original with this name is, or None. Two libraries can have methods with one name, in different classes."""
    method = re.match(r'\?(\w+)@(\w+)@@', symbol)
    return (method and addresses.get(f'{method[2]}::{method[1]}')) or addresses.get(bare_name(symbol))


def build_console(addresses, library):
    """Builds the console of a library. addresses: where the functions of the original are, by name. Returns the path of the program and the addresses of
    the names in it."""
    folder = os.path.join(build.OUT, f'original-{library}')
    clang = build.compiler_name('clang')
    command = [clang, *OPTIONS, *(word for own in build.folders(library) for word in ('-I', os.path.join(own, 'console')))]
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as pool:
        objects = list(pool.map(lambda path: build.compile_one(path, command, folder), build.program_of(library)))
    asked, defined = set(), set()
    for line in subprocess.run(['nm', *objects], capture_output=True, text=True, check=True).stdout.split('\n'):
        words = line.split()
        if len(words) == 2 and words[0] == 'U':
            asked.add(words[1])
        elif len(words) == 3:
            defined.add(words[2])
    missing = sorted(asked - defined)
    unknown = [symbol for symbol in missing if find_address(symbol, addresses) is None]
    if unknown:
        raise RuntimeError('the console asks for what the original does not have: ' + ', '.join(unknown))
    # an object that only says where the functions of the original are
    source, places = os.path.join(folder, 'places.s'), os.path.join(folder, 'places.o')
    with open(source, 'w') as f:
        for symbol in missing:
            f.write(f'.globl "{symbol}"\n"{symbol}" = {find_address(symbol, addresses):#x}\n')
    build.make([clang, '--target=i686-pc-windows-msvc', '-c', source, '-o', places], places, 'the addresses of the original')
    program, names = os.path.join(folder, 'console.exe'), os.path.join(folder, 'console.map')
    build.make(['lld-link', '/nodefaultlib', '/entry:begin_answer', '/subsystem:native', '/fixed', f'/base:{PLACE:#x}', '/safeseh:no', f'/map:{names}',
                f'/out:{program}', *objects, places], program, 'the console around the original does not link')
    where = {}
    for symbol, address in re.findall(r'^ [0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]+)', open(names).read(), re.M):
        where[symbol] = int(address, 16)
    return program, where
