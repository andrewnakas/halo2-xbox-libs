"""A made-up kernel for the libraries that need one: the list of what a port has to give. Each method that begins with a capital letter stands for the
function with its name and says what that has to do. It gets the arguments as whole numbers and returns what the function returns. The same kernel serves the
original and the library built for a PC, so both see the same time, the same addresses and the same answers.

One thread runs at a time, until it waits for something. When none can run, the time passes: a tick of a millisecond after the other, each with what the
chips and the timers do in it. Interrupts and deferred procedures run on the stack of the thread that stopped last."""
import inspect
import struct

import status
from beside import BEHIND_FS
from console_memory import GAME, HEAP, PHYSICAL, PROCESSOR, STACK_SIZE, STACKS
from kernel_records import (DEVICE_BUSY, DEVICE_DRIVER, DEVICE_EXTENSION, DEVICE_FLAGS, DEVICE_REQUEST, DEVICE_SIZE, DEVICE_STACK, DEVICE_TYPE, DPC_KIND,
                            DPC_ROUTINE, DPC_WAITS, DRIVER_FUNCTIONS, DRIVER_START, INSERTED, INTERRUPT_CONNECTED, IRP_BUFFER, IRP_EVENT, IRP_SIZE, IRP_STACK,
                            IRP_STACK_COUNT, IRP_STATUS, LOCK_COUNT, LOCK_OWNER, MUTANT_OWNER, STACK_LOCATION_SIZE, STATE, TIMER_DPC, TIMER_DUE)

PAGE = 0x1000
MILLISECOND = 10000                                    # the kernel counts in 100 nanoseconds
START = 127_000_000_000_000_000                        # the time at the start of each run, from 1601 on: in 2003
PASSIVE_LEVEL, DISPATCH_LEVEL, DEVICE_LEVEL = 0, 2, 12     # interrupt levels: of a thread, of deferred procedures, of the chip
DEVICE_CONTROL = 0xa                                   # a kind of request for a driver: IRP_MJ_DEVICE_CONTROL
IRQL, CURRENT_THREAD, IN_DEFERRED_CALL = (PROCESSOR[0] + BEHIND_FS[name] for name in ('g_interrupt_level', 'g_running_thread', 'g_in_deferred_call'))
FREE, FIRST = 0xcd, 0x10                               # new memory is full of the first number, so that nobody can count on zeros; and its alignment
OBJECT_SIZE = 0x10                                     # bytes of the record with which each object begins that a thread can wait for
SYNCHRONIZATION_EVENT, MUTANT, SEMAPHORE, TIMER, SYNCHRONIZATION_TIMER = 1, 2, 5, 8, 9      # kinds of objects; 0 is an event that stays set
# the variables of the kernel that libraries read, and what each holds: they lie behind the record of the processor
DATA = {'XboxHardwareInfo': PROCESSOR[0] + 0x400,      # flags of the hardware, a dword, 1 = a hub is built in; then the revisions of its two chips, a byte each
        'ExEventObjectType': PROCESSOR[0] + 0x410,     # only its address counts: it stands for events in ObReferenceObjectByHandle
        'PsThreadObjectType': PROCESSOR[0] + 0x420,    # the same for threads
        'KeTickCount': PROCESSOR[0] + 0x430,           # milliseconds since the start
        'HalDiskCachePartitionCount': PROCESSOR[0] + 0x434,      # how many partitions the disk has for temporary files
        'LaunchDataPage': PROCESSOR[0] + 0x438,        # address of the page that outlives a restart, or 0
        'XboxKrnlVersion': PROCESSOR[0] + 0x440,       # four numbers of 16 bits; the third one is the build
        'XeImageFileName': PROCESSOR[0] + 0x450,       # a counted string: the path of the running program
        'XboxHDKey': PROCESSOR[0] + 0x460,             # three keys, made up here: of this console's disk,
        'XboxSignatureKey': PROCESSOR[0] + 0x470,      # of the title for what it signs,
        'XboxAlternateSignatureKeys': PROCESSOR[0] + 0x500,      # and of 16 other titles whose data it may use
        'IdexChannelObject': PROCESSOR[0] + 0x600,     # the kernel's record of the disk's channel
        'g_processor': PROCESSOR[0] + 0xc00}           # not a variable of the kernel but its block for the processor, which fs:[0x20] leads to
IN_CX_AND_DX = {'KfRaiseIrql', 'KfLowerIrql', 'ObfDereferenceObject', 'IofCompleteRequest'}      # get their arguments in ecx and edx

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
    """console: runs the library (runs.py), and has its `side` and the made-up `hardware`. tell: gets an entry for each call. setup: `flags` and `revision` of
    the hardware, see DATA; `protection`: what MmQueryAddressProtect says of all memory."""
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
        self.locks = {}                                # page -> how many times it is locked
        self.interrupts = []                           # (record, routine, context) of those that are connected
        self.deferred = []                             # deferred procedures that are to run: (record, first argument, second one)
        self.timers = {}                               # address -> (when it runs out, number that keeps equal ones in order)
        self.count = self.numbers = 0
        self.handles = {}                              # handle -> address of the object
        self.things = {}                               # address of an object -> what else is known of it
        self.later = []                                # (time, function) of what the disks and others do later
        self.queues = {}                               # device -> requests that wait for their turn
        self.names = {}                                # name -> device
        self.shutdown = []                             # what is to be called before the console restarts
        self.shuts_down = False
        self.threads = [Thread(0, self.new_block(0x140, bytes([6]) + bytes(0x13f)))]
        self.running = self.threads[0]
        self.memory.write32(CURRENT_THREAD, self.running.record)
        self.memory.write32(PROCESSOR[0] + 0x1c, PROCESSOR[0])
        self.memory.write32(PROCESSOR[0] + 0x20, DATA['g_processor'])
        self.memory.write8(IRQL, PASSIVE_LEVEL)
        self.memory.write(DATA['XboxHardwareInfo'], struct.pack('<IBBBB', setup.get('flags', 0), 0xa3, setup.get('revision', 0xd4), 0, 0))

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

    def has_room(self):
        """Whether there still is memory for one more piece, see `rooms`. Each time counts."""
        if self.rooms is None:
            return True
        self.rooms -= 1
        return self.rooms >= 0

    def new_block(self, size, data=None, where='heap', alignment=FIRST, between=None):
        """Gives out the lowest free memory that is large enough, with `between` only from there: two addresses. Returns 0 if there is none."""
        if not self.has_room():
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

    def ExAllocatePoolWithTag(self, size, tag):
        """Memory for the system. The tag says whose it is. Returns 0 if there is none."""
        return self.new_block(size)

    def ExFreePool(self, address):
        """Gives it back."""
        self.free(address)

    def MmAllocateContiguousMemory(self, size):
        """Memory in one piece, also as the chips see it. Whole pages."""
        return self.new_block((size + PAGE - 1) // PAGE * PAGE, where='physical', alignment=PAGE)

    def physical(self, address):
        """The address that a chip knows a byte by. Memory of MmAllocateContiguousMemory lies there in one piece, all other memory does not."""
        return self.memory.physical(address)

    def virtual(self, address):
        """The other way round."""
        return self.memory.virtual(address)

    def MmGetPhysicalAddress(self, address):
        """The address that a chip knows this byte by. It holds up to the end of the page."""
        return self.physical(address)

    def lock(self, page, unlock):
        """Counts how often a page is locked, by its number."""
        self.locks[page] = self.locks.get(page, 0) + (-1 if unlock else 1)
        if self.locks[page] < 0:
            self.tell(('note', f'the page {self.console.side.sameness.value(page << 12):08x} is unlocked once too often'))
        if self.locks[page] <= 0:
            del self.locks[page]

    def MmLockUnlockBufferPages(self, address, size, unlock: BYTE):
        """Keeps the pages of a buffer where they are as long as a chip uses it, or no longer. Pages can be locked more than once."""
        address = self.memory.address(address)
        for page in range(address >> 12, (address + size - 1 >> 12) + 1):
            self.lock(page, unlock)

    def MmLockUnlockPhysicalPage(self, address, unlock: BYTE):
        """The same for one page, by its physical address."""
        self.lock(self.memory.address(self.virtual(address)) >> 12, unlock)

    def MmQueryAddressProtect(self, address):
        """What may be done with the page: 4 = PAGE_READWRITE."""
        return self.setup.get('protection', 4)

    def MmSetAddressProtect(self, address, size, protection):
        """Changes that for some pages."""

    # ---- interrupts, their levels, and deferred procedures

    def HalGetInterruptVector(self, line, level):
        """The number of an interrupt line for KeInitializeInterrupt. `level` gets the interrupt level, a byte."""
        self.memory.write(level, bytes([DEVICE_LEVEL]))
        return 0x30 + line

    def KeInitializeInterrupt(self, interrupt, routine, context, vector, level: BYTE, mode, shared: BYTE):
        """Fills in the kernel's record of an interrupt: `routine` is called with it and with `context`, at this level."""
        self.memory.write(interrupt, struct.pack('<IIIIBBBB', routine, context, vector, level, 0, shared, mode & 0xff, 0) + bytes(0x5c))

    def KeConnectInterrupt(self, interrupt):
        """From now on the interrupt is served. Returns 1."""
        self.memory.write8(interrupt + INTERRUPT_CONNECTED, 1)
        self.interrupts.append((interrupt, *self.memory.words(interrupt, 2)))
        return 1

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

    def KfRaiseIrql(self, level: BYTE):
        """Raises the level to that of an interrupt: that one does not come now. Returns the old level."""
        return self.set_irql(level)

    def KfLowerIrql(self, level: BYTE):
        """Goes back to a lower level. What has waited for that runs now."""
        self.set_irql(level)
        self.run_deferred()

    def KeInitializeDpc(self, call, routine, context):
        """Fills in the kernel's record of a deferred procedure: what an interrupt or a timer leaves for later."""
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
        """Lets a millisecond pass, or if no chip does anything by itself, as many as it takes until something happens."""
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
        if self.console.hardware.interrupts():
            self.serve_interrupts()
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

    def KeStallExecutionProcessor(self, microseconds):
        """Waits without letting anybody else run."""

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

    def KeWaitForSingleObject(self, thing, reason, mode: BYTE, alertable: BYTE, limit):
        """The thread sleeps until the object is signaled. `limit` points to the longest time, in 100 ns as for KeSetTimer, 0 = no limit. Returns 0, or
        STATUS_TIMEOUT."""
        return self.wait_for([thing], self.deadline(limit))

    def KeDelayExecutionThread(self, mode: BYTE, alertable: BYTE, time):
        """The thread sleeps for this time."""
        return self.wait_for([], self.deadline(time), lambda place: status.SUCCESS)

    def KeSetEvent(self, event, increment, wait: BYTE):
        """Signals an event: who waits for it goes on, all of them or, for an event of the other kind, one. Returns the state before."""
        old = self.memory.read32(event + STATE)
        self.memory.write32(event + STATE, 1)
        return old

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

    def new_event(self, stays_set=True, signaled=False):
        """Makes an event for the game. Returns its handle and its address."""
        event = self.new_record(0 if stays_set else SYNCHRONIZATION_EVENT, int(signaled))
        return self.handle_for(event), event

    def new_record(self, kind, state, size=OBJECT_SIZE):
        """Makes the kernel's record of an object for which threads can wait. The kernel has room for its own records also when `rooms` is used up."""
        rooms, self.rooms = self.rooms, None
        record, self.rooms = self.new_block(size, bytes(size)), rooms
        self.memory.write(record, struct.pack('<BBBBIII', kind, 0, size // 4, 0, state & 0xffffffff, record + 8, record + 8))
        return record

    def handle_for(self, record):
        """A new number for an object."""
        handle = 0x100 + 4 * self.numbers
        self.numbers += 1
        self.handles[handle] = record
        return handle

    def ObReferenceObjectByHandle(self, handle, kind, thing):
        """The object behind a handle, which stays as long as somebody holds it. Fails if the handle is none."""
        self.memory.write32(thing, self.handles.get(handle, 0))
        return status.SUCCESS if handle in self.handles else status.INVALID_HANDLE

    def ObfDereferenceObject(self, thing):
        """The object is not needed any more."""

    # ---- disks: a driver makes a device object, and gets requests (IRPs) for it

    def IoCreateDevice(self, driver, extension_size, name, kind, exclusive: BYTE, device):
        """Makes a device object with so many bytes more for the driver, and gives it this name. `device` gets its address."""
        size = DEVICE_SIZE + extension_size
        record = self.new_block(size, bytes(size))
        if not record:
            return status.INSUFFICIENT_RESOURCES
        self.memory.write(record, struct.pack('<HHII', 3, size & 0xffff, 0, driver))      # 3: the number of this kind of record
        self.memory.holds(record, '_DEVICE_OBJECT')
        if self.extension_record:
            self.memory.holds(record + DEVICE_SIZE, self.extension_record)
        self.memory.write32(record + DEVICE_FLAGS, 0x10)      # DO_DEVICE_INITIALIZING: the driver takes that away when it is ready
        self.memory.write32(record + DEVICE_EXTENSION, record + DEVICE_SIZE)
        self.memory.write8(record + DEVICE_TYPE, kind)
        self.memory.write8(record + DEVICE_STACK, 1)
        self.names[self.string(name).decode('latin-1')] = record
        self.queues[record] = []
        self.memory.write32(device, record)
        return status.SUCCESS

    def string(self, address):
        """The text of a counted string."""
        length, _, buffer = struct.unpack('<HHI', self.console.side.read(address, 8))
        return self.console.side.read(buffer, length) if length else b''

    def request(self, major, device, buffer, stack):
        """Makes a request and hands it to the driver; the thread waits for its end. stack: the 16 bytes that say what it is about."""
        size = IRP_SIZE + STACK_LOCATION_SIZE
        irp = self.new_block(size + 0x10, bytes(size + 0x10))
        place, event = irp + IRP_SIZE, irp + size
        self.memory.holds(place, self.stack_record)
        self.memory.holds(event, '_KEVENT')
        self.memory.holds(irp, '_IRP')
        self.memory.write(irp, struct.pack('<HH', 6, size))                    # 6: the number of this kind of record
        self.memory.write(irp + IRP_STACK_COUNT, bytes([1, 1]))
        self.memory.write32(irp + IRP_EVENT, event)
        self.memory.write32(irp + IRP_BUFFER, buffer)
        self.memory.write32(irp + IRP_STACK, place)
        self.memory.write(place, struct.pack('<BBBB', major, 0, 0, 0) + stack + struct.pack('<I', device))
        self.memory.write(event, struct.pack('<BBBBIII', 0, 0, 4, 0, 0, event + 8, event + 8))
        self.console.invoke(self.memory.read32(self.memory.read32(device + DEVICE_DRIVER) + DRIVER_FUNCTIONS + 4 * major), device, irp)
        return irp, event

    def IoSynchronousDeviceIoControlRequest(self, code, device, source, source_size, target, target_size, returned, internal: BYTE):
        """Asks a driver something, such as the size of its disk, and waits for the answer. Returns the status."""
        irp, event = self.request(DEVICE_CONTROL, device, target, struct.pack('<IIII', target_size, source, source_size, code))
        return self.wait_for([event], None, lambda _: self.end_request(irp, returned))

    def IoSynchronousFsdRequest(self, major, device, buffer, size, offset):
        """Has a driver read (2) or write (3) so many bytes at this place of its disk, and waits for the end. Returns the status."""
        place = self.console.side.read(offset, 8) if offset else bytes(8)
        irp, event = self.request(major, device, buffer, struct.pack('<II', size, 0) + place)
        return self.wait_for([event], None, lambda _: self.end_request(irp, 0))

    def end_request(self, irp, returned):
        """Frees a request that is over. Returns its status; `returned` gets how many bytes have moved."""
        result, information = self.memory.words(irp + IRP_STATUS, 2)
        if returned:
            self.memory.write32(returned, information)
        self.free(irp)
        return result

    def IoStartPacket(self, device, irp, key):
        """Puts a request into the queue of a device. If the driver has none at the time, it gets this one at once."""
        if self.memory.read8(device + DEVICE_BUSY):
            self.queues[device].append(irp)
        else:
            self.memory.write8(device + DEVICE_BUSY, 1)
            self.start_request(device, irp)

    def IoStartNextPacket(self, device):
        """The driver is done with a request and gets the next one of the queue, if there is one."""
        if self.queues[device]:
            self.start_request(device, self.queues[device].pop(0))
        else:
            self.memory.write8(device + DEVICE_BUSY, 0)
            self.memory.write32(device + DEVICE_REQUEST, 0)

    def start_request(self, device, irp):
        """Has the driver of a device begin with a request."""
        self.memory.write32(device + DEVICE_REQUEST, irp)
        self.at_level(DISPATCH_LEVEL, self.memory.read32(self.memory.read32(device + DEVICE_DRIVER) + DRIVER_START), device, irp)

    def IofCompleteRequest(self, irp, increment: BYTE):
        """A request is over; its status is in it. Who waits for it goes on."""
        self.memory.write32(self.memory.read32(irp + IRP_EVENT) + STATE, 1)

    def IoMarkIrpMustComplete(self, irp):
        """This request has to end before the console may restart: it changes something on a disk."""

    def IoInvalidDeviceRequest(self, device, irp):
        """The function for all kinds of requests that a driver does not know."""
        self.memory.write32(irp + IRP_STATUS, status.INVALID_DEVICE_REQUEST)
        self.IofCompleteRequest(irp, 0)
        return status.INVALID_DEVICE_REQUEST

    # ---- the console itself

    def HalRegisterShutdownNotification(self, record, register: BYTE):
        """Has the function in the first member of the record called before the console restarts or is switched off, or no longer."""
        if register:
            self.shutdown.append(record)
        else:
            self.shutdown.remove(record)

    def HalIsResetOrShutdownPending(self):
        """Whether the console is about to restart."""
        return int(self.shuts_down)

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
