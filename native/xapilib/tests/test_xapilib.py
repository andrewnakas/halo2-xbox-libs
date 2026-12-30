"""The base library, what a game calls instead of Windows, on a made-up kernel with files in memory. The runs of files, threads, memory, settings
and signatures are in the files whose names end with _runs."""
import file_runs  # noqa: F401
import memory_runs  # noqa: F401
import settings_runs  # noqa: F401
import signature_runs  # noqa: F401
import thread_runs  # noqa: F401
import title_runs  # noqa: F401
from base_console import RUNS, BaseConsole
from runs import Runs

TESTS = Runs('xapilib', RUNS, BaseConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('heap_blocks.cpp', 'if ((units) <= other->size)', 'if ((units) < other->size)', 'of two free blocks that are equally long the heap takes the other one'),
    ('file_io.cpp', '(disposition == OPEN_ALWAYS && io.Information == FILE_OPENED)', '(disposition == OPEN_ALWAYS && io.Information == FILE_CREATED)',
     'the game is not told that a file was there already'),
    ('kernel_objects.cpp', 'timeout->QuadPart = (unsigned __int64)milliseconds', 'timeout->QuadPart = 2 * (unsigned __int64)milliseconds',
     'each limited wait takes twice as long'),
    ('time.cpp', 'wanted.Day += weekday - actual.Weekday + 7;', 'wanted.Day += weekday - actual.Weekday + 6;',
     'in some years the clocks change a day too early'),
    ('text.cpp', 'letter -= g_utf16_pair_base;', '', 'a character that takes two words becomes another one'),
    ('threads.cpp', 'priority = THREAD_PRIORITY_TIME_CRITICAL + 1;', ';', 'the most urgent thread is less urgent than the kernel allows'),
    ('signatures.cpp', '\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     '\tif (signature != 0)\n\t\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     'the memory of a signature that is given up is lost'),
]
