"""A made-up kernel for the libraries that need one: the list of what a port has to give. Each method that begins with a capital letter stands for the
function with its name and says what that has to do. It gets the arguments as whole numbers and returns what the function returns. The same kernel serves the
original and the library built for a PC, so both see the same time, the same addresses and the same answers.

One thread runs at a time, until it waits for something. When none can run, the time passes: a tick of a millisecond after the other, each with what the
hardware and the timers do in it. Deferred procedures run on the stack of the thread that stopped last."""
import inspect
import struct

import status
from beside import BEHIND_FS
from console_memory import GAME, HEAP, PHYSICAL, PROCESSOR, STACK_SIZE, STACKS
from kernel_records import DPC_KIND, DPC_ROUTINE, DPC_WAITS, INSERTED, LOCK_COUNT, LOCK_OWNER, MUTANT_OWNER, STATE, TIMER_DPC, TIMER_DUE

PAGE = 0x1000
MILLISECOND = 10000                                    # the kernel counts in 100 nanoseconds
START = 127_000_000_000_000_000                        # the time at the start of each run, from 1601 on: in 2003
PASSIVE_LEVEL, DISPATCH_LEVEL = 0, 2                   # interrupt levels: of a thread, and of deferred procedures
# where the libraries themselves look for these
IRQL, CURRENT_THREAD, IN_DEFERRED_CALL = (PROCESSOR[0] + BEHIND_FS[name] for name in ('g_interrupt_level', 'g_running_thread', 'g_in_deferred_call'))
FREE, FIRST = 0xcd, 0x10                               # new memory is full of the first number, so that nobody can count on zeros; and its alignment
OBJECT_SIZE = 0x10                                     # bytes of the record with which each object begins that a thread can wait for
SYNCHRONIZATION_EVENT, MUTANT, SEMAPHORE, TIMER, SYNCHRONIZATION_TIMER = 1, 2, 5, 8, 9      # kinds of objects; 0 is an event that stays set
# the variables of the kernel that libraries read, and what each holds: they lie behind the record of the processor
DATA = {'XboxHardwareInfo': PROCESSOR[0] + 0x400,      # flags of the hardware, a dword; then the revisions of its two chips, a byte each
        'PsThreadObjectType': PROCESSOR[0] + 0x420,    # only its address counts: it stands for threads in ObReferenceObjectByHandle
        'KeTickCount': PROCESSOR[0] + 0x430,           # milliseconds since the start
        'XboxHDKey': PROCESSOR[0] + 0x460,             # three keys, made up here: of this console's disk,
        'XboxSignatureKey': PROCESSOR[0] + 0x470,      # of the title for what it signs,
        'XboxAlternateSignatureKeys': PROCESSOR[0] + 0x500,      # and of 16 other titles whose data it may use
        'g_processor': PROCESSOR[0] + 0xc00}           # not a variable of the kernel but its block for the processor, which fs:[0x20] leads to
IN_CX_AND_DX = {'KfLowerIrql', 'ObfDereferenceObject'}      # get their arguments in ecx and edx

# marks of parameters: the address of a text, of which the list of a run has the text itself; and a number of 8 bits, which has anything in the others
TEXT, BYTE = 'text', 'byte'


class Trouble(Exception):
    """The run cannot go on."""


class Blocked:
    """What a function returns that lets its thread wait."""


class Thread:
    def __init__(self, number, record):
        self.number, self.record = number, record
        self.waiting = ()                              # addresses of the objects for which it waits
        self.all = False                               # it needs all of them, and not only one
        self.until_true = None                         # or it waits for this function to become true
        self.until = None                              # when it stops waiting, None = never
        self.finish = None                             # makes the answer of what the wait has brought
        self.is_waiting = False
        self.irql = PASSIVE_LEVEL
        self.first = None                              # of a thread that has not run yet: the function and its arguments
        self.steps = []                                # the functions of the game that run on it, as generators, see runs.py
        self.storage = 0                               # bytes that it has for variables of its own
        self.suspended = 0


class SystemKernel:
    """console: runs the library (runs.py), and has its `side` and the made-up `hardware`. tell: gets an entry for each call. setup: what the run wants to be
    different, the words in the parentheses of its @run; the classes that go on with this one say which there are."""
    Blocked = Blocked()
    also = ()                                          # methods with small letters that stand for functions, too
    # the names of two records of a driver for disks: what it reads of a request, and what it keeps behind each of its device objects
    stack_record, extension_record = '_IO_STACK_LOCATION', None
    caller_takes_off = ()                              # functions with the convention of C: who calls them takes the arguments off the stack again

    def __init__(self, console, tell, **setup):
        self.console, self.tell, self.setup = console, tell, setup
        self.memory = console.side.memory
        self.now = START
        self.blocks = {}                               # address -> size, of all memory that is given out
        self.highest = {'heap': HEAP[0], 'physical': PHYSICAL[0] + PAGE}
        self.rooms = None                              # how many times there still is memory, None = always
        self.deferred = []                             # deferred procedures that are to run: (record, first argument, second one)
        self.timers = {}                               # address -> (when it runs out, number that keeps equal ones in order)
        self.count = self.numbers = 0
        self.handles = {}                              # handle -> address of the object
        self.things = {}                               # address of an object -> what else is known of it
        self.later = []                                # (time, function) of what the disks do later
        self.threads = [Thread(0, self.new_block(0x140, bytes([6]) + bytes(0x13f)))]
        self.running = self.threads[0]
        self.memory.write32(CURRENT_THREAD, self.running.record)
        self.memory.write32(PROCESSOR[0] + 0x1c, PROCESSOR[0])
        self.memory.write32(PROCESSOR[0] + 0x20, DATA['g_processor'])
        self.memory.write8(IRQL, PASSIVE_LEVEL)
        self.memory.write(DATA['XboxHardwareInfo'], struct.pack('<IBBBB', 0, 0xa3, 0xd4, 0, 0))

    # ---- which function gets what: for emulated_side.py and runs.py

    @classmethod
    def names_and_counts(cls):
        """The functions, with how many arguments each has."""
        return {name: len(inspect.signature(function).parameters) - 1 for name, function in inspect.getmembers(cls, inspect.isfunction)
                if name[0].isupper() or name in cls.also}

    @classmethod
    def marks(cls):
        """The marks of the parameters of these functions: name -> TEXT, BYTE or something else for each."""
        return {name: [parameter.annotation for parameter in list(inspect.signature(getattr(cls, name)).parameters.values())[1:]]
                for name in cls.names_and_counts()}

    # ---- memory

    def new_block(self, size, data=None, where='heap', alignment=FIRST, between=None):
        """Gives out the lowest free memory that is large enough, with `between` only from there: two addresses. Returns 0 if there is none."""
        if self.rooms is not None:
            self.rooms -= 1
            if self.rooms < 0:
                return 0
        first, end = (HEAP[0], GAME) if where == 'heap' else (PHYSICAL[0] + PAGE, sum(PHYSICAL))
        if between:
            first, end = max(first, between[0]), min(end, between[1])
        place = (first + alignment - 1) // alignment * alignment
        for block in sorted(self.blocks):
            if block + self.blocks[block] > first and block < end:
                if place + size <= block:
                    break
                place = (block + max(self.blocks[block], 1) + alignment - 1) // alignment * alignment
        if place + size > end:
            if between:
                return 0
            raise Trouble(f'the memory of the console is full, {size} bytes more were wanted')
        self.memory.claim(place, size)
        self.memory.write(place, bytes([FREE]) * size if data is None else data)
        self.blocks[place] = size
        self.highest[where] = max(self.highest[where], place + size)
        return place

    def store(self, address, value):
        """Writes a number to where the library wants it, if that is not 0."""
        if address:
            self.memory.write32(address, value)

    def store_words(self, address, *values):
        """Writes numbers one after the other."""
        self.memory.write(address, struct.pack(f'<{len(values)}I', *(value & 0xffffffff for value in values)))

    def free(self, address):
        """Takes memory back. What was not given out is noted, not forgiven: the native library would do it alone."""
        if self.blocks.pop(address, None) is None:
            self.tell(('note', f'memory is given back that was not taken: {address:08x}'))

    def MmSetAddressProtect(self, address, size, protection):
        """Changes that for some pages."""

    # ---- interrupt levels and deferred procedures

    def serve_interrupts(self):
        """A chip asks for the processor: calls the routine of each interrupt, and then the deferred procedures that it leaves."""
        for interrupt, routine, context in self.interrupts:
            self.count += 1
            self.at_level(DEVICE_LEVEL, routine, interrupt, context)
        self.run_deferred()

    def set_irql(self, level):
        """Sets the interrupt level of the running thread. Returns the old one."""
        old = self.running.irql
        self.running.irql = level
        self.memory.write8(IRQL, level)
        return old

    def KeRaiseIrqlToDpcLevel(self):
        """From now on neither another thread nor a deferred procedure comes between. Returns the old level."""
        return self.set_irql(DISPATCH_LEVEL)

    def KfLowerIrql(self, level: BYTE):
        """Goes back to a lower level. What has waited for that runs now."""
        self.set_irql(level)
        self.run_deferred()

    def KeInitializeDpc(self, call, routine, context):
        """Fills in the kernel's record of a deferred procedure: what a timer leaves for later."""
        self.memory.write32(call, DPC_KIND)
        self.memory.write(call + DPC_ROUTINE, struct.pack('<II', routine, context))

    def KeInsertQueueDpc(self, call, first, second):
        """Has a deferred procedure run as soon as the level allows. Returns 0 if it waits for that already."""
        if self.memory.read8(call + DPC_WAITS):
            return 0
        self.memory.write8(call + DPC_WAITS, 1)
        self.deferred.append((call, first, second))
        self.run_deferred()
        return 1

    def run_deferred(self):
        """Runs the deferred procedures that wait, unless the level forbids it."""
        while self.deferred and self.running.irql < DISPATCH_LEVEL:
            call, first, second = self.deferred.pop(0)
            self.memory.write8(call + DPC_WAITS, 0)
            routine, context = self.memory.words(call + DPC_ROUTINE, 2)
            self.memory.write32(IN_DEFERRED_CALL, 1)
            self.at_level(DISPATCH_LEVEL, routine, call, context, first, second)
            self.memory.write32(IN_DEFERRED_CALL, 0)

    def at_level(self, level, routine, *arguments):
        """Calls a function of the library at an interrupt level. Returns its result."""
        old = self.set_irql(level)
        result = self.console.invoke(routine, *arguments)
        self.set_irql(old)
        return result

    # ---- time

    def pass_time(self):
        """Lets a millisecond pass, or if no hardware does anything by itself, as many as it takes until something happens."""
        self.now += MILLISECOND
        if not self.console.hardware.works:
            times = [due for due, _ in self.timers.values()] + [time for time, _ in self.later]
            times += [thread.until for thread in self.threads if thread.is_waiting and thread.until is not None]
            if times:
                self.now += max(-(-(min(times) - self.now) // MILLISECOND), 0) * MILLISECOND
        self.memory.write32(DATA['KeTickCount'], (self.now - START) // MILLISECOND)
        before = self.count
        for time, function in [entry for entry in self.later if entry[0] <= self.now]:
            self.later.remove((time, function))
            self.count += 1
            function()
        self.console.hardware.frame()
        self.run_deferred()
        for due, _, timer in sorted((due, order, timer) for timer, (due, order) in self.timers.items() if due <= self.now):
            if self.timers.get(timer, (None,))[0] == due:              # one of the others may have stopped it
                self.count += 1
                self.timer_runs_out(timer)
        if self.count != before:
            self.console.note_changes()

    def timer_runs_out(self, timer):
        """Signals a timer, starts it anew if it has a period, and has its deferred procedure run."""
        del self.timers[timer]
        self.memory.write8(timer + INSERTED, 0)
        self.memory.write32(timer + STATE, 1)
        call, period = self.memory.words(timer + TIMER_DPC, 2)
        if period:
            self.start_timer(timer, self.now + period * MILLISECOND)
        if call:
            self.KeInsertQueueDpc(call, self.now & 0xffffffff, self.now >> 32)

    def start_timer(self, timer, due):
        """Has a timer run out at a time."""
        self.count += 1
        self.timers[timer] = due, self.count
        self.memory.write8(timer + INSERTED, 1)

    def KeInitializeTimerEx(self, timer, kind):
        """Fills in the kernel's record of a timer. Kind 0 stays signaled when it has run out, 1 until one thread has seen it."""
        self.memory.write(timer, struct.pack('<BBBBIII', TIMER + (kind & 1), 0, 0xa, 0, 0, timer + 8, timer + 8) + bytes(0x18))

    def KeSetTimer(self, timer, low, high, call):
        """Starts a timer, or starts it anew. The time is in 100 ns: below 0 from now on, else the time itself. When it runs out the deferred procedure `call`
        runs, if there is one. Returns whether the timer was running."""
        was_running = timer in self.timers
        due = struct.unpack('<q', struct.pack('<II', low, high))[0]
        due = self.now - due if due < 0 else due
        self.memory.write32(timer + STATE, 0)
        self.memory.write(timer + TIMER_DUE, struct.pack('<Q', due))
        self.memory.write(timer + TIMER_DPC, struct.pack('<II', call, 0))
        self.start_timer(timer, due)
        return int(was_running)

    def KeCancelTimer(self, timer):
        """Stops a timer. Returns whether it was running."""
        self.memory.write8(timer + INSERTED, 0)
        return int(self.timers.pop(timer, None) is not None)

    def KeQuerySystemTime(self, time):
        """The time in 100 ns since 1601, 64 bits."""
        self.memory.write(time, struct.pack('<Q', self.now))

    # ---- waiting

    def wait_for(self, objects, until, finish=lambda place: place, all_of_them=False):
        """The running thread waits until one of these objects is signaled, or all of them. Its function then returns what `finish` makes of the place of
        the object, or of status.TIMEOUT."""
        thread = self.running
        if thread.irql >= DISPATCH_LEVEL:
            raise Trouble('a thread waits at an interrupt level where it may not')
        thread.waiting, thread.all, thread.until, thread.finish, thread.is_waiting = tuple(objects), all_of_them, until, finish, True
        return self.Blocked

    def is_signaled(self, thing):
        """Whether the running thread could go on if it waited for this object."""
        kind = self.memory.read8(thing) & 0x7f
        if kind == MUTANT:                             # a mutex: free, or mine already
            return self.memory.read32(thing + STATE) == 1 or self.memory.read32(thing + MUTANT_OWNER) == self.running.record
        return struct.unpack('<i', self.memory.read(thing + STATE, 4))[0] > 0

    def take(self, thing):
        """A thread has waited for this object: some kinds are only for one."""
        kind = self.memory.read8(thing)
        if kind in (SYNCHRONIZATION_EVENT, SYNCHRONIZATION_TIMER):
            self.memory.write32(thing + STATE, 0)
        elif kind in (MUTANT, SEMAPHORE):
            self.memory.write32(thing + STATE, self.memory.read32(thing + STATE) - 1)
            if kind == MUTANT:
                self.memory.write32(thing + MUTANT_OWNER, self.running.record)

    def outcome(self, thread):
        """What the wait of a thread has brought, or None if it goes on."""
        if thread.until_true and thread.until_true():
            thread.until_true = None
            return 0
        signaled = [place for place, thing in enumerate(thread.waiting) if self.is_signaled(thing)]
        if thread.waiting and (len(signaled) == len(thread.waiting) if thread.all else signaled):
            for place in signaled if thread.all else signaled[:1]:
                self.take(thread.waiting[place])
            return 0 if thread.all else signaled[0]
        if thread.until is not None and thread.until <= self.now:
            return status.TIMEOUT
        return None

    def next_thread(self):
        """Finds the thread that goes on now, and lets the time pass until there is one. Returns the thread, and what its function returns."""
        for _ in range(600_000):
            for thread in self.threads:
                if thread.first and not thread.suspended:
                    return self.change_to(thread), None
                if thread.is_waiting:
                    before, self.running = self.running, thread
                    place = self.outcome(thread)
                    self.running = before
                    if place is not None:
                        # who has gone on comes last from now on, so that all get their turn
                        self.threads.remove(thread)
                        self.threads.append(thread)
                        thread.is_waiting = False
                        self.change_to(thread)
                        return thread, thread.finish(place)
            self.pass_time()
        raise Trouble('the library waits for something that never comes')

    def change_to(self, thread):
        """Makes a thread the running one, also in the kernel's record of the processor. Returns it."""
        self.running = thread
        self.memory.write32(CURRENT_THREAD, thread.record)
        self.memory.write32(PROCESSOR[0] + 4, STACKS[0] + (thread.number + 1) * STACK_SIZE)      # the variables of the thread end here
        self.memory.write8(IRQL, thread.irql)
        return thread

    def deadline(self, limit):
        """When a wait ends whose limit stands at this address, None = never."""
        if limit == 0:
            return None
        time = struct.unpack('<q', self.console.side.read(limit, 8))[0]
        return self.now - time if time <= 0 else time

    def KeDelayExecutionThread(self, mode: BYTE, alertable: BYTE, time):
        """The thread sleeps for this time."""
        return self.wait_for([], self.deadline(time), lambda place: status.SUCCESS)

    def RtlEnterCriticalSection(self, section):
        """Takes a lock, as often as the thread wants. Waits if another thread has it."""
        thread = self.running

        def is_free():
            return self.memory.read32(section + LOCK_OWNER) in (0, thread.record)

        def take(_=0):
            count, recursion, _ = self.memory.words(section + LOCK_COUNT, 3)
            self.memory.write(section + LOCK_COUNT, struct.pack('<III', count + 1 & 0xffffffff, recursion + 1, thread.record))
        if is_free():
            return take()
        thread.until_true = is_free
        return self.wait_for([], None, take)

    def RtlInitializeCriticalSection(self, section):
        """Makes a lock that nobody has."""
        self.memory.write(section, struct.pack('<BBBBIIIIII', 1, 0, 4, 0, 0, section + 8, section + 8, 0xffffffff, 0, 0))

    def RtlLeaveCriticalSection(self, section):
        """Gives it back once."""
        count, recursion, owner = self.memory.words(section + LOCK_COUNT, 3)
        self.memory.write(section + LOCK_COUNT, struct.pack('<III', count - 1 & 0xffffffff, recursion - 1, owner if recursion > 1 else 0))

    # ---- objects behind handles

    def new_record(self, kind, state, size=OBJECT_SIZE):
        """Makes the kernel's record of an object for which threads can wait."""
        record = self.new_block(size, bytes(size))
        self.memory.write(record, struct.pack('<BBBBIII', kind, 0, size // 4, 0, state & 0xffffffff, record + 8, record + 8))
        return record

    def handle_for(self, record):
        """A new number for an object."""
        handle = 0x100 + 4 * self.numbers
        self.numbers += 1
        self.handles[handle] = record
        return handle

    def ObfDereferenceObject(self, thing):
        """The object is not needed any more."""

    # ---- disks: a driver makes a device object, and gets requests (IRPs) for it

    def string(self, address):
        """The text of a counted string."""
        length, _, buffer = struct.unpack('<HHI', self.console.side.read(address, 8))
        return self.console.side.read(buffer, length) if length else b''

    # ---- the game

    def XMemAlloc(self, size, attributes):
        """Memory for a library. The attributes say which one asks, and what kind of memory it wants."""
        return self.new_block(size)

    def XMemFree(self, address, attributes):
        """Gives it back."""
        self.free(address)

    # ---- texts and errors

    def RtlInitAnsiString(self, string, text: TEXT):
        """Makes a counted string of a text with a 0 at its end: length, room, address."""
        size = len(self.console.side.text(text)) if text else 0
        self.memory.write(string, struct.pack('<HHI', size, size + 1 if text else 0, text))

    def RtlNtStatusToDosError(self, number):
        """The Win32 error for a status of the kernel."""
        return status.ERRORS.get(number, status.ANY_OTHER)
