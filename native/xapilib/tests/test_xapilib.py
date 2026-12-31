"""The base library, what a game calls instead of Windows, on a made-up kernel with files in memory. The runs of files, threads, memory, settings, saved games
and other programs are in the files whose names end with _runs."""
import file_runs  # noqa: F401
import memory_runs  # noqa: F401
import saved_game_runs  # noqa: F401
import settings_runs  # noqa: F401
import thread_runs  # noqa: F401
import title_runs  # noqa: F401
from base_console import RUNS, BaseConsole
from runs import Runs

TESTS = Runs('xapilib', RUNS, BaseConsole)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('heap_blocks.cpp', 'if ((units) <= other->size)', 'if ((units) < other->size)', 'of two free blocks that are equally long the heap takes the other one'),
    ('heap_blocks.cpp', '\t\t\t\t\t\t\t\tdirect->committed -= free_size;', '\t\t\t\t\t\t\t\t;',
     'a block from the kernel that has become shorter still has its old size'),
    ('heap_create.cpp', 'heap->decommit_total_threshold = settings.decommit_total_threshold / k_unit;',
     'heap->decommit_total_threshold = settings.decommit_total_threshold;', 'a heap keeps free memory that the kernel should get back'),
    ('heap_create.cpp', 'reserve = information.RegionSize + commit;', 'reserve = commit;',
     'of the memory that a game brings the heap only uses what is usable at once'),
    ('file_io.cpp', '(disposition == OPEN_ALWAYS && io.Information == FILE_OPENED)', '(disposition == OPEN_ALWAYS && io.Information == FILE_CREATED)',
     'the game is not told that a file was there already'),
    ('kernel_objects.cpp', 'timeout->QuadPart = (unsigned __int64)milliseconds', 'timeout->QuadPart = 2 * (unsigned __int64)milliseconds',
     'each limited wait takes twice as long'),
    ('saved_games.cpp', '#define k_hash_prime 0xffffffffffc5', '#define k_hash_prime 0xffffffffffc7',
     'the folder of a saved game gets another name'),
    ('saved_games.cpp', 'fill = (WCHAR *)((BYTE *)buffer + rest);', 'fill = (WCHAR *)((BYTE *)buffer + rest) - 1;',
     'a character of the file with the name is lost where two pieces of it meet'),
    ('text.cpp', 'letter -= g_utf16_pair_base;', '', 'a character that takes two words becomes another one'),
    ('time.cpp', 'wanted.Day += weekday - actual.Weekday + 7;', 'wanted.Day += weekday - actual.Weekday + 6;',
     'in some years the clocks change a day too early'),
    ('launch.cpp', '\t\t\t*LaunchDataPage = 0;\n', '',
     'a title can take what was left for it twice'),
    ('find_content.cpp', 'valid = header.flags & k_content_usable;', 'valid = header.flags | k_content_usable;',
     'content that is not ready is listed'),
    ('threads.cpp', 'priority = THREAD_PRIORITY_TIME_CRITICAL + 1;', ';', 'the most urgent thread is less urgent than the kernel allows'),
    ('signatures.cpp', '\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     '\tif (signature != 0)\n\t\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     'the memory of a signature that is given up is lost'),
    ('xapilib/from_executable.cpp', '(g_drive_t, 0x4618e0)', '(g_drive_t, 0x4618f0)', 'the data of a title and its saved games have the same letter'),
    ('xapilib/from_executable.cpp', 'g_saved_game_metadata_name, 14,', 'g_saved_game_metadata_name, 12,', 'the name of a file has no last letter'),
    ('xapilib/from_executable.cpp', 'g_language_codes, 19, 0x416f84', 'g_language_codes, 19, 0x416f86', 'each language has the letters of the next one'),
]
