"""Runs that only the kernel of a PC has: what the made-up one knows nothing of, or does in another way. They are played as those of the base library, but
beside nothing: what has to come out stands in each run."""
import os
import struct

from base_console import (ACCESS_DENIED, BaseConsole, CREATE_ALWAYS, CREATE_NEW, DISK_FULL, FOREVER, HIDDEN, INVALID, NORMAL, OPEN_ALWAYS, OPEN_EXISTING, OVERLAPPED,
                          READ, READ_ONLY, WRITE, last_error, open_file, read, text_at, wide, write)  # native/xapilib/tests
from file_runs import search
from memory_runs import COMMIT, DECOMMIT, PAGE, READ_AND_WRITE, RELEASE, RESERVE
from kernel_on_a_pc import ALL_MEMORY, NAME
from kernel_records import STATE
from runs import Runs, runs_into
from system_kernel import MILLISECOND  # native/system/tests
from thread_runs import ABANDONED, NOT_A_HANDLE, NOT_OWNER, SUSPENDED, TIMEOUT, new_thread
from title_runs import LEFT_DATA, left_data

RUNS = {}
run = runs_into(RUNS, begin=lambda g: g.call('XapiInitProcess'))
INVALID_NAME = 123                                     # an error of Win32
NO_SUCH_REQUEST = 0xc0000010                           # STATUS_INVALID_DEVICE_REQUEST
OF_THE_OWNER = 'the owner has this'
DELETE_ON_CLOSE = 0x4000000                            # FILE_FLAG_DELETE_ON_CLOSE
PARTITION_INFORMATION = 0x74004                        # IOCTL_DISK_GET_PARTITION_INFO
TIMER_FOR_ALL, TIMER_FOR_ONE = 0, 1                    # NotificationTimer, SynchronizationTimer
CLOSE_THE_FIRST, SAME_ACCESS = 1, 2                    # DUPLICATE_CLOSE_SOURCE, DUPLICATE_SAME_ACCESS


@run
def names(g):
    """No name leads out of a drive. In the folder of all drives lies a file that belongs to nobody on the console."""
    outside = os.path.join(g.kernel.folder, 'outside.txt')
    with open(outside, 'w', encoding='ascii') as file:
        file.write(OF_THE_OWNER)
    g.expect('there is no folder', g.call('CreateDirectoryA', 'T:\\maps', 0) == 1)
    for path in ('T:\\..\\..\\..\\outside.txt', 'T:\\maps\\..\\..\\..\\..\\outside.txt', 'T:\\../../../outside.txt',
                 'T:\\maps\\.\\a.txt', 'T:\\a:b.txt', 'T:\\a*.txt', 'T:\\a\tb.txt'):
        g.expect(f'{path} can be read', open_file(g, path, READ, OPEN_EXISTING) == INVALID and last_error(g) == INVALID_NAME)
        g.expect(f'{path} can be made', open_file(g, path, WRITE, CREATE_ALWAYS) == INVALID and last_error(g) == INVALID_NAME)
        g.expect(f'{path} can be deleted', g.call('DeleteFileA', path) == 0 and last_error(g) == INVALID_NAME)
    g.expect('there is a folder of that name', g.call('CreateDirectoryA', 'T:\\..\\more', 0) == 0 and last_error(g) == INVALID_NAME)
    g.expect('a search leads out', not search(g, 'T:\\..\\*'))
    g.expect('a folder is not alone in its drive', set(search(g, 'T:\\*')) == {'maps'})
    with open(outside, encoding='ascii') as file:
        g.expect('the file outside has changed', file.read() == OF_THE_OWNER)
    g.expect('something new is outside', sorted(os.listdir(g.kernel.folder)) == ['cdrom0', 'outside.txt', *(f'partition{i}' for i in range(1, 6))])


@run
def disc(g):
    """What is on the disc can be read, and nothing there can be changed."""
    g.kernel.file('\\Device\\Cdrom0\\films\\one.bik', b'a film')
    g.expect('it has another content', read(g, open_file(g, 'D:\\films\\one.bik', READ, OPEN_EXISTING, share=1), 100) == b'a film')
    for path, access, how in (('D:\\films\\one.bik', READ | WRITE, OPEN_EXISTING), ('D:\\films\\one.bik', WRITE, CREATE_ALWAYS),
                              ('D:\\new.txt', WRITE, CREATE_NEW)):
        g.expect(f'{path} can be written', open_file(g, path, access, how, share=1) == INVALID and last_error(g) == ACCESS_DENIED)
    g.expect('it can be deleted', g.call('DeleteFileA', 'D:\\films\\one.bik') == 0 and last_error(g) == ACCESS_DENIED)
    g.expect('its attributes can be set', g.call('SetFileAttributesA', 'D:\\films\\one.bik', 1) == 0 and last_error(g) == ACCESS_DENIED)
    g.expect('there is a new folder', g.call('CreateDirectoryA', 'D:\\more', 0) == 0 and last_error(g) == ACCESS_DENIED)
    g.expect('it has changed', g.kernel.file('\\Device\\Cdrom0') == ['films'] and g.kernel.file('\\Device\\Cdrom0\\films\\one.bik') == b'a film')


@run
def link_of_the_owner(g):
    """The owner of the PC has put a link into the drive for temporary files. The program can use what it leads to. When the drive is emptied only the link
    goes, or it stays under Wine, which cannot delete it."""
    outside = os.path.join(g.kernel.folder, 'outside')
    os.mkdir(outside)
    with open(os.path.join(outside, 'a.txt'), 'w', encoding='ascii') as file:
        file.write(OF_THE_OWNER)
    g.expect('no drive', g.call('XMountUtilityDrive', 1) == 1)
    os.symlink(outside, g.kernel.path_on_pc('\\??\\Z:\\linked'), target_is_directory=True)
    file = open_file(g, 'Z:\\linked\\a.txt', READ, OPEN_EXISTING)
    g.expect('it does not lead there', read(g, file, 100) == OF_THE_OWNER.encode() and g.call('CloseHandle', file) == 1)
    file = open_file(g, 'Z:\\temporary.dat')
    write(g, file, b'of the program')
    g.call('CloseHandle', file)
    g.expect('it cannot be emptied', g.call('XFormatUtilityDrive') == 1 and g.kernel.file('\\??\\Z:') in ([], ['linked']))
    g.expect('something of the owner is gone', os.listdir(outside) == ['a.txt'])


@run
def shared_file(g):
    """Two have a file open, and one of them deletes it. It is there until the other one has closed it, too."""
    everything = 7                                     # reading, writing and deleting: what each lets the other one do
    file = open_file(g, 'T:\\both.txt', share=everything)
    other = open_file(g, 'T:\\both.txt', READ, OPEN_EXISTING, share=everything)
    g.expect('it cannot be deleted', g.call('DeleteFileA', 'T:\\both.txt') == 1)
    for handle, left in ((file, ['both.txt']), (other, [])):
        g.expect('it is gone too early', g.kernel.file('\\??\\T:') == ['both.txt'])
        g.call('CloseHandle', handle)
        g.expect(f'the drive has not {left}', g.kernel.file('\\??\\T:') == left)


@run
def read_only_from_the_start(g):
    """Who makes a file that can only be read can write into it, until the file is closed."""
    file = open_file(g, 'T:\\rules.txt', WRITE, CREATE_NEW, flags=READ_ONLY)
    g.expect('it cannot be made', file != INVALID)
    g.expect('it cannot be written', write(g, file, b'one rule') == 8 and g.call('CloseHandle', file) == 1)
    g.expect('it can be written later', open_file(g, 'T:\\rules.txt', WRITE, OPEN_EXISTING) == INVALID and last_error(g) == ACCESS_DENIED)
    g.expect('it has another content', g.kernel.file('\\??\\T:\\rules.txt') == b'one rule')


@run
def not_opened(g):
    """A file that was to be deleted when it is closed stays if it could not be opened: here because it can only be read, and then because no handle is left."""
    for name, attributes in (('rules.txt', READ_ONLY), ('notes.txt', 0)):
        g.kernel.file('\\??\\T:\\' + name, b'one rule', attributes)
    g.expect('one that can only be read is opened', open_file(g, 'T:\\rules.txt', READ, OPEN_EXISTING, flags=DELETE_ON_CLOSE) == INVALID)
    g.expect('another error', last_error(g) == ACCESS_DENIED)
    events = []
    while event := g.call('CreateEventA', 0, 0, 0, 0):
        events.append(event)
    g.expect('there is one more handle', open_file(g, 'T:\\notes.txt', READ, OPEN_EXISTING, flags=DELETE_ON_CLOSE) == INVALID)
    g.call('CloseHandle', events[0])
    g.expect('something is gone', g.kernel.file('\\??\\T:') == ['notes.txt', 'rules.txt'])
    file = open_file(g, 'T:\\notes.txt', READ, OPEN_EXISTING, flags=DELETE_ON_CLOSE)
    g.expect('it stays', g.call('CloseHandle', file) == 1 and g.kernel.file('\\??\\T:') == ['rules.txt'])


@run
def rights_of_others(g):
    """A file that nobody else on the PC may read stays so when the program changes its attributes."""
    g.kernel.file('\\??\\T:\\diary.txt', b'nobody knows')
    path = g.kernel.path_on_pc('\\??\\T:\\diary.txt')
    os.chmod(path, 0o600)
    for attributes in (HIDDEN, READ_ONLY, NORMAL):
        g.expect('they cannot be set', g.call('SetFileAttributesA', 'T:\\diary.txt', attributes) == 1)
        g.expect(f'with {attributes:x} others can read it', os.stat(path).st_mode & 0o77 == 0)


@run
def size_of_a_partition(g):
    """The whole disk has 8 GB, and a partition 750 MB, whatever the folder is called that has them: here `partition0` is in its name."""
    attributes, name, handle, io, answer = g.place(bytes(12)), g.place(bytes(64)), g.place([0]), g.place([0, 0]), g.place(bytes(32))
    for number, size in ((0, 8 << 30), (3, 750 << 20)):
        g.kernel.links.string(name, f'\\Device\\Harddisk0\\partition{number}')
        g.memory.write(attributes, struct.pack('<III', 0, name, 0))
        g.expect('it cannot be opened', g.call('NtOpenFile', handle, READ, attributes, io, 3, 0) == 0)
        g.expect('it has no size', g.call('NtDeviceIoControlFile', g.memory.read32(handle), 0, 0, 0, io, PARTITION_INFORMATION, 0, 0, answer, 32) == 0)
        g.expect(f'partition {number} has another size', struct.unpack('<Q', g.memory.read(answer + 8, 8))[0] == size)
        g.call('NtClose', g.memory.read32(handle))


@run
def longer_than_the_disk(g):
    """A file that becomes longer has its room from then on. If there is not enough left the call says so, and the file stays as it was."""
    file, results = open_file(g, 'T:\\long.dat'), [g.place(bytes(8)) for _ in range(3)]
    write(g, file, b'the first bytes')
    g.expect('the room is not known', g.call('GetDiskFreeSpaceExA', 'T:\\', *results) == 1)
    total = struct.unpack('<Q', g.memory.read(results[1], 8))[0]
    high = g.place([total >> 32])
    g.call('SetFilePointer', file, total & 0x7fffffff, high, 0)
    g.expect('it can be longer than the disk', g.call('SetEndOfFile', file) == 0 and last_error(g) == DISK_FULL)
    g.expect('something can be written there', write(g, file, b'far behind') is None and last_error(g) == DISK_FULL)
    g.expect('it has another size', g.call('GetFileSize', file, 0) == 15)
    g.call('SetFilePointer', file, 0x100000, 0, 0)
    g.expect('it cannot have a megabyte', g.call('SetEndOfFile', file) == 1 and g.call('GetFileSize', file, 0) == 0x100000)
    blocks = os.stat(g.kernel.path_on_pc('\\??\\T:\\long.dat')).st_blocks                       # of 512 bytes, whatever the disk has
    g.expect('it has no room for that', not g.kernel.keeps_room or blocks * 512 >= 0x100000)
    g.call('SetFilePointer', file, 0x200000, 0, 0)
    g.expect('it cannot be written behind the end', write(g, file, b'far behind') == 10)
    g.expect('it does not end behind that', g.call('GetFileSize', file, 0) == 0x20000a)
    blocks = os.stat(g.kernel.path_on_pc('\\??\\T:\\long.dat')).st_blocks
    g.expect('there is no room for what lies between', not g.kernel.keeps_room or blocks * 512 >= 0x20000a)


@run
def time_of_a_saved_game(g):
    """A saved game that is opened again gets the date of the console, and the PC keeps it."""
    path, date = g.place(bytes(260)), 128000000000000000                    # in 2006
    g.expect('it cannot be made', g.call('XCreateSaveGame', 'U:\\', wide('One'), CREATE_NEW, 0, path, 260) == 0)
    g.kernel.now = date
    g.expect('it cannot be opened', g.call('XCreateSaveGame', 'U:\\', wide('One'), OPEN_ALWAYS, 0, path, 260) == 0)
    since_1970 = date // 10 ** 7 - 11644473600                              # seconds, and those from 1601 to 1970
    g.expect('it has another time', os.stat(g.kernel.path_on_pc('\\??\\' + text_at(g, path))).st_mtime == since_1970)


@run
def overlapped(g):
    """An overlapped transfer is done when the call comes back, and its event is signaled."""
    event = g.call('CreateEventA', 0, 0, 0, 0)                              # a wait for it takes the signal away
    file, at_100 = open_file(g, 'T:\\large.dat', flags=OVERLAPPED | NORMAL), g.place([0, 0, 100, 0, event])
    for transfer, wanted in ((lambda: write(g, file, b'far behind', at_100), 10), (lambda: read(g, file, 20, at_100), b'far behind')):
        g.expect('it goes on', transfer() == wanted)
        g.expect('the event is not signaled', g.call('WaitForSingleObject', event, 0) == 0)


@run
def what_titles_keep(g):
    """Only a partition for temporary files is ever emptied, even if a program formats the one with all saved games."""
    g.kernel.file('\\??\\U:\\hero.sav', b'the hero')
    name = g.kernel.links.string(NAME, '\\Device\\Harddisk0\\partition1')
    g.expect('it cannot be formatted', g.call('XapiFormatFATVolumeEx', name, 0x4000) == 1)
    g.expect('it is empty', g.kernel.file('\\??\\U:\\hero.sav') == b'the hero')


@run
def letter_for_a_root(g):
    """A drive letter for a path with a backslash at its end leads there as any other."""
    g.kernel.links['\\??\\X:'] = '\\Device\\Harddisk0\\partition1\\'
    g.expect('it has the backslash still', g.kernel.links['\\??\\X:'] == '\\Device\\Harddisk0\\partition1')
    g.expect('it leads elsewhere', set(search(g, 'X:\\*')) == {'TDATA', 'UDATA'})


@run
def second_handle(g):
    """A handle is exchanged for another one. The first one stands for nothing then, and what it stood for stays."""
    first, place = g.call('CreateEventA', 0, 1, 1, 0), g.place([0])
    g.expect('there is no second one', g.call('DuplicateHandle', 0, first, 0, place, 0, 0, CLOSE_THE_FIRST | SAME_ACCESS) == 1)
    second = g.memory.read32(place)
    g.expect('the first one still stands for something', g.call('CloseHandle', first) == 0 and last_error(g) == NOT_A_HANDLE)
    g.expect('the second one stands for something else', g.call('WaitForSingleObject', second, 0) == 0 and g.call('CloseHandle', second) == 1)


@run
def closed_handle(g):
    """The number of a closed handle does not stand for the next object at once: so who still uses it gets an error, and not something of another one."""
    first = g.call('CreateEventA', 0, 1, 0, 0)
    g.call('CloseHandle', first)
    second = g.call('CreateEventA', 0, 1, 0, 0)
    g.expect('it stands for something', g.call('SetEvent', first) == 0 and last_error(g) == NOT_A_HANDLE)
    g.expect('the new event was set', g.call('WaitForSingleObject', second, 0) == TIMEOUT)


@run
def given_back_too_often(g):
    """Who has given a mutex back has it no longer, and cannot do so again."""
    mutex = g.call('CreateMutexA', 0, 1, 0)
    g.expect('it cannot be given back', g.call('ReleaseMutex', mutex) == 1)
    g.expect('it can twice', g.call('ReleaseMutex', mutex) == 0 and last_error(g) == NOT_OWNER)


@run
def narrow_text(g):
    """A character that needs more than a byte becomes a question mark."""
    out = g.place(bytes(16))
    g.expect('its length', g.call('WideCharToMultiByte', 0, 0, wide('\u00fc\u20ac.'), -1, out, 16, 0, 0) == 4)
    g.expect('another text', g.memory.read(out, 4) == b'\xfc?.\0')


@run
def importance(g):
    """Of the threads that can go on the most important one goes first, and before the thread that lets it go on if that is less important."""
    order, event = [], g.call('CreateEventA', 0, 1, 0, 0)

    def work(me):
        yield 'WaitForSingleObject', event, FOREVER
        order.append(me)
        return 0
    start, importances = g.function(1, work), (0, 1, 2, -1)
    for i, importance_of_it in enumerate(importances):
        handle, _ = new_thread(g, start, i, SUSPENDED)
        g.expect('it cannot be changed', g.call('SetThreadPriority', handle, importance_of_it) == 1)
        g.expect('it was not suspended', g.call('ResumeThread', handle) == 1)
    g.wait(10)
    g.expect('somebody did not wait', not order)
    g.call('SetEvent', event)
    g.expect(f'the order is {order} when the event is set', order == [2, 1])
    g.wait(10)
    g.expect(f'the order is {order}', order == [2, 1, 0, 3])


@run
def lets_others_go(g):
    """A thread lets a less important one go first, once. After that it is as important as it was."""
    order = []

    def work(me):
        order.append(me)
        if me == 1:
            yield 'SwitchToThread',
            order.append(me)
            yield 'SetEvent', event
            order.append(me)
        yield 'WaitForSingleObject', event, FOREVER
        order.append(me)
        return 0
    start, event = g.function(1, work), g.call('CreateEventA', 0, 1, 0, 0)
    handles = [new_thread(g, start, i, SUSPENDED)[0] for i in range(2)]
    g.call('SetThreadPriority', handles[1], 1)
    g.call('ResumeThread', handles[0])
    g.call('ResumeThread', handles[1])
    g.wait(10)
    g.expect(f'the order is {order}', order == [1, 0, 1, 1, 1, 0])


@run
def all_at_once(g):
    """Who waits for several events at the same time takes none before the last one is there, and then all."""
    events = [g.call('CreateEventA', 0, 0, 0, 0) for _ in range(2)]
    both = g.place(events)
    g.call('SetEvent', events[0])
    g.expect('one is enough', g.call('WaitForMultipleObjects', 2, both, 1, 10) == TIMEOUT)
    g.expect('the first one was taken', g.call('WaitForSingleObject', events[0], 0) == 0)
    for event in events:
        g.call('SetEvent', event)
    g.expect('both are not enough', g.call('WaitForMultipleObjects', 2, both, 1, 10) == 0)
    g.expect('one is still there', [g.call('WaitForSingleObject', event, 0) for event in events] == [TIMEOUT, TIMEOUT])


@run
def raised_meanwhile(g):
    """A thread lets others go first, and one of these makes it more important. It stays so when it goes on."""
    order, handles = [], []

    def work(me):
        if me == 0:
            yield 'SwitchToThread',
        elif me == 1:
            yield 'SetThreadPriority', handles[0], 2
        yield 'WaitForSingleObject', event, FOREVER
        order.append(me)
        return 0
    start, event = g.function(1, work), g.call('CreateEventA', 0, 1, 0, 0)
    handles += [new_thread(g, start, i, SUSPENDED)[0] for i in range(3)]
    for number, importance_of_it in ((2, 1), (1, -1), (0, 0)):
        g.call('SetThreadPriority', handles[number], importance_of_it)
        g.call('ResumeThread', handles[number])
    g.wait(10)
    g.call('SetEvent', event)
    g.wait(10)
    g.expect(f'the order is {order}', order == [0, 2, 1])


@run
def abandoned_with_others(g):
    """Who waits for several objects at once is told that the owner of a mutex among them has ended, and nobody is told a second time."""
    def work(_):
        yield 'WaitForSingleObject', mutex, FOREVER
        return 0
    event, mutex = g.call('CreateEventA', 0, 1, 1, 0), g.call('CreateMutexA', 0, 0, 0)
    thread, _ = new_thread(g, g.function(1, work))
    g.expect('the owner does not end', g.call('WaitForSingleObject', thread, 100) == 0)
    g.expect('it is not told', g.call('WaitForMultipleObjects', 2, g.place([event, mutex]), 1, 0) == ABANDONED)
    g.expect('it is told again', g.call('WaitForSingleObject', mutex, 0) == 0)


@run
def timer_for_yesterday(g):
    """A timer for a date that is over runs out at once, also if another one is due later."""
    late, early = g.place(bytes(0x28)), g.place(bytes(0x28))                # KTIMER
    for timer, due in ((late, -1000 * MILLISECOND), (early, 1)):            # from now on; and a date: in 1601
        g.call('KeInitializeTimerEx', timer, 0)
        g.call('KeSetTimerEx', timer, due & 0xffffffff, due >> 32 & 0xffffffff, 0, 0)
    limit = g.place(struct.pack('<q', -10 * MILLISECOND))
    g.expect('it does not run out', g.call('KeWaitForSingleObject', early, 0, 0, 0, limit) == 0)
    g.expect('the other one has run out, too', g.call('KeWaitForSingleObject', late, 0, 0, 0, limit) == TIMEOUT)
    g.call('KeCancelTimer', late)


@run
def timer_between_locks(g):
    """A timer runs out for a program that does nothing but take a lock and give it back. The kernel looks at its clock once in a millisecond then."""
    timer, lock = g.place(bytes(0x28)), g.place(bytes(0x1c))                # KTIMER, RTL_CRITICAL_SECTION
    g.call('RtlInitializeCriticalSection', lock)
    g.call('KeInitializeTimerEx', timer, 0)
    g.wait(10)
    g.call('KeSetTimerEx', timer, 1, 0, 0, 0)                               # for a date that is over
    for _ in range(1000):
        g.call('RtlEnterCriticalSection', lock)
        g.call('RtlLeaveCriticalSection', lock)
        if g.memory.read32(timer + STATE) == 1:
            return
    g.expect('it has not run out', False)


@run
def pauses_beside_much_else(g):
    """Each pause has an end when time passes between any two looks at the clock, also if it is over between the look that says for how long to rest and the one
    before it. A negative delay could turn into a long unsigned wait on Windows."""
    g.call('set_time_of_a_look', 7)
    for pause in range(1, 60):                         # milliseconds: some of them are over just there
        before = g.call('GetTickCount')
        g.call('Sleep', pause)
        g.expect(f'a pause of {pause} ms was too short', g.call('GetTickCount') - before >= pause)
    g.call('set_time_of_a_look', 0)


@run
def much_else_to_do(g):
    """The PC has so much else to do that time passes between any two looks at its clock. Whoever goes on or is called because a time is over still sees by the
    console's own clock that it is: a thread that waits for a timer, and a deferred procedure that runs while the program asks for the date."""
    seen = []

    def called(_):                                     # the deferred procedure of the timer
        seen.append((yield 'GetTickCount',))
        return 0
    timer, call, wanted = g.place(bytes(0x28)), g.place(bytes(0x1c)), 100      # KTIMER, KDPC; milliseconds
    due, now = -wanted * MILLISECOND, g.place(bytes(8))
    g.call('KeInitializeTimerEx', timer, 0)
    g.call('KeInitializeDpc', call, g.function(1, called), 0)
    for time_of_a_look, waits in ((1, True), (7, True), (1, False), (7, False)):
        g.call('set_time_of_a_look', time_of_a_look)
        start = g.call('GetTickCount')
        g.call('KeSetTimerEx', timer, due & 0xffffffff, due >> 32 & 0xffffffff, 0, call)
        for _ in range(0 if waits else 2 * wanted):
            if not seen:
                g.call('KeQuerySystemTime', now)
        g.expect('it does not run out', g.call('KeWaitForSingleObject', timer, 0, 0, 0, 0) == 0)
        waited, until_called = g.call('GetTickCount') - start, seen.pop() - start
        g.expect(f'who has waited sees {waited} ms, who was called {until_called}', waited >= wanted and until_called >= wanted)


@run
def timer_for_one(g):
    """A timer of the kind that lets one thread go on is not signaled anymore when one has waited for it. The other kind stays so."""
    at_once, no_time = struct.unpack('<2I', struct.pack('<q', -MILLISECOND)), g.place(struct.pack('<q', 0))
    limit = g.place(struct.pack('<q', -10 * MILLISECOND))
    for kind, again in ((TIMER_FOR_ALL, 0), (TIMER_FOR_ONE, TIMEOUT)):
        timer = g.place(bytes(0x28))                                        # KTIMER
        g.call('KeInitializeTimerEx', timer, kind)
        g.call('KeSetTimerEx', timer, *at_once, 0, 0)
        g.expect('it does not run out', g.call('KeWaitForSingleObject', timer, 0, 0, 0, limit) == 0)
        g.expect(f'the second one waits for kind {kind}', g.call('KeWaitForSingleObject', timer, 0, 0, 0, no_time) == again)


@run
def fast_counter(g):
    """The fast counter goes as far in a second as the library says that it does."""
    def counted(name):
        g.call(name, place)
        return struct.unpack('<Q', g.memory.read(place, 8))[0]
    place = g.place(bytes(8))
    before = counted('QueryPerformanceCounter')
    g.wait(3000)
    in_a_second = (counted('QueryPerformanceCounter') - before) / 3
    g.expect(f'it counts {in_a_second:.0f} times in a second', abs(in_a_second - counted('QueryPerformanceFrequency')) < 1)


@run
def date(g):
    """The date of the console is set while it runs. From then on it goes on from there, and the time since the start does not change."""
    def now():
        g.call('KeQuerySystemTime', place)
        return struct.unpack('<Q', g.memory.read(place, 8))[0]
    place, wanted = g.place(bytes(8)), 128000000000000000                   # in 2006
    g.wait(5000)
    since_start = g.call('GetTickCount')
    g.call('NtSetSystemTime', g.place(struct.pack('<Q', wanted)), 0)
    g.expect('it is another date', now() == wanted)
    g.wait(100)
    g.expect('it does not go on', now() == wanted + 100 * MILLISECOND and g.call('GetTickCount') == since_start + 100)


@run
def pages(g):
    """Pages that are given back and taken again are empty, and the others keep what is in them. The next range lies where one was that is gone."""
    base = g.call('VirtualAlloc', 0, 3 * PAGE, RESERVE | COMMIT, READ_AND_WRITE)
    g.memory.write(base, b'x' * 3 * PAGE)
    g.expect('it stays', g.call('VirtualFree', base + PAGE, PAGE, DECOMMIT) == 1)
    g.expect('it does not come back', g.call('VirtualAlloc', base + PAGE, PAGE, COMMIT, READ_AND_WRITE) == base + PAGE)
    g.expect('the content is another one', g.memory.read(base, 3 * PAGE) == b'x' * PAGE + bytes(PAGE) + b'x' * PAGE)
    g.expect('it stays', g.call('VirtualFree', base, 0, RELEASE) == 1)
    g.expect('it lies elsewhere', g.call('VirtualAlloc', 0, PAGE, RESERVE, READ_AND_WRITE) == base)


@run
def more_than_there_is(g):
    """Who asks for more memory than the console has gets none, and nothing of that stays: the next range lies where this one would have been."""
    base = g.call('VirtualAlloc', 0, PAGE, RESERVE, READ_AND_WRITE)
    g.call('VirtualFree', base, 0, RELEASE)
    g.expect('there is so much', g.call('VirtualAlloc', 0, (ALL_MEMORY + 1) * PAGE, RESERVE | COMMIT, READ_AND_WRITE) == 0)
    g.expect('something of it is left', g.call('VirtualAlloc', 0, PAGE, RESERVE | COMMIT, READ_AND_WRITE) == base)


@run
def memory_of_both_kinds(g):
    """The memory for the chips and that for the program are together no more than the console has."""
    most = ALL_MEMORY * PAGE
    base = g.call('VirtualAlloc', 0, most // 4 * 3, RESERVE | COMMIT, READ_AND_WRITE)
    g.expect('there is not so much', base != 0)
    g.expect('there is more', g.call('XPhysicalAlloc', most // 2, INVALID, 0, READ_AND_WRITE) == 0)
    g.call('VirtualFree', base, 0, RELEASE)
    g.expect('it was not given back', g.call('XPhysicalAlloc', most // 2, INVALID, 0, READ_AND_WRITE) != 0)


@run
def shorter_block(g):
    """A long block of the heap has pages of its own. When it becomes shorter it keeps what is in it, and only the pages behind its end are gone."""
    heap = g.call('GetProcessHeap')
    block = g.call('RtlAllocateHeap', heap, 0, 0x300 * PAGE)
    g.memory.write(block, b'the beginning')
    g.expect('it moves', g.call('RtlReAllocateHeap', heap, 0, block, 0x200 * PAGE) == block)
    g.expect('it has another content', g.memory.read(block, 13) == b'the beginning')
    g.expect('it has another length', g.call('RtlSizeHeap', heap, 0, block) == 0x200 * PAGE)
    g.expect('it stays', g.call('RtlFreeHeap', heap, 0, block) == 1)


@run
def page_for_one_program(g):
    """What a program leaves for the next one is there for that one, and no longer for the one after it."""
    g.call('XLaunchNewImageA', 'D:\\second.xbe', g.place(bytes(LEFT_DATA)))
    g.expect('the console does not restart', g.restarts)
    for number, is_there in (('second', True), ('third', False)):
        g.restart()
        g.call('XapiInitProcess')
        g.expect(f'the page for the {number} program is another matter', (left_data(g) is not None) == is_there)


@run
def told_of_the_end(g):
    """Who has asked for it is told that the console restarts, and who has taken that back is not."""
    told = []
    for number in (2, 3):
        record = g.place([g.function(number, lambda _, number=number: told.append(number)), 0, 0, 0])      # the function, its importance, its place in a list
        g.call('HalRegisterShutdownNotification', record, 1)
    g.call('HalRegisterShutdownNotification', record, 0)
    g.call('HalReturnToFirmware', 2)
    g.expect('the console does not restart', g.restarts)
    g.expect(f'told were {told}', told == [2])


@run
def not_here(g):
    """A call that makes no sense on a PC says so in the log, and the library gets an answer with which it goes on."""
    for name, arguments, result, said in (('XeLoadSection', [0], NO_SUCH_REQUEST, 'a section of the program is loaded'),
                                          ('RaiseException', [0xe0000001, 0, 0, 0], 0, 'exception e0000001 is raised, and nobody handles it')):
        before = len(g.log)
        g.expect(f'{name} has another answer', g.call(name, *arguments) == result)
        g.expect(f'{name} says nothing', ('note', said) in g.log[before:])


TESTS = Runs(None, RUNS, BaseConsole)                  # test_pc_steps.py plays them
