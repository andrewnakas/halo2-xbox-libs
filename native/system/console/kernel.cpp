// The functions and the variables of the kernel that the libraries use. For a port this is the list of what it has to give; the linker leaves out those that a
// library does not ask for. Each function only asks the test: native/system/tests/system_kernel.py and base_kernel.py answer, and say what each one does.
#include "console.h"

// ---- variables

// They lie behind the kernel's record of the processor, where the test writes them: DATA in system_kernel.py has the same addresses.
#define VARIABLE(name, address) __asm__(".globl " #name "\n" #name " = " #address "\n");
VARIABLE(XboxHardwareInfo, 0x3ffe0400)
VARIABLE(PsThreadObjectType, 0x3ffe0420)
VARIABLE(KeTickCount, 0x3ffe0430)
VARIABLE(XboxHDKey, 0x3ffe0460)
VARIABLE(XboxSignatureKey, 0x3ffe0470)
VARIABLE(XboxAlternateSignatureKeys, 0x3ffe0500)
// what the libraries read of the record itself: the interrupt level, the running thread, whether a deferred procedure runs, and the block for the libraries
VARIABLE(g_interrupt_level, 0x3ffe0024)
VARIABLE(g_running_thread, 0x3ffe0028)
VARIABLE(g_in_deferred_call, 0x3ffe0058)
VARIABLE(g_processor, 0x3ffe0c00)

// ---- functions

// All arguments are dwords on the stack, one of 64 bits is two of them, and the caller takes them off. So it does no harm that each function here takes ten,
// the most that one has; the test knows how many count.
#define ASK_AS(name, symbol) \
	dword symbol(dword a, dword b, dword c, dword d, dword e, dword f, dword g, dword h, dword i, dword j) { return ask(name, a, b, c, d, e, f, g, h, i, j); }
#define ASK(name) ASK_AS(#name, name)
#define ASK_AT(name, place) ASK_AS(#name, name##_##place)      // the sources call it by the address of its jump (src/imports), which is part of the name there

extern "C"
{
	// memory
	ASK(MmSetAddressProtect)
	ASK(MmAllocateContiguousMemoryEx)
	ASK(MmFreeContiguousMemory)
	ASK(MmCreateKernelStack)
	ASK(MmDeleteKernelStack)
	ASK(MmQueryStatistics)
	ASK(NtAllocateVirtualMemory)
	ASK(NtFreeVirtualMemory)
	ASK(NtQueryVirtualMemory)
	ASK(RtlCompareMemoryUlong)

	// interrupt levels and deferred procedures
	ASK(KeRaiseIrqlToDpcLevel)
	ASK(KfLowerIrql)
	ASK(KeInitializeDpc)

	// time, events and waiting
	ASK(KeInitializeTimerEx)
	ASK(KeSetTimer)
	ASK(KeCancelTimer)
	ASK(KeQuerySystemTime)
	ASK(KeDelayExecutionThread)
	ASK(RtlEnterCriticalSection)
	ASK(RtlLeaveCriticalSection)
	ASK(RtlInitializeCriticalSection)

	// objects behind handles
	ASK(ObReferenceObjectByHandle)
	ASK(ObfDereferenceObject)
	ASK(NtClose)
	ASK(NtDuplicateObject)
	ASK(NtCreateEvent)
	ASK(NtSetEvent)
	ASK(NtCreateSemaphore)
	ASK(NtReleaseSemaphore)
	ASK(NtCreateMutant)
	ASK(NtReleaseMutant)
	ASK(NtWaitForSingleObject)
	ASK(NtWaitForSingleObjectEx)
	ASK(NtWaitForMultipleObjectsEx)

	// threads
	ASK(PsCreateSystemThreadEx)
	ASK(PsTerminateSystemThread)
	ASK(NtResumeThread)
	ASK(NtYieldExecution)
	ASK(KeSetBasePriorityThread)
	ASK(KeSaveFloatingPointState)
	ASK(KeRestoreFloatingPointState)
	ASK(RtlRaiseException)

	// files
	ASK(NtCreateFile)
	ASK(NtOpenFile)
	ASK(NtReadFile)
	ASK(NtWriteFile)
	ASK(NtFlushBuffersFile)
	ASK(NtQueryInformationFile)
	ASK(NtSetInformationFile)
	ASK(NtQueryFullAttributesFile)
	ASK(NtQueryDirectoryFile)
	ASK(NtQueryVolumeInformationFile)

	// disks

	// the console itself
	ASK(HalInitiateShutdown)
	ASK_AT(ExQueryNonVolatileSetting, 2d6f9c)
	ASK(XeLoadSection)
	ASK(XeUnloadSection)

	// the network cable
	ASK(PhyInitialize)
	ASK(PhyGetLinkState)

	// digests
	ASK_AT(XcSHAInit, 2d6f90)
	ASK_AT(XcSHAUpdate, 2d6f8a)
	ASK_AT(XcSHAFinal, 2d6f84)

	// dates, texts and errors
	ASK(RtlTimeToTimeFields)
	ASK(RtlTimeFieldsToTime)
	ASK(RtlInitAnsiString)
	ASK(RtlEqualString)
	ASK(RtlAnsiStringToUnicodeString)
	ASK(RtlUnicodeStringToAnsiString)
	ASK(RtlNtStatusToDosError)
}
