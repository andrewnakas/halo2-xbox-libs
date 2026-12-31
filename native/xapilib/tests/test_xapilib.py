"""The base library, what a game calls instead of Windows, on a made-up kernel with files in memory. The runs of files, threads, memory, settings, saved games
and other programs are in the files whose names end with _runs."""
import file_runs  # noqa: F401
import memory_runs  # noqa: F401
import refusal_runs  # noqa: F401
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
    ('launch.cpp', 'launch_drive = d_drive;', 'launch_drive = 0;', 'a program from a folder of the hard disk looks for the next one on the disc'),
    ('find_content.cpp', 'valid = header.flags & k_content_usable;', 'valid = header.flags | k_content_usable;',
     'content that is not ready is listed'),
    ('threads.cpp', 'priority = THREAD_PRIORITY_TIME_CRITICAL + 1;', ';', 'the most urgent thread is less urgent than the kernel allows'),
    ('signatures.cpp', '\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     '\tif (signature != 0)\n\t\tXMemFree(context, k_memory_attributes);\n\treturn result ? 0',
     'the memory of a signature that is given up is lost'),
    ('disk.cpp', 'dismount:\n\tNtFsControlFile(', 'dismount:\n\tif (0)\n\t\tNtFsControlFile(', 'a volume that could not be emptied stays in use'),
    ('saved_games.cpp', 'error = GetLastError();\n\t\t\t\tCloseHandle(file);', 'error = GetLastError();',
     'a file stays open if a saved game cannot get its name'),
    ('heap_segments.cpp', 'NtFreeVirtualMemory((void **)&segment, &reserved, MEM_RELEASE);', ';', 'when a heap cannot grow, the addresses for that are lost'),
    ('kernel_objects.cpp', '\t\tstatus = NtWaitForSingleObjectEx(object, UserMode, (BOOLEAN)alertable, timeout);',
     '\t\tstatus = NtWaitForSingleObjectEx(object, UserMode, (BOOLEAN)alertable, timeout);\n\t\tif (status == STATUS_ALERTED)\n\t\t\tbreak;',
     'a wait ends as soon as the kernel wakes the thread for something else'),
    ('time.cpp', '\t\t\tyear++;\n', '', 'behind the last change of the clocks in a year the next one is in the same year'),
    ('memory.cpp', '\t\t\tmemset(memory, 0, size);', '\t\t\t;', 'memory for the chips still has old data though the game wants it empty'),
    ('find_content.cpp', 'handle = ((s_find_other *)find)->find;', 'handle = ((s_find_content *)find)->find;',
     'the end of a search of the other kind closes something else'),
    ('kernel_objects.cpp', 'status = NtCreateSemaphore(&handle, with_name, count, maximum);', 'status = NtCreateSemaphore(&handle, 0, count, maximum);',
     'two semaphores with one name are not the same'),
    ('file_io.cpp', '*written = overlapped->internal_high;', '*written = 0;', 'when a write is done at once the game does not hear how much was written'),
    ('heap_blocks.cpp', 'if (size == k_maximum_units + 1)', 'if (0)',
     'of memory that is a little too long for one free block a piece is left that is too short for one'),
    ('heap_blocks.cpp', '\tif (!(flags & k_block_last))\n\t\tblock->previous_size = previous_size;\n}\n\n// Returns where the s_heap_extra',
     '\tif (0)\n\t\tblock->previous_size = previous_size;\n}\n\n// Returns where the s_heap_extra',
     'behind such memory a block does not know how long the one in front of it is'),
    ('heap_blocks.cpp',
     '\t\t\t\tif (free_units <= k_maximum_units)\n\t\t\t\t{\n\t\t\t\t\trest->size = (WORD)free_units;\n\t\t\t\t\tif (!(next_flags & k_block_last))',
     '\t\t\t\tif (0)\n\t\t\t\t{\n\t\t\t\t\trest->size = (WORD)free_units;\n\t\t\t\t\tif (!(next_flags & k_block_last))',
     'a block grows into the last free one, and the heap still takes its old beginning for the last'),
    ('title_update.cpp', 'if (header.description.size != sizeof(known))', 'if (0)',
     'an update is good although its list of versions is not as long as its head says'),
    ('title_update.cpp', 'if (memcmp(digest, header.description.digest, sizeof(digest)) != 0)', 'if (0)',
     'an update is good although its list of versions has another digest'),
    ('xapilib/from_executable.cpp', '(g_drive_t, 0x4618e0)', '(g_drive_t, 0x4618f0)', 'the data of a title and its saved games have the same letter'),
    ('xapilib/from_executable.cpp', 'g_saved_game_metadata_name, 14,', 'g_saved_game_metadata_name, 12,', 'the name of a file has no last letter'),
    ('xapilib/from_executable.cpp', 'g_language_codes, 19, 0x416f84', 'g_language_codes, 19, 0x416f86', 'each language has the letters of the next one'),
]
