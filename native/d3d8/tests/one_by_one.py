#!/usr/bin/env python3
"""What the link has to do with it: builds the sources of src/d3d8 with the old compiler, but each file by itself, and runs them beside the original.

  python native/d3d8/tests/one_by_one.py            all runs
  python native/d3d8/tests/one_by_one.py points     those with this word in their names

The original was built in one link with link-time code generation: the compiler saw all functions at once, and chose for all of them together what goes
into registers and which numbers stay on the coprocessor's stack, where they are not rounded to a `float`. Here it sees one file at a time, as compilers of
today do. Sources and compiler are the same, so a difference between the two would come from the link. There is none, to the last bit. So the last bits in
which a library built today is off (docs/NATIVE_GRAPHICS.md) come from the compilers of today, and not from the link or from the sources.

It needs the old compiler (VC71_BIN and VC71_INCLUDE, see README.md) besides what native/run_tests.py needs."""
import concurrent.futures
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NATIVE = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [NATIVE, os.path.join(NATIVE, 'tests'), HERE, os.path.join(NATIVE, 'system', 'tests')]
import build  # noqa: E402
import run_tests  # noqa: E402

if run_tests.lacking('d3d8'):                          # what follows reads the executable at once
    sys.exit(run_tests.lacking('d3d8'))
from around_the_original import compile_for_the_original, link  # noqa: E402
from beside import IMPORTS  # noqa: E402
from console_memory import Sameness  # noqa: E402
from game import Games  # noqa: E402
from game_side import KNOWN, functions_in, load_game_side  # noqa: E402
from graphics_console import INSTRUCTIONS, GraphicsConsole  # noqa: E402
from test_d3d8 import RUNS  # noqa: E402
import cc  # noqa: E402  (tools/cc.py)

if not os.path.isdir(cc.BIN):
    sys.exit('the old compiler is not there; VC71_BIN says where it is, see README.md')

PLACE = 0x12000000                                    # where this library lies in the memory of the emulator
# The variables stay those of the original, so that a pointer to one is the same number on both sides: a line that defines one without first values only
# declares it
VARIABLE = re.compile(r'^(?!extern|static|typedef|struct|\s)([\w ]+[ *]+g_\w+(?:\[[^\]]*\])*;)', re.M)
OTHERS = (('extern dword g_segment_size;', ''),       # a class of the header declares it already
          ('byte g_vertex_elements[2 * k_vertex_input_count] =', 'byte unused_elements[2 * k_vertex_input_count] ='))      # has first values
FOLDER = os.path.join(build.OUT, 'one-by-one')


def compile_all():
    """Compiles each file by itself. Returns the objects."""
    def one(path):
        name = os.path.basename(path)
        text = VARIABLE.sub(r'extern \1', open(path, encoding='utf-8').read())
        for before, after in OTHERS:
            text = text.replace(before, after)
        build.write_if_new(os.path.join(FOLDER, name), text)
        target = os.path.join(FOLDER, name[:-4] + '.obj')
        needed = [os.path.join(FOLDER, name), *glob.glob(os.path.join(build.ROOT, 'include', '*.h'))]
        if not os.path.exists(target) or os.path.getmtime(target) < max(map(os.path.getmtime, needed)):
            said = cc.compile_file(os.path.join(FOLDER, name), target)
            if not os.path.exists(target):
                raise RuntimeError(f'{name} does not go through: {said}')
        return target
    os.makedirs(FOLDER, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(build.COMPILERS) as pool:
        return list(pool.map(one, sorted(glob.glob(os.path.join(build.ROOT, 'src', 'd3d8', '*.cpp')))))


def built():
    """Builds the library. Returns the path of the program and the addresses of its functions."""
    objects = compile_all() + compile_for_the_original('d3d8', [os.path.join(NATIVE, 'console', 'without_system.cpp')], FOLDER)
    known = {**KNOWN, **{'_imp__' + name: place for name, place in IMPORTS.items()}}      # where the address of a function of the kernel stands
    program, where = link(FOLDER, 'library', objects, known, PLACE)
    return program, functions_in(where)


class OneByOneConsole(GraphicsConsole):
    """The console around the original, which has this library in it, too, and calls that one."""

    def prepare(self):
        super().prepare()
        program, functions = built()
        self.addresses = load_game_side(self.side, (program, functions), PLACE)
        self.side.replace_code({}, [(functions[name], *what) for name, what in INSTRUCTIONS.items()])
        self.side.sameness = Sameness({address: KNOWN[name] for name, address in functions.items() if name in KNOWN})

    def of_library(self, name, count):
        """Where each argument goes by the declaration: the linker has moved nothing into other registers."""
        places = ['stack'] * count
        if name.startswith('D3DDevice_SetVertexShaderConstant') or name in ('d3d_set_vertex_constants', 'D3DDevice_SetRenderState_Simple'):
            places[:2] = 'ecx', 'edx'
        if '::' in name:                               # a method gets its object there
            places[0] = 'ecx'
        return self.addresses[name], places


class OneByOne(Games):
    """The same runs with that console."""
    console = OneByOneConsole


def one_run(name, program):
    """Plays a run with this library and with the original. program: of a build, which says what is compared."""
    return OneByOne('d3d8', RUNS).play(name, None, program), Games('d3d8', RUNS).play(name, None, program)


def main(words):
    program, tests = build.build('d3d8'), Games('d3d8', RUNS)
    tests.prepare()
    built()
    names = [name for name in RUNS if not words or any(word in name for word in words)]
    failures = 0
    with concurrent.futures.ProcessPoolExecutor(min(12, os.cpu_count() or 1)) as pool:
        for name, waiting in [(name, pool.submit(one_run, name, program)) for name in names]:
            (failed, ours), (_, theirs) = waiting.result()
            other, remark = ('', '') if ours == theirs else tests.compare(ours, theirs)
            print(f'{name:28} {len(theirs):6} entries  {failed or other and "DIFFERS at " + other or remark or "equal"}', flush=True)
            failures += bool(failed or other)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
