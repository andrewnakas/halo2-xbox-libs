"""From the checkout root run python3 docs/examples/run.py and one of the names below."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

if not Path('native/build.py').is_file():
    sys.exit('Run this command from the checkout root.')
here = Path(__file__).resolve().parent
sys.path[:0] = ['native', 'native/tests', 'native/xnet/tests', 'native/values/tests', 'native/xonline/tests']
import build

# Keep these builds separate from the reader's other --own programs.
build.OUT = os.path.join(build.OUT, 'examples')
build.COMPILERS = 2


def file_program():
    archive = Path(build.build('zlib', 'x86-64')).with_name('libzlib.a')
    program = archive.with_name('file')
    subprocess.run([build.compiler_name('clang'), '-m64', '-I', 'native/zlib',
                    here / 'file.cpp', archive, '-o', program], check=True)
    return subprocess.call([program, *sys.argv[2:]])


def sound(program):
    from sample_values import sample
    with tempfile.NamedTemporaryFile(dir=build.OUT) as tables:
        tables.write(sample())
        tables.flush()
        return subprocess.call([program], env=dict(os.environ, RETAIL_XBE=tables.name))


def cable(program):
    from consoles import Run
    from native_console import NativeConsole
    pair = Run('hello', lambda name: NativeConsole([program]))
    try:
        pair.two()
        pair.run(3)
        pair.finish()
        for note in pair.world.notes('b'):
            if ' from port ' in note:
                print(note)
                return
        sys.exit('No datagram arrived. ' + ' '.join(pair.world.notes('b')))
    finally:
        pair.world.close()


def main():
    sources = {'gamepads': 'program.cpp', 'dsound': 'tune.cpp', 'xnet': 'more_programs.cpp'}
    if sys.argv[1:2] == ['zlib']:
        return file_program()
    if len(sys.argv) != 2 or sys.argv[1] not in sources:
        sys.exit('Choose zlib [-d], gamepads, dsound or xnet.')
    name = sys.argv[1]
    program = build.build(name, 'x86-64', own_files=[str(here / sources[name])])
    if name == 'dsound':
        return sound(Path(program).with_name('tune'))
    if name == 'xnet':
        return cable(program)
    return subprocess.call([program])


if __name__ == '__main__':
    if reason := build.missing('x86-64', 'clang'):
        sys.exit(reason)
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
