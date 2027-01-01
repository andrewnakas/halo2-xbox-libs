"""The whole made-up kernel, as the base library needs it: with files, objects that have names, threads, memory in pages, settings of the console, dates and
digests. Each method that begins with a capital letter stands for the function of the kernel with its name, as in SystemKernel."""
import datetime
import hashlib
import hmac
import struct

import status
from console_memory import EXECUTABLE, PHYSICAL, STACK_SIZE, STACKS
from file_system import FileSystem
from kernel_records import (CERTIFICATE_OTHER_TITLES, CERTIFICATE_RATING, CERTIFICATE_REGION, CERTIFICATE_SIZE, CERTIFICATE_VERSION, EXECUTABLE_BASE,
                            EXECUTABLE_CERTIFICATE, EXECUTABLE_FLAGS, EXECUTABLE_HEADERS, EXECUTABLE_HEAP_COMMIT, EXECUTABLE_HEAP_RESERVE, EXECUTABLE_IMAGE,
                            EXECUTABLE_SECTION_COUNT, EXECUTABLE_SECTIONS, EXECUTABLE_STACK, MUTANT_ABANDONED, MUTANT_OWNER, SECTION_ADDRESS, SECTION_NAME,
                            SECTION_SIZE, SECTION_USERS, SEMAPHORE_MOST, STATE, THREAD_NUMBER, THREAD_PRIORITY, THREAD_RESULT, THREAD_STACK, THREAD_VARIABLES)
from runs import Restart
from system_kernel import BYTE, DATA, MUTANT, OBJECT_SIZE, PAGE, SEMAPHORE, SYNCHRONIZATION_EVENT, SystemKernel, Thread

THREAD = 6                                             # kind of the record of a thread
COMMIT, RESERVE, DECOMMIT, RELEASE = 0x1000, 0x2000, 0x4000, 0x8000      # what is done with memory in pages
UNIT = 0x10000                                         # bytes: a range that is reserved begins at a multiple of this
EMPTY, NEW_STACK = 0xdd, 0x5a                          # what stands in pages that nobody may use, and in the memory of a new thread before it begins
TITLE, OTHER_TITLES = 0x12340064, (0x12340065, 0x12340066)      # the number of the made-up title, and of two whose saved games it may read
FIRST_DAY = datetime.datetime(1601, 1, 1)              # from which the kernel counts the time
# numbers of the settings: those with XC_ in front in include/xboxkrnl/xboxkrnl.h
(TIMEZONE_BIAS, TZ_STD_NAME, TZ_STD_DATE, TZ_STD_BIAS, TZ_DLT_NAME, TZ_DLT_DATE, TZ_DLT_BIAS, LANGUAGE, VIDEO, AUDIO, P_CONTROL_GAMES) = range(11)
MISC, ALL_AT_ONCE, FACTORY_AV_REGION, FACTORY_GAME_REGION = 0x11, 0xff, 0x103, 0x104


def number(value):
    """A setting that is a number."""
    return struct.pack('<I', value & 0xffffffff)


# the settings of this console, which stands in the middle of Europe. A bias is how many minutes the local time is behind that of Greenwich; a date is the
# month, the week, 5 = the last one, the day of the week, 0 = Sunday, and the hour
SETTINGS = {TIMEZONE_BIAS: number(-60), TZ_STD_NAME: b'CET\0', TZ_STD_DATE: bytes([10, 5, 0, 3]), TZ_STD_BIAS: number(0), TZ_DLT_NAME: b'CEST',
            TZ_DLT_DATE: bytes([3, 5, 0, 2]), TZ_DLT_BIAS: number(-60), LANGUAGE: number(3), VIDEO: number(0x5e0000), AUDIO: number(0x10000),
            P_CONTROL_GAMES: number(0), MISC: number(1), FACTORY_AV_REGION: number(0x800300), FACTORY_GAME_REGION: number(4)}


def made_up_key(name, size=16):
    """What this console has for a key of the kernel."""
    return (hashlib.sha256(name.encode()).digest() * 8)[:size]


class BaseKernel(FileSystem, SystemKernel):
    """setup, besides that of the two others: `settings`: some that differ from SETTINGS, None for one that cannot be read; `sections`: name -> bytes of the
    parts of the program's file that are loaded on demand; `title`: the number of the running title; `image`: the path of its program; `executable`: members of
    its header that differ from those in make_executable; `storage`: bytes for the variables of a thread; `disks` and `page`: see outlives."""

    def __init__(self, console, tell, **setup):
        super().__init__(console, tell, **setup)
        self.settings = {**SETTINGS, **setup.get('settings', {})}
        self.object_names = {}                         # name -> record of an object that has one
        self.last_thread = 0                           # the number of the newest one
        self.pages = {}                                # address of a range -> (bytes, protection, the pages in it that may be used)
        self.make_executable()
        self.make_variables()
        self.prepare_files()
        if setup.get('page'):
            self.memory.write32(DATA['LaunchDataPage'], self.new_block(PAGE, setup['page'], 'physical', PAGE))
        self.running.storage = setup.get('storage', 0x94)      # as mainCRTStartup calculates it
        self.give_storage(self.running)
        self.change_to(self.running)
        self.things[self.running.record] = self.running

    # ---- the running program

    def make_executable(self):
        """Makes up the header of the running program, with its certificate and the records of its sections."""
        first, sections = EXECUTABLE[0], self.setup.get('sections', {})
        certificate, records, text = first + 0x200, first + 0x400, first + 0x800      # where the parts lie, and the names of the sections
        header = {EXECUTABLE_BASE: first, EXECUTABLE_HEADERS: 0x1000, EXECUTABLE_IMAGE: 0x100000, EXECUTABLE_CERTIFICATE: certificate,
                  EXECUTABLE_SECTION_COUNT: len(sections), EXECUTABLE_SECTIONS: records, EXECUTABLE_FLAGS: 0, EXECUTABLE_STACK: 0x10000,
                  EXECUTABLE_HEAP_RESERVE: 0x100000, EXECUTABLE_HEAP_COMMIT: 0x1000, **self.setup.get('executable', {})}
        self.memory.write(first, bytes(0x1000))
        for place, value in header.items():
            self.memory.write32(first + place, value)
        name = 'Made-up title'.encode('utf-16-le')
        self.memory.write(certificate, struct.pack('<III', CERTIFICATE_SIZE, 0x40000000, self.setup.get('title', TITLE)) + name)      # size, date, number
        for i, title in enumerate(OTHER_TITLES):
            self.memory.write32(certificate + CERTIFICATE_OTHER_TITLES + 4 * i, title)
        for place, value in ((CERTIFICATE_REGION, 7), (CERTIFICATE_RATING, 3), (CERTIFICATE_VERSION, 5)):
            self.memory.write32(certificate + place, value)
        for i, (name, data) in enumerate(sections.items()):
            self.memory.write(records + SECTION_SIZE * i, struct.pack('<IIIIIII', 0, 0, len(data), 0, len(data), text, 0))
            self.memory.write(text, name.encode() + b'\0')
            text += len(name) + 1

    def make_variables(self):
        """Gives the variables of the kernel their values, see DATA."""
        self.memory.write32(DATA['HalDiskCachePartitionCount'], self.setup.get('cache_partitions', 3))
        self.memory.write(DATA['XboxKrnlVersion'], struct.pack('<4H', 1, 0, 1, 0))
        path = self.setup.get('image', '\\Device\\Cdrom0\\default.xbe').encode()
        self.memory.write(DATA['XeImageFileName'] + 0x200, path)
        self.memory.write(DATA['XeImageFileName'], struct.pack('<HHI', len(path), len(path) + 1, DATA['XeImageFileName'] + 0x200))
        for name, size in (('XboxHDKey', 16), ('XboxSignatureKey', 16), ('XboxAlternateSignatureKeys', 256)):
            self.memory.write(DATA[name], made_up_key(name, size))

    def XeLoadSection(self, section):
        """Loads a section of the program's file, or counts one user more."""
        name = self.console.side.text(self.memory.read32(section + SECTION_NAME)).decode()
        count = self.memory.read32(section + SECTION_USERS)
        if not count:
            data = self.setup['sections'][name]      # what is in the file
            address = self.new_block(len(data), data, alignment=PAGE)
            if not address:
                return status.NO_MEMORY
            self.memory.write32(section + SECTION_ADDRESS, address)
        self.memory.write32(section + SECTION_USERS, count + 1)
        return status.SUCCESS

    def XeUnloadSection(self, section):
        """Counts one user less, and unloads the section after the last one."""
        count = self.memory.read32(section + SECTION_USERS)
        if not count:
            return status.INVALID_PARAMETER
        self.memory.write32(section + SECTION_USERS, count - 1)
        if count == 1:
            self.free(self.memory.read32(section + SECTION_ADDRESS))
        return status.SUCCESS

    def HalReturnToFirmware(self, reason):
        """Calls the shutdown routines and ends this run. A restart keeps the disks and the launch page."""
        for record in self.shutdown:
            self.console.invoke(self.memory.read32(record), record)
        self.tell(('note', f'the console restarts ({reason})'))
        raise Restart

    def KeBugCheck(self, code):
        """Stops the console for good: with a number that says why."""
        self.tell(('note', f'the console stops ({code:x})'))
        raise Restart

    def outlives(self):
        """What is still there after a restart: the disks, and the page for the next program."""
        page = self.memory.read32(DATA['LaunchDataPage'])
        return {'disks': (self.volumes, self.partitions), 'page': self.memory.read(page, PAGE) if page else None}

    def HalInitiateShutdown(self):
        """Logs the shutdown request. The run continues."""
        self.tell(('note', 'the console is switched off'))

    # ---- threads

    def give_storage(self, thread, filled_with=0):
        """The variables of which each thread has its own lie at the upper end of its stack. In front of them stands where they are. They consist of the byte
        `filled_with` until the library has set them."""
        end = STACKS[0] + (thread.number + 1) * STACK_SIZE
        first = end - thread.storage
        self.memory.write(first, struct.pack('<I', first + 4) + bytes([filled_with]) * max(thread.storage - 4, 0))
        self.store_words(thread.record + THREAD_STACK, end, end - STACK_SIZE)
        self.memory.write32(thread.record + THREAD_VARIABLES, first)
        self.memory.write32(thread.record + THREAD_NUMBER, 0x10 + 4 * thread.number)

    def PsCreateSystemThreadEx(self, handle, more, stack_size, storage, number, start, context, suspended: BYTE, debug: BYTE, system):
        """Makes a thread that begins with system(start, context) and has `storage` bytes for variables of its own."""
        if not self.has_room():
            return status.NO_MEMORY
        record = self.new_record(THREAD, 0, 0x140)
        self.last_thread += 1
        thread = Thread(self.last_thread, record)
        thread.storage, thread.first, thread.suspended = storage, (system, (start, context)), int(bool(suspended))
        self.give_storage(thread, NEW_STACK)
        self.threads.append(thread)
        self.things[record] = thread
        self.store(handle, self.handle_for(record))
        self.store(number, self.memory.read32(record + THREAD_NUMBER))
        return status.SUCCESS

    def PsTerminateSystemThread(self, exit_status):
        """The running thread ends. Who waits for it goes on, and mutexes that it has are free."""
        thread = self.running
        self.threads.remove(thread)
        self.memory.write32(thread.record + THREAD_RESULT, exit_status)
        self.memory.write32(thread.record + STATE, 1)
        for record in list(self.things):
            if self.memory.read8(record) == MUTANT and self.memory.read32(record + MUTANT_OWNER) == thread.record:
                self.memory.write32(record + MUTANT_OWNER, 0)
                self.memory.write32(record + MUTANT_ABANDONED, 1)
                self.memory.write32(record + STATE, 1)
        return self.Blocked

    def NtResumeThread(self, handle, count):
        """Takes back one suspension. `count` gets how many there were."""
        thread = self.things.get(self.handles.get(handle))
        if not isinstance(thread, Thread):
            return status.INVALID_HANDLE
        self.store(count, thread.suspended)
        thread.suspended = max(thread.suspended - 1, 0)
        return status.SUCCESS

    def NtYieldExecution(self):
        """Lets another thread run, if one is ready. Returns STATUS_NO_YIELD_PERFORMED if none is."""
        running = self.running
        for thread in self.threads:
            if thread is not running and (thread.first and not thread.suspended or thread.is_waiting and self.would_go_on(thread)):
                self.threads.remove(running)
                self.threads.append(running)
                return self.wait_for([], self.now, lambda place: status.SUCCESS)
        return status.NO_YIELD_PERFORMED

    def would_go_on(self, thread):
        """Whether the wait of a thread would end now."""
        before, self.running = self.running, thread
        signaled = [self.is_signaled(thing) for thing in thread.waiting]
        self.running = before
        return bool(signaled and (all if thread.all else any)(signaled) or thread.until is not None and thread.until <= self.now)

    def KeSetBasePriorityThread(self, record, priority):
        """Changes how important a thread is. Returns what it was. This kernel has all threads take turns."""
        old = self.memory.read32(record + THREAD_PRIORITY)
        self.memory.write32(record + THREAD_PRIORITY, priority)
        return old

    def KeSaveFloatingPointState(self, state):
        """Accepts a request to save floating-point registers without copying them."""
        return status.SUCCESS

    def KeRestoreFloatingPointState(self, state):
        """Reports success without restoring registers."""
        return status.SUCCESS

    # ---- objects behind handles

    def ObReferenceObjectByHandle(self, handle, kind, thing):
        """The same as in SystemKernel, and fails also if the object is of another kind: a thread for something else, or the other way round."""
        record = self.handles.get(handle, 0)
        if record and (self.memory.read8(record) == THREAD) != (kind == DATA['PsThreadObjectType']):
            record = 0
        self.memory.write32(thing, record)
        return status.SUCCESS if record else status.INVALID_HANDLE

    def new_handle(self, thing):
        """A handle for a file or a link, for which this keeps `thing`."""
        record = self.new_record(0, 0)
        if hasattr(thing, 'record'):
            thing.record = record
        self.things[record] = thing
        return self.handle_for(record)

    def make_object(self, handle, attributes, kind, state, more=b''):
        """Makes an object, or finds the one with this name. more: what the record of this kind has behind its first OBJECT_SIZE bytes."""
        name = self.string(self.memory_words(attributes, 3)[1]) if attributes else b''
        if name and name in self.object_names:
            self.store(handle, self.handle_for(self.object_names[name]))
            return status.OBJECT_NAME_EXISTS
        if not self.has_room():
            return status.NO_MEMORY
        record = self.new_record(kind, state, OBJECT_SIZE + 0x10)
        self.memory.write(record + OBJECT_SIZE, more)
        if name:
            self.object_names[name] = record
        self.things[record] = 'an object'
        self.store(handle, self.handle_for(record))
        return status.SUCCESS

    def memory_words(self, address, count):
        """Numbers from memory, also from the constants of the program."""
        return struct.unpack(f'<{count}I', self.console.side.read(address, 4 * count))

    def NtCreateEvent(self, handle, attributes, kind, signaled: BYTE):
        """Makes an event. Kind 0 stays signaled until it is reset, kind 1 lets one thread go on. If there is one with this name, that is opened."""
        return self.make_object(handle, attributes, kind & 1, int(bool(signaled)))

    def NtCreateSemaphore(self, handle, attributes, count, most):
        """Makes a semaphore: `count` threads can go on before the next one waits."""
        if count > most or not most:
            return status.INVALID_PARAMETER
        return self.make_object(handle, attributes, SEMAPHORE, count, struct.pack('<I', most))

    def NtCreateMutant(self, handle, attributes, owned: BYTE):
        """Makes a mutex, which belongs to one thread at a time."""
        owner = self.running.record if owned else 0
        return self.make_object(handle, attributes, MUTANT, 0 if owned else 1, struct.pack('<IIII', 0, 0, owner, 0))

    def NtClose(self, handle):
        """Closes a handle. The last handle frees the record unless it belongs to a thread."""
        record = self.handles.pop(handle, None)
        if record is None:
            return status.INVALID_HANDLE
        if record not in self.handles.values():
            thing = self.things.get(record)
            if hasattr(thing, 'options'):
                self.close_file(thing)
            if isinstance(thing, Thread):              # it goes on, and its record stays as long as this kernel
                return status.SUCCESS
            self.things.pop(record, None)
            self.object_names = {name: other for name, other in self.object_names.items() if other != record}
            self.free(record)
        return status.SUCCESS

    def NtDuplicateObject(self, handle, target, options):
        """Makes a second handle for an object; with option 1 the first one is closed."""
        if handle not in self.handles:
            return status.INVALID_HANDLE
        self.store(target, self.handle_for(self.handles[handle]))
        if options & 1:
            del self.handles[handle]
        return status.SUCCESS

    def NtSetEvent(self, handle, previous):
        """Signals an event."""
        record = self.handles.get(handle)
        if record is None or self.memory.read8(record) > SYNCHRONIZATION_EVENT:
            return status.INVALID_HANDLE
        self.store(previous, self.memory.read32(record + STATE))
        self.memory.write32(record + STATE, 1)
        return status.SUCCESS

    def NtReleaseSemaphore(self, handle, count, previous):
        """Lets `count` threads more go on. Fails if that would be more than the semaphore allows."""
        record = self.handles.get(handle)
        if record is None or self.memory.read8(record) != SEMAPHORE:
            return status.INVALID_HANDLE
        old, most = self.memory.read32(record + STATE), self.memory.read32(record + SEMAPHORE_MOST)
        if old + count > most:
            return status.SEMAPHORE_LIMIT_EXCEEDED
        self.store(previous, old)
        self.memory.write32(record + STATE, old + count)
        return status.SUCCESS

    def NtReleaseMutant(self, handle, previous):
        """Gives a mutex back once. Fails if it belongs to another thread."""
        record = self.handles.get(handle)
        if record is None or self.memory.read8(record) != MUTANT:
            return status.INVALID_HANDLE
        if self.memory.read32(record + MUTANT_OWNER) != self.running.record:
            return status.MUTANT_NOT_OWNED
        state = self.memory.read32(record + STATE) + 1 & 0xffffffff
        self.memory.write32(record + STATE, state)
        if state == 1:
            self.memory.write32(record + MUTANT_OWNER, 0)
        return status.SUCCESS

    def wait_for_handles(self, handles, all_of_them, limit):
        """Waits for the objects behind these handles."""
        records = [self.handles.get(handle) for handle in handles]
        if None in records:
            return status.INVALID_HANDLE

        def finish(place):
            if place < len(records) and self.memory.read8(records[place]) == MUTANT and self.memory.read32(records[place] + MUTANT_ABANDONED):
                self.memory.write32(records[place] + MUTANT_ABANDONED, 0)
                return status.ABANDONED + place
            return place
        return self.wait_for(records, self.deadline(limit), finish, all_of_them)

    def NtWaitForSingleObject(self, handle, alertable: BYTE, limit):
        """Waits for an object, as KeWaitForSingleObject does."""
        return self.wait_for_handles([handle], False, limit)

    def NtWaitForSingleObjectEx(self, handle, mode: BYTE, alertable: BYTE, limit):
        """The same."""
        return self.wait_for_handles([handle], False, limit)

    def NtWaitForMultipleObjectsEx(self, count, handles, kind, mode: BYTE, alertable: BYTE, limit):
        """Waits for one of several objects (kind 1) or for all of them (0). Returns a wait status, including the index for a single signaled object."""
        return self.wait_for_handles(self.memory_words(handles, count), kind == 0, limit)

    def RtlRaiseException(self, record):
        """Raises an exception. Here nobody handles it, and the program goes on."""
        code, flags, _, _, count = self.memory_words(record, 5)
        self.tell(('note', f'exception {code:x}, {flags}, with {count}: {[f"{value:x}" for value in self.memory_words(record + 20, count)]}'))

    # ---- memory

    def NtAllocateVirtualMemory(self, address, zero_bits, size, kind, protection):
        """Reserves a range of addresses (2000), or makes pages of it usable (1000), or both. New pages are zero. `address` and `size` get what was done."""
        wanted, bytes_wanted = self.memory.read32(address), self.memory.read32(size)
        if not bytes_wanted or not kind & (COMMIT | RESERVE):
            return status.INVALID_PARAMETER
        first, end = wanted & ~(PAGE - 1), wanted + bytes_wanted + PAGE - 1 & ~(PAGE - 1)
        if kind & RESERVE or not wanted:
            length = (bytes_wanted + PAGE - 1) & ~(PAGE - 1)
            first = self.new_block(length, bytes([EMPTY]) * length, alignment=UNIT)
            if not first:
                return status.NO_MEMORY
            self.pages[first] = length, protection, set()
            end = first + length
        found = self.range_of(first)
        if found is None or end > found + self.pages[found][0]:
            return status.CONFLICTING_ADDRESSES
        if kind & COMMIT:
            if not self.has_room():
                return status.NO_MEMORY
            for page in range(first, end, PAGE):
                if page not in self.pages[found][2]:
                    self.pages[found][2].add(page)
                    self.memory.write(page, bytes(PAGE))
        self.store_words(address, first)
        self.store_words(size, end - first)
        return status.SUCCESS

    def range_of(self, address):
        """Where the reserved range begins in which an address lies, or None."""
        return next((first for first, (length, _, _) in self.pages.items() if first <= address < first + length), None)

    def NtFreeVirtualMemory(self, address, size, kind):
        """Makes pages unusable again (4000), or gives a range back (8000): all of it, or only its end."""
        first, length = self.memory.read32(address) & ~(PAGE - 1), self.memory.read32(size)
        found = self.range_of(first)
        if found is None:
            return status.MEMORY_NOT_ALLOCATED
        end = first + length + PAGE - 1 & ~(PAGE - 1) if length else found + self.pages[found][0]
        for page in range(first, end, PAGE):
            if page in self.pages[found][2]:
                self.pages[found][2].discard(page)
                self.memory.write(page, bytes([EMPTY]) * PAGE)
        if kind & RELEASE and first > found:
            self.pages[found] = first - found, *self.pages[found][1:]
        elif kind & RELEASE:
            del self.pages[found]
            self.free(found)
        self.store_words(address, first)
        self.store_words(size, end - first)
        return status.SUCCESS

    def NtQueryVirtualMemory(self, address, information):
        """Tells of the pages from an address on that are alike: where they begin, their range, how many bytes, whether they are usable."""
        found, page = self.range_of(address), address & ~(PAGE - 1)
        if found is None:
            self.memory.write(information, struct.pack('<7I', page, 0, 0, PAGE, 0x10000, 1, 0))
            return status.SUCCESS
        length, protection, usable = self.pages[found]
        end = page
        while end < found + length and (end in usable) == (page in usable):
            end += PAGE
        state = COMMIT if page in usable else RESERVE
        self.memory.write(information, struct.pack('<7I', page, found, protection, end - page, state, protection if page in usable else 0, 0x20000))
        return status.SUCCESS

    def MmAllocateContiguousMemoryEx(self, size, lowest, highest, alignment, protection):
        """Memory in one piece for the chips, between two of the addresses that they know."""
        size, between = (size + PAGE - 1) // PAGE * PAGE, (PHYSICAL[0] + lowest, PHYSICAL[0] + highest + 1)
        return self.new_block(size, where='physical', alignment=max(alignment, PAGE), between=between) if size else 0

    def MmFreeContiguousMemory(self, address):
        """Gives such memory back."""
        self.free(address)

    def MmPersistContiguousMemory(self, address, size, persist: BYTE):
        """Whether this memory keeps its contents over a restart."""

    def MmAllocateSystemMemory(self, size, protection):
        """Whole pages for the system."""
        return self.new_block((size + PAGE - 1) // PAGE * PAGE, alignment=PAGE)

    def MmFreeSystemMemory(self, address, size):
        """Gives them back."""
        self.free(address)

    def MmQueryStatistics(self, statistics):
        """How many pages there are and how many are free; and how many bytes of addresses are in use."""
        taken = sum(-(-size // PAGE) for size in self.blocks.values())
        self.memory.write(statistics + 4, struct.pack('<8I', 0x4000, 0x3000 - taken, taken * PAGE, taken * PAGE, 16, 32, 8, 0x200))
        return status.SUCCESS

    def RtlCompareMemoryUlong(self, address, size, pattern):
        """How many bytes from the address on are filled with this number."""
        data, same = self.console.side.read(address, size), struct.pack('<I', pattern)
        return next((i for i in range(0, size, 4) if data[i:i + 4] != same), size)

    # ---- settings of the console

    def ExQueryNonVolatileSetting(self, setting, kind, value, size, length):
        """Reads a setting that the owner has chosen (0 to 11 and ff, which is all of them at once) or that was made in the factory (from 100 on)."""
        data = self.settings.get(setting)
        if setting == ALL_AT_ONCE and setting not in self.settings:
            gap = bytes(4)                             # a check sum, or nothing
            order = (None, TIMEZONE_BIAS, TZ_STD_NAME, TZ_DLT_NAME, None, None, TZ_STD_DATE, TZ_DLT_DATE, None, None, TZ_STD_BIAS, TZ_DLT_BIAS,
                     *range(LANGUAGE, MISC + 1))
            parts = [self.settings.get(i) or gap for i in order]
            data = b''.join(parts).ljust(0x100, b'\0')
        if data is None:
            return status.OBJECT_NAME_NOT_FOUND
        self.store(kind, 4 if len(data) == 4 else 3)
        self.store(length, len(data))
        if len(data) > size:
            return status.BUFFER_TOO_SMALL
        self.memory.write(value, data)
        return status.SUCCESS

    # ---- dates, texts

    def RtlTimeToTimeFields(self, time, fields):
        """Makes a date of a time: year, month, day, hour, minute, second, thousandths, day of the week."""
        date = FIRST_DAY + datetime.timedelta(milliseconds=struct.unpack('<Q', self.console.side.read(time, 8))[0] // 10000)
        self.memory.write(fields, struct.pack('<8h', date.year, date.month, date.day, date.hour, date.minute, date.second, date.microsecond // 1000,
                                              (date.weekday() + 1) % 7))

    def RtlTimeFieldsToTime(self, fields, time):
        """The other way round. Returns 0 if there is no such date."""
        year, month, day, hour, minute, second, thousandths, _ = struct.unpack('<8h', self.console.side.read(fields, 16))
        try:
            date = datetime.datetime(year, month, day, hour, minute, second, thousandths * 1000)
        except ValueError:
            return 0
        if year < 1601:
            return 0
        self.memory.write(time, struct.pack('<Q', (date - FIRST_DAY) // datetime.timedelta(milliseconds=1) * 10000))
        return 1

    def RtlEqualString(self, a, b, any_case: BYTE):
        """Compares two counted strings, with `any_case` without regard to capital letters."""
        a, b = self.string(a), self.string(b)
        return int(a.lower() == b.lower() if any_case else a == b)

    def RtlAnsiStringToUnicodeString(self, target, source, allocate: BYTE):
        """Makes a text of 16-bit characters of one with bytes."""
        text = self.string(source).decode('latin-1').encode('utf-16-le')
        _, room, buffer = struct.unpack('<HHI', self.console.side.read(target, 8))
        if len(text) + 2 > room:
            return status.BUFFER_OVERFLOW
        self.memory.write(buffer, text + b'\0\0')
        self.memory.write16(target, len(text))
        return status.SUCCESS

    def RtlUnicodeStringToAnsiString(self, target, source, allocate: BYTE):
        """The other way round."""
        text = self.string(source).decode('utf-16-le').encode('latin-1', 'replace')
        _, room, buffer = struct.unpack('<HHI', self.console.side.read(target, 8))
        if len(text) + 1 > room:
            return status.BUFFER_OVERFLOW
        self.memory.write(buffer, text + b'\0')
        self.memory.write16(target, len(text))
        return status.SUCCESS

    # ---- digests

    def XcSHAInit(self, context):
        """Begins a SHA-1 digest. Its state is in 116 bytes of the caller: here five numbers, how many bytes have come, and those of the last block."""
        self.memory.write(context, struct.pack('<6I', 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0, 0) + bytes(64))

    def XcSHAUpdate(self, context, data, size):
        """Goes on with these bytes."""
        *state, count = self.memory.words(context, 6)
        rest = self.memory.read(context + 24, count % 64) + (self.console.side.read(data, size) if size else b'')
        while len(rest) >= 64:
            state, rest = sha1_block(state, rest[:64]), rest[64:]
        self.memory.write(context, struct.pack('<6I', *state, count + size) + rest.ljust(64, b'\0'))

    def XcSHAFinal(self, context, digest):
        """The digest, 20 bytes."""
        *state, count = self.memory.words(context, 6)
        rest = self.memory.read(context + 24, count % 64) + b'\x80'
        rest += bytes(-(len(rest) + 8) % 64) + struct.pack('>Q', 8 * count)
        for i in range(0, len(rest), 64):
            state = sha1_block(state, rest[i:i + 64])
        self.memory.write(digest, struct.pack('>5I', *state))

    def XcHMAC(self, key, key_size, first, first_size, second, second_size, digest):
        """A digest with a key (RFC 2104) over two pieces of data, one after the other."""
        read = self.console.side.read
        data = (read(first, first_size) if first_size else b'') + (read(second, second_size) if second_size else b'')
        self.memory.write(digest, hmac.new(read(key, key_size), data, hashlib.sha1).digest())


def sha1_block(state, block):
    """The step of SHA-1 for 64 bytes (FIPS 180)."""
    words = list(struct.unpack('>16I', block))
    for i in range(16, 80):
        value = words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16]
        words.append((value << 1 | value >> 31) & 0xffffffff)
    a, b, c, d, e = state
    for i, word in enumerate(words):
        mixed, constant = ((b & c | ~b & d, 0x5a827999) if i < 20 else (b ^ c ^ d, 0x6ed9eba1) if i < 40 else
                           (b & c | b & d | c & d, 0x8f1bbcdc) if i < 60 else (b ^ c ^ d, 0xca62c1d6))
        a, b, c, d, e = ((a << 5 | a >> 27) + mixed + e + constant + word & 0xffffffff, a, (b << 30 | b >> 2) & 0xffffffff, c, d)
    return [x + y & 0xffffffff for x, y in zip(state, (a, b, c, d, e))]
