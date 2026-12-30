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
LOCK_COUNT, LOCK_OWNER = 0x10, 0x18                    # RTL_CRITICAL_SECTION: LockCount, and behind it RecursionCount; OwningThread

SECTION_ADDRESS, SECTION_NAME, SECTION_USERS, SECTION_SIZE = 4, 0x14, 0x18, 0x38      # XBE_SECTION_HEADER; users: how often it was loaded; and its length

EXECUTABLE_CERTIFICATE, EXECUTABLE_SECTION_COUNT, EXECUTABLE_SECTIONS, EXECUTABLE_STACK = 0x118, 0x11c, 0x120, 0x130      # s_executable
CERTIFICATE_SIZE, CERTIFICATE_OTHER_TITLES = 0x1ec, 0x5c                               # s_certificate: its length, and a member
