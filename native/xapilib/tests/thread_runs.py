"""Runs of the base library: threads, what they wait for, and exceptions."""
from base_console import EXISTS, FAILED, FOREVER, last_error, run

SECONDS = 1000                                         # milliseconds
TIMEOUT, ABANDONED = 0x102, 0x80                       # answers of a wait
SUSPENDED = 4                                          # a thread that waits for ResumeThread
NOT_OWNER, TOO_MANY, NOT_A_HANDLE = 288, 298, 6
ONE_PLAYER = 1                                         # numbers of functions of the game, see Game.function


def new_thread(g, start, parameter=0, flags=0):
    """Starts a thread. Returns its handle and its number."""
    number = g.place([0])
    handle = g.call('CreateThread', 0, 0, start, parameter, flags, number)
    return handle, g.memory.read32(number)


@run
def threads(g):
    """Two threads play ball with two events, and the first thread of the game waits until both have ended."""
    ball = [g.call('CreateEventA', 0, 0, 0, 0) for _ in range(2)]
    court = g.place([0])

    def player(me):
        for _ in range(3):
            yield 'WaitForSingleObject', ball[me], FOREVER
            g.memory.write32(court, g.memory.read32(court) * 3 + me + 1)
            yield 'SetEvent', ball[1 - me]
        return 10 + me
    start = g.function(ONE_PLAYER, player)
    (one, _), (two, _) = new_thread(g, start, 0), new_thread(g, start, 1)
    g.call('SetEvent', ball[0])
    g.expect('they do not end', g.call('WaitForMultipleObjects', 2, g.place([one, two]), 1, 10 * SECONDS) == 0)
    g.expect('they have not taken turns', g.memory.read32(court) == int('121212', 3))
    g.expect('they cannot be closed', g.call('CloseHandle', one) == 1 and g.call('CloseHandle', two) == 1)


@run
def thread_of_its_own(g):
    """A thread starts later, sleeps, has an error of its own, and the game is told when it begins and ends."""
    seen = []

    def told(begins):
        seen.append(begins)

    def work(parameter):
        me = yield 'GetCurrentThreadId',
        yield 'SetLastError', parameter
        yield 'Sleep', 20
        seen.append(((yield 'GetLastError',), me))
        yield 'SetThreadPriority', handle, 15
        yield 'SwitchToThread',
    record = g.place([0, 0, g.function(2, told)])
    g.call('XRegisterThreadNotifyRoutine', record, 1)
    handle, number = new_thread(g, g.function(1, work), 77, SUSPENDED)
    g.call('SetLastError', 5)
    g.wait(100)
    g.expect('it has begun', not seen)
    g.expect('its priority cannot be set', g.call('SetThreadPriority', handle, 1) == 1)
    g.expect('it was not suspended once', g.call('ResumeThread', handle) == 1)
    g.expect('it has ended', g.call('WaitForSingleObject', handle, 10) == TIMEOUT)
    g.expect('it sleeps too long', g.call('WaitForSingleObject', handle, 15) == 0)
    g.expect(f'the game has seen {seen}', seen == [1, (77, number), 0] and last_error(g) == 5)
    g.expect('it has a number of the first thread', number != g.call('GetCurrentThreadId'))
    g.call('XRegisterThreadNotifyRoutine', record, 0)
    new_thread(g, g.function(3, lambda _: 0))
    g.wait(10)
    g.expect('the game was told again', len(seen) == 3)
    g.expect('there is another thread', g.call('SwitchToThread') == 0)
    g.call('XSaveFloatingPointStateForDpc')
    g.call('XRestoreFloatingPointStateForDpc')


@run
def events(g):
    """Events that stay set and such that let only one thread go on, by handle and by name."""
    stays, once = g.call('CreateEventA', 0, 1, 0, 'stays'), g.call('CreateEventA', 0, 0, 1, 0)
    g.expect('it was there', last_error(g) == 0)
    g.expect('it is set', g.call('WaitForSingleObject', stays, 0) == TIMEOUT)
    g.expect('it is not set', g.call('WaitForSingleObject', once, 0) == 0 and g.call('WaitForSingleObject', once, 5) == TIMEOUT)
    again = g.call('CreateEventA', 0, 1, 0, 'stays')
    g.expect('it was not there', again not in (0, stays) and last_error(g) == EXISTS)
    g.call('SetEvent', again)
    g.expect('both handles are not one event', [g.call('WaitForSingleObjectEx', stays, 0, 0) for _ in range(2)] == [0, 0])
    copy = g.place([0])
    g.expect('no second handle', g.call('DuplicateHandle', FAILED, once, FAILED, copy, 0, 0, 2) == 1)
    copy = g.memory.read32(copy)
    both = g.place([once, stays])
    g.expect('the second one is not set', g.call('WaitForMultipleObjects', 2, both, 0, 0) == 1)
    g.expect('both are set', g.call('WaitForMultipleObjects', 2, both, 1, 10) == TIMEOUT)
    g.call('SetEvent', copy)
    g.expect('one is not set', g.call('WaitForMultipleObjectsEx', 2, both, 1, FOREVER, 0) == 0)
    for handle in (stays, once, again, copy):
        g.expect('it cannot be closed', g.call('CloseHandle', handle) == 1)
    g.expect('a closed event can be set', g.call('SetEvent', stays) == 0 and last_error(g) == NOT_A_HANDLE)
    g.expect('a closed event can be waited for', g.call('WaitForSingleObject', stays, 0) == FAILED)
    g.expect('its name is still known', g.call('CreateEventA', 0, 1, 0, 'stays') != 0 and last_error(g) == 0)


@run
def semaphores(g):
    """Four threads share two places."""
    places, inside, most = g.call('CreateSemaphoreA', 0, 2, 2, 0), [], []

    def visitor(me):
        yield 'WaitForSingleObject', places, FOREVER
        inside.append(me)
        most.append(len(inside))
        yield 'Sleep', 10 * me
        inside.remove(me)
        yield 'ReleaseSemaphore', places, 1, 0
    start = g.function(1, visitor)
    handles = [new_thread(g, start, me)[0] for me in range(1, 5)]
    g.expect('not all have come', g.call('WaitForMultipleObjects', 4, g.place(handles), 1, SECONDS) == 0 and len(most) == 4)
    g.expect('more were inside than there are places', max(most) == 2)
    g.expect('there are more places', g.call('ReleaseSemaphore', places, 1, 0) == 0 and last_error(g) == TOO_MANY)
    before = g.place([99])
    g.call('WaitForSingleObject', places, 0)
    g.expect('how many were free', g.call('ReleaseSemaphore', places, 1, before) == 1 and g.memory.read32(before) == 1)
    g.expect('a semaphore for nobody', g.call('CreateSemaphoreA', 0, 1, 0, 0) == 0)
    named = g.call('CreateSemaphoreA', 0, 1, 1, 'places')
    g.expect('it was there', last_error(g) == 0)
    again = g.call('CreateSemaphoreA', 0, 0, 5, 'places')
    g.expect('it was not there', again not in (0, named) and last_error(g) == EXISTS)
    g.expect('both handles are not one semaphore', g.call('WaitForSingleObject', again, 0) == 0 and g.call('WaitForSingleObject', named, 0) == TIMEOUT)


@run
def mutexes(g):
    """A mutex belongs to one thread, which can take it several times. If that thread ends without giving it back, the next one is told."""
    mutex = g.call('CreateMutexA', 0, 1, 'mine')
    g.expect('it is not mine', g.call('WaitForSingleObject', mutex, 0) == 0)
    answers = []

    def other(parameter):
        answers.append((yield 'WaitForSingleObject', mutex, 5))
        answers.append((yield 'ReleaseMutex', mutex))
        answers.append((yield 'GetLastError',))
        answers.append((yield 'WaitForSingleObject', mutex, FOREVER))
    thread, _ = new_thread(g, g.function(1, other))
    g.wait(20)
    g.expect(f'the other thread was told {answers}', answers == [TIMEOUT, 0, NOT_OWNER])
    g.expect('it was given back at once', g.call('ReleaseMutex', mutex) == 1 and not g.wait(5) and len(answers) == 3)
    g.expect('it cannot be given back twice', g.call('ReleaseMutex', mutex) == 1)
    g.expect('the other thread does not end', g.call('WaitForSingleObject', thread, SECONDS) == 0 and answers[3:] == [0])
    g.expect('nobody says that its owner has ended', g.call('WaitForSingleObject', mutex, 0) == ABANDONED)
    g.expect('it is new', g.call('CreateMutexA', 0, 0, 'mine') != 0 and last_error(g) == EXISTS)


@run
def sleep(g):
    """Threads sleep for different times and wake in that order."""
    order = []

    def sleeper(milliseconds):
        yield 'SleepEx', milliseconds, 1
        order.append(milliseconds)
    start = g.function(1, sleeper)
    for milliseconds in (30, 10, 50, 20, 0):
        new_thread(g, start, milliseconds)
    before = g.call('GetTickCount')
    g.call('Sleep', 40)
    g.expect('the time', g.call('GetTickCount') - before == 40)
    g.expect(f'they woke in the order {order}', order == [0, 10, 20, 30])
    g.wait(20)
    g.expect('one sleeps on', order[-1] == 50)


@run
def no_more_threads(g):
    """The kernel has no memory for another thread."""
    g.kernel.rooms = 0
    g.expect('there is one', g.call('CreateThread', 0, 0, g.function(1, lambda _: 0), 0, 0, 0) == 0 and last_error(g) == 8)


@run
def exceptions(g):
    """The game raises exceptions, and its filter says what becomes of those that nobody handles."""
    g.call('RaiseException', 0xe0000001, 0, 2, g.place([7, 8]))
    g.call('RaiseException', 0xe0000002, 1, 0, 0)
    g.call('RaiseException', 0xe0000003, 0xff, 20, g.place(range(20)))
    pointers = g.place([1, 2])
    g.expect('somebody goes on', g.call('UnhandledExceptionFilter', pointers) == 0)
    answers = [0, 1, -1]
    ours = g.function(1, lambda _: answers.pop(0))
    g.expect('there was a filter', g.call('SetUnhandledExceptionFilter', ours) == 0)
    told = [g.call('UnhandledExceptionFilter', pointers) for _ in range(3)]
    g.expect(f'the answers are {told}', told == [0, 0, FAILED])
    g.expect('it was another filter', g.call('SetUnhandledExceptionFilter', 0) == ours)
    g.call('OutputDebugStringA', 'a line for the debugger\n')
