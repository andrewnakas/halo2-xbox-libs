"""Runs of the base library in which the kernel refuses something: each call of it once, one after the other, and memory, a piece later each time. A disk that
cannot be read, a file that belongs to somebody else and a full memory all look like this to the library. Compared is what the game is told, and what is left
over. Begin with saved_games_refused."""
import struct

import status
from base_console import (BEGIN, CREATE_ALWAYS, CREATE_NEW, CURRENT, END, INVALID, LAUNCH, OPEN_ALWAYS, READ_ONLY, last_error, open_file, run, text_at, wide,
                          write)
from base_kernel import TITLE
from saved_game_runs import OFFER, content_file, found_content, saved_games
from title_runs import LEFT_DATA, OTHER_TITLE, executable, next_program, update_file

USER_APC, ALERTED = 0xc0, 0x101                        # why a wait has ended before its time
FROM_DRIVE_Y = 2                                       # a flag of XapipLaunchNewImageInternal
GAMES_FOLDER = '\\Device\\Harddisk0\\Partition1\\games'   # a folder with programs


def delete(g, folder):
    """Deletes a folder with all that is in it, without the library."""
    volume, _, names, _ = g.kernel.find_volume(folder)
    node = volume.root
    for name in names[:-1]:
        node = node.children.get(name.lower()) or node
    node.children.pop(names[-1].lower(), None)


@run
def saved_games_refused(g):
    """A game is saved, listed, saved again and deleted, and at each step the disk or the memory is not there."""
    folder, found = g.place(bytes(260)), g.place(bytes(0x344))

    def work():
        if g.call('XCreateSaveGame', 'U:\\', wide('Chapter 1'), OPEN_ALWAYS, 1, folder, 260) == 0:
            write(g, open_file(g, text_at(g, folder) + 'game.sav'), b'saved')
        g.call('XCreateSaveGame', 'U:\\', wide('Chapter 1'), CREATE_NEW, 0, folder, 260)
        g.call('XCreateSaveGame', 'U:\\', wide('Chapter 1'), CREATE_ALWAYS, 0, folder, 260)
        search = g.call('XFindFirstSaveGame', 'U:\\', found)
        while search != INVALID and g.call('XFindNextSaveGame', search, found):
            pass
        last_error(g)
        if search != INVALID:
            g.call('XFindClose', search)
        g.call('XDeleteSaveGame', 'U:\\', wide('Chapter 1'))
        last_error(g)

    def after():
        for name in g.kernel.file('\\??\\U:'):
            delete(g, '\\??\\U:\\' + name)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, status.IO_DEVICE_ERROR, after=after) > 20)
    g.refuse_each_in_turn(work, status.ACCESS_DENIED, 'NtCreateFile', 'NtOpenFile', after=after)
    g.expect('it takes no memory', g.run_out_of_memory(work, after) > 0)
    g.expect('it cannot be saved anymore', g.call('XCreateSaveGame', 'U:\\', wide('At last'), CREATE_NEW, 0, folder, 260) == 0 and len(saved_games(g)) == 1)


@run
def content_refused(g):
    """The same with content that was loaded: it is signed, listed, loaded and removed."""
    folder, options = f'T:\\$C\\{OFFER:016X}', struct.pack('<HHII', 0x70, 1, 0, 0) + b'\x11' * 100

    def work():
        g.kernel.file('\\??\\T:\\new.xbx', content_file(files=b'digests of the files' * 300, flags=0, options=options))
        g.kernel.file(f'\\??\\{folder}\\maps.dat', b'the content itself')
        g.call('XInstallContentSignaturesEx', 0, 'T:\\new.xbx', folder, 2)
        last_error(g)
        loaded = g.call('XLoadContentSignaturesEx', TITLE, folder)
        last_error(g)
        if loaded:
            g.call('XCloseContentSignatures', loaded)
        found_content(g)
        last_error(g)
        g.call('XRemoveContent', folder)
        last_error(g)

    def after():
        for name in g.kernel.file('\\??\\T:') or ():
            delete(g, '\\??\\T:\\' + name)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, status.IO_DEVICE_ERROR, after=after) > 20)
    g.expect('it takes no memory', g.run_out_of_memory(work, after) > 1)


@run
def files_refused(g):
    """Files and folders are used in all ways, and the kernel refuses one call each time."""
    high, times, moved = g.place([0]), [g.place(bytes(8)) for _ in range(3)], g.place([0])

    def work():
        g.call('CreateDirectoryA', 'T:\\maps', 0)
        file = open_file(g, 'T:\\maps\\one.map')
        if file != INVALID:
            for method in BEGIN, CURRENT, END:
                g.call('SetFilePointer', file, 0, high, method)
                g.call('SetFilePointerEx', file, 0, 0, high, method)
                last_error(g)
            for name, arguments in (('WriteFile', (b'x' * 100, 100, moved, 0)), ('SetEndOfFile', ()), ('GetFileSize', (high,)), ('GetFileSizeEx', (high,)),
                                    ('GetFileTime', times), ('FlushFileBuffers', ()), ('ReadFile', (g.place(bytes(10)), 10, moved, 0))):
                g.call(name, file, *arguments)
                last_error(g)
            g.call('CloseHandle', file)
        for name, *arguments in (('SetFileAttributesA', 'T:\\maps\\one.map', READ_ONLY), ('SetFileAttributesA', 'T:\\maps\\one.map', 0),
                                 ('GetFileAttributesA', 'T:\\maps\\one.map'), ('GetFileAttributesExA', 'T:\\maps\\one.map', 0, g.place(bytes(0x24))),
                                 ('GetDiskFreeSpaceExA', 'T:\\', high, high, high), ('XGetDiskClusterSizeA', 'T:\\'),
                                 ('DeleteFileA', 'T:\\maps\\one.map'), ('RemoveDirectoryA', 'T:\\maps')):
            g.call(name, *arguments)
            last_error(g)
        found = g.call('FindFirstFileA', 'T:\\*', g.place(bytes(0x140)))
        last_error(g)
        if found != INVALID:
            g.call('FindNextFileA', found, g.place(bytes(0x140)))
            last_error(g)
            g.call('CloseHandle', found)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, status.IO_DEVICE_ERROR, after=lambda: delete(g, '\\??\\T:\\maps')) > 25)


@run
def drives_refused(g):
    """The drives for temporary files are asked for and emptied while the disk refuses a call, or while there is no memory for the new file system."""
    def work():
        for name, *arguments in (('XMountUtilityDrive', 1), ('XMountSecondaryUtilityDrive',), ('XFormatUtilityDrive',)):
            g.call(name, *arguments)
            last_error(g)

    def after():
        for letter in 'zn':                                 # a drive that has its letter is not mounted again
            g.kernel.links.pop(f'\\??\\{letter}:', None)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, status.IO_DEVICE_ERROR, after=after) > 15)


@run
def objects_refused(g):
    """Events, semaphores, mutexes and threads for which the kernel has no memory, or a handle that is none; and waits that the kernel ends before their time."""
    handle, number = g.place([0]), g.place([0])

    def work():
        for name in 0, 'mine':
            for function, *arguments in (('CreateEventA', 0, 1, 0), ('CreateSemaphoreA', 0, 1, 1), ('CreateMutexA', 0, 0)):
                made = g.call(function, *arguments, name)
                last_error(g)
                if made:
                    g.call('CloseHandle', made)
    g.expect('it takes no memory', g.run_out_of_memory(work, after=g.kernel.object_names.clear) > 3)
    for name, *arguments in (('DuplicateHandle', INVALID, 0x1234, INVALID, handle, 0, 0, 2), ('SetThreadPriority', 0x1234, 1), ('ResumeThread', 0x1234),
                             ('HeapDestroy', g.call('GetProcessHeap')), ('WaitForMultipleObjects', 0, handle, 0, 0)):
        g.call(name, *arguments)
        last_error(g)
    # the kernel wakes the thread for something else: the wait begins again, or ends if the game wants to know of it
    event = g.call('CreateEventA', 0, 1, 1, 0)
    g.memory.write32(handle, event)
    for reason in ALERTED, USER_APC:
        for name, *arguments in (('WaitForSingleObjectEx', event, 100, 1), ('WaitForMultipleObjectsEx', 1, handle, 0, 100, 1), ('SleepEx', 10, 1)):
            g.refuse_next(reason, 'NtWaitForSingleObjectEx', 'NtWaitForMultipleObjectsEx', 'KeDelayExecutionThread')
            g.call(name, *arguments)
    g.refuse_next(USER_APC, 'KeDelayExecutionThread')
    g.expect('it sleeps for ever', g.call('SleepEx', INVALID, 1) == USER_APC)
    thread = g.call('CreateThread', 0, 0, g.function(1, lambda _: 0), 0, 4, number)
    g.expect('the lowest priority', g.call('SetThreadPriority', thread, 0xfffffff1) == 1)


@run
def launches_refused(g):
    """A program for which drive D: is a folder of the hard disk starts another one from there. If the kernel does not say where the drive leads, the library
    takes the disc drive. Then come programs from other places: that of an update, the drive of the dashboard, one where no program may be, and paths that are
    too long. At the end a function in the list g_launch_hooks takes the start of a program over."""
    data, seen = bytes(LEFT_DATA), []
    for refused, place in (False, GAMES_FOLDER), (True, '\\Device\\Cdrom0'):
        g.kernel.links['\\??\\d:'] = GAMES_FOLDER
        if refused:
            g.refuse_next(status.IO_DEVICE_ERROR, 'NtOpenSymbolicLinkObject')
        g.call('XapipLaunchNewImageInternal', 'D:\\second.xbe', data, 0, 0)
        g.expect(f'it starts from {next_program(g)}', g.restarts and next_program(g)[2] == place + ';second.xbe')
        g.restart()
        g.call('XapiInitProcess')
    long_name = 'x' * 600
    for path, flags in (('T:\\$U\\update.xbe', 0), ('Y:\\xodash\\update.xbe', FROM_DRIVE_Y), ('Y:\\xodash\\update.xbe', 0), ('T:\\$U\\' + long_name, 0),
                        ('Y:\\' + long_name, FROM_DRIVE_Y)):
        g.call('XapipLaunchNewImageInternal', path, data, flags, 0)
        if g.restarts:
            g.restart()
            g.call('XapiInitProcess')
    size = g.place([4])
    g.expect('a path has room in 4 bytes', g.call('BuildUpdateFilePath', 'default.xbe', g.place(bytes(8)), size) == 0 and g.memory.read32(size) > 12)
    last_error(g)
    g.memory.write32(g.variable('g_launch_hooks'), g.function(LAUNCH, lambda *arguments: seen.append(arguments[2:]) or 5))
    g.expect('the library was not asked', g.call('XLaunchNewImageA', 0, 0) == 5 and len(seen) == 1)


@run
def updates_refused(g):
    """The dashboard is to be replaced by a newer one, but the disk refuses a call."""
    g.kernel.volumes['\\device\\cdrom0'].read_only = False
    g.kernel.file('\\??\\D:\\dashupdate.xbe', executable(0xfffe0000, 9))
    for path in ('xboxdash.xbe', 'XODash\\xonlinedash.xbe'):
        g.kernel.file('\\Device\\Harddisk0\\partition2\\' + path, executable(0xfffe0000, 9))
    g.kernel.file('\\??\\T:\\$U\\contentmeta.xbx', update_file(4, 5))
    g.kernel.file('\\??\\T:\\$U\\default.xbe', executable(TITLE, 6))

    def work():
        g.call('XapipUpdateDashIfNecessary', bytes(LEFT_DATA))
        g.call('XapipUpdateDetectAndVerify', 'default.xbe', TITLE, 5, 0)
    g.expect('the kernel was not asked', g.refuse_each_in_turn(work, status.IO_DEVICE_ERROR) > 20)
    g.run_out_of_memory(work)
    for name, content in (('default.xbe', executable(OTHER_TITLE, 6)), ('default.xbe', b'MZ' * 600), ('contentmeta.xbx', b'XCSF')):
        g.kernel.file('\\??\\T:\\$U\\' + name, content)
        g.call('XapipUpdateDetectAndVerify', 'default.xbe', TITLE, 5, 0)
