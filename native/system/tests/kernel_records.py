"""Where the members stand in the records that the made-up kernel fills in, in bytes from the beginning of the record. Those of the kernel are in its public
header, include/xboxkrnl/xboxkrnl.h, whose names stand behind; those of the header of a program in include/console_records.h."""

# DISPATCHER_HEADER, with which each object begins that a thread can wait for
INSERTED, STATE = 3, 4                                 # Inserted, SignalState: above 0 the object is signaled
SEMAPHORE_MOST = 0x10                                  # KSEMAPHORE: Limit
MUTANT_OWNER, MUTANT_ABANDONED = 0x18, 0x1c            # KMUTANT: OwnerThread, Abandoned
TIMER_DUE, TIMER_DPC = 0x10, 0x20                      # KTIMER: DueTime; Dpc, and behind it Period
THREAD_STACK, THREAD_VARIABLES, THREAD_PRIORITY = 0x1c, 0x28, 0x70      # KTHREAD: StackBase, and behind it StackLimit; TlsData; BasePriority
THREAD_RESULT, THREAD_NUMBER = 0x120, 0x12c            # ETHREAD: ExitStatus, UniqueThread

DPC_KIND, DPC_WAITS, DPC_ROUTINE = 0x13, 2, 0xc        # KDPC: the number in Type; Inserted; DeferredRoutine, and behind it DeferredContext
INTERRUPT_CONNECTED = 0x10                             # KINTERRUPT: Connected
LOCK_COUNT, LOCK_OWNER = 0x10, 0x18                    # RTL_CRITICAL_SECTION: LockCount, and behind it RecursionCount; OwningThread

# DEVICE_OBJECT: DriverObject, CurrentIrp, Flags, DeviceExtension, DeviceType, StackSize, DeviceQueue.Busy; and its length
DEVICE_DRIVER, DEVICE_REQUEST, DEVICE_FLAGS, DEVICE_EXTENSION, DEVICE_TYPE, DEVICE_STACK, DEVICE_BUSY, DEVICE_SIZE = 8, 0x10, 0x14, 0x18, 0x1c, 0x1e, 0x2b, 0x48
DRIVER_START, DRIVER_FUNCTIONS = 0, 0xc                # DRIVER_OBJECT: DriverStartIo; MajorFunction, one address for each kind of request
# IRP: IoStatus, StackCount, UserEvent, UserBuffer, Tail.Overlay.CurrentStackLocation; its length, and that of an IO_STACK_LOCATION
IRP_STATUS, IRP_STACK_COUNT, IRP_EVENT, IRP_BUFFER, IRP_STACK, IRP_SIZE, STACK_LOCATION_SIZE = 0x10, 0x18, 0x20, 0x30, 0x5c, 0x68, 0x24

SECTION_ADDRESS, SECTION_NAME, SECTION_USERS, SECTION_SIZE = 4, 0x14, 0x18, 0x38      # XBE_SECTION_HEADER; users: how often it was loaded; and its length

# s_executable
(EXECUTABLE_BASE, EXECUTABLE_HEADERS, EXECUTABLE_IMAGE, EXECUTABLE_CERTIFICATE, EXECUTABLE_SECTION_COUNT, EXECUTABLE_SECTIONS, EXECUTABLE_FLAGS,
 EXECUTABLE_STACK, EXECUTABLE_HEAP_RESERVE, EXECUTABLE_HEAP_COMMIT) = 0x104, 0x108, 0x10c, 0x118, 0x11c, 0x120, 0x124, 0x130, 0x134, 0x138
# s_certificate, which is 0x1ec bytes long
CERTIFICATE_SIZE, CERTIFICATE_OTHER_TITLES, CERTIFICATE_REGION, CERTIFICATE_RATING, CERTIFICATE_VERSION = 0x1ec, 0x5c, 0xa0, 0xa4, 0xac
