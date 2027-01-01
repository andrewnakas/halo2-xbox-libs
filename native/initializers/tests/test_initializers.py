"""What the program calculates before the game starts: constants, angles, masks and tables. The run calls these functions in the order of the original's own
list, and all variables are compared after each."""
import re
import struct

import build
from beside import AT, VARIABLES, addresses, original
from runs import Console, Runs, runs_into
from system_kernel import SystemKernel

HERE = {int(address, 16) for path in build.paths('initializers') if path.endswith('.cpp')
        for address in re.findall(r'^// @retail 0x([0-9a-f]+)', open(path, encoding='utf-8').read(), re.M)}      # the functions of the files that are built
NAMES = {address: name for name, address in addresses(only='initializers').items() if address in HERE}
FIRST, END = (VARIABLES['g_cpp_initializers' + end] for end in ('', '_end'))
ORDER = struct.unpack(f'<{(END - FIRST) // 4}I', original.image.rd(FIRST, END - FIRST))


RUNS = {}
run = runs_into(RUNS)


class StartKernel(SystemKernel):
    also = 'atexit', 'GetCurrentThreadId'
    caller_takes_off = 'atexit',

    def atexit(self, function):
        """What is to be done when the program ends, which it never does here."""

    def GetCurrentThreadId(self):
        """A fixed thread ID for the startup calls."""
        return 0x10


class StartConsole(Console):
    kernel = StartKernel
    others = {name: AT[name] for name in StartKernel.also}
    quiet = 'atexit',
    values_of_the_game = True                          # 81 of the functions read variables of the game, mostly the number of a behavior to make a mask of it


def play_functions(g):
    """Calls all functions of the list that the library has here, by their addresses in the original, and compares all variables after each."""
    native = {there: address for address, there in g.side.sameness.functions.items()}      # empty for the original
    for address in ORDER:
        if address in NAMES:
            g.log.append(('call', NAMES[address], ()))
            g.console.call(native[address] if native else address, ())
            g.console.note_changes()


@run
def start_of_the_program(g):
    """The functions as the program finds the variables."""
    play_functions(g)


@run
def start_with_other_values(g):
    """The same when all variables that are 0 at the start are full of something else, which is a number as good as others: some functions set to 0 what is 0."""
    for address, size in g.side.variables.values():
        if not any(g.memory.read(address, size)):
            g.memory.write(address, b'\x3f' * size)
    play_functions(g)


TESTS = Runs('initializers', RUNS, StartConsole)
LEFT_OUT = 'the functions that make objects of the game and records of the physics library, which are not built'
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('game_constants.cpp', '2.0f / 12.0f', '1.0f / 12.0f', 'a particle looks less far ahead'),
    ('field_of_view.cpp', 'g_camera_default_fov = ', 'g_camera_default_fov = 1.0001f * ', 'the usual picture is a little wider'),
    ('game_tables.cpp', 'g_math_empty_bounds.y1 = -k_highest_float;', 'g_math_empty_bounds.y1 = k_highest_float;', 'an empty box is not empty'),
    ('behavior_masks.cpp', 'g_actor_behavior_rally_group.mask = g_actor_behavior_rally_mask;',
     'g_actor_behavior_rally_group.mask = g_actor_behavior_cover_mask;',
     'an actor has the states of another group'),
    ('game_tables.cpp', 'g_numbered_records[i].number = g_next_record_number++;', 'g_numbered_records[i].number = g_next_record_number + i;',
     'the counter for the next record stays where it was'),
    ('game_tables.cpp', '[_headset_chat] = g_chat_mode;', '[_headset_chat] = (void *)(size_t)(dword)(size_t)g_chat_mode;',
     'the table keeps the lower half of an address', 'x86-64'),
    ('system/console/system_on_windows.cpp', 'return (size_t)&__ImageBase;', 'return (unsigned long)(size_t)&__ImageBase;',
     'the address at which the program begins is kept in a `long`', 'x86-64-windows'),
]
