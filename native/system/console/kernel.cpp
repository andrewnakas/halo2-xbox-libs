// The functions and the variables of the kernel that the libraries use. For a port this is the list of what it has to give; the linker leaves out those that a
// library does not ask for. Each function only asks the test: native/system/tests/system_kernel.py and base_kernel.py answer, and say what each one does.
#include "console.h"

// ---- variables

// They lie behind the kernel's record of the processor, where the test writes them: DATA in system_kernel.py has the same addresses.
#if __SIZEOF_POINTER__ == 4
#define VARIABLE(name, address) __asm__(".globl " SYMBOL(name) "\n" SYMBOL(name) " = " #address "\n");
#else
// With 64 bits the program needs variables of its own for them. They lie in this record, in the same order.
extern "C" __attribute__((used, aligned(4096))) byte g_kernel_data[k_processor_size];
byte g_kernel_data[k_processor_size];
#define VARIABLE(name, address) __asm__(".globl " #name "\n" #name " = g_kernel_data + " #address " - 0x3fde0000\n");
#endif
VARIABLE(XboxHardwareInfo, 0x3fde0400)
VARIABLE(ExEventObjectType, 0x3fde0410)
VARIABLE(PsThreadObjectType, 0x3fde0420)
VARIABLE(KeTickCount, 0x3fde0430)
VARIABLE(HalDiskCachePartitionCount, 0x3fde0434)
VARIABLE(LaunchDataPage, 0x3fde0438)
VARIABLE(XboxKrnlVersion, 0x3fde0440)
VARIABLE(XeImageFileName, 0x3fde0450)
VARIABLE(XboxHDKey, 0x3fde0460)
VARIABLE(XboxSignatureKey, 0x3fde0470)
VARIABLE(XboxAlternateSignatureKeys, 0x3fde0500)
VARIABLE(IdexChannelObject, 0x3fde0600)
// what the libraries read of the record itself: the interrupt level, the running thread, whether a deferred procedure runs, and the block for the libraries
VARIABLE(g_interrupt_level, 0x3fde0024)
VARIABLE(g_running_thread, 0x3fde0028)
VARIABLE(g_in_deferred_call, 0x3fde0058)
VARIABLE(g_processor, 0x3fde0c00)
// the header of the running program: k_executable_address in console.h
VARIABLE(g_executable, 0x10000)

// ---- functions

// Each function takes ten arguments, the most that one has; the test knows how many count. That does no harm, because the caller takes them off the stack.
// With 32 bits all of them are dwords, and one of 64 bits is two of these. With 64 bits each is one value, in a register or on the stack, of which a number
// with 32 bits only fills the lower half.
#define ASK_AS(name, symbol) \
	size_t symbol(size_t a, size_t b, size_t c, size_t d, size_t e, size_t f, size_t g, size_t h, size_t i, size_t j) \
	{ \
		return ask(name, a, b, c, d, e, f, g, h, i, j); \
	}
#define ASK(name) ASK_AS(#name, name)
#define ASK_AT(name, place) ASK_AS(#name, name##_##place)      // the sources call it by the address of its jump (src/imports), which is part of the name there

extern "C"
{
	// memory
	ASK(ExAllocatePoolWithTag)
	ASK(ExFreePool)
	ASK(MmAllocateContiguousMemory)
	ASK(MmGetPhysicalAddress)
	ASK(MmLockUnlockBufferPages)
	ASK(MmLockUnlockPhysicalPage)
	ASK(MmQueryAddressProtect)
	ASK(MmSetAddressProtect)
	ASK(MmAllocateContiguousMemoryEx)
	ASK(MmFreeContiguousMemory)
	ASK(MmPersistContiguousMemory)
	ASK(MmAllocateSystemMemory)
	ASK(MmFreeSystemMemory)
	ASK(MmCreateKernelStack)
	ASK(MmDeleteKernelStack)
	ASK(MmQueryAllocationSize)
	ASK(MmQueryStatistics)
	ASK(MmClaimGpuInstanceMemory)
	ASK(NtAllocateVirtualMemory)
	ASK(NtFreeVirtualMemory)
	ASK(NtQueryVirtualMemory)
	ASK(RtlCompareMemoryUlong)

	// interrupts, their levels, and deferred procedures
	ASK(HalGetInterruptVector)
	ASK(KeInitializeInterrupt)
	ASK(KeConnectInterrupt)
	ASK(KeDisconnectInterrupt)
	ASK(KeRaiseIrqlToDpcLevel)
	ASK(KfRaiseIrql)
	ASK(KfLowerIrql)
	ASK(KeInitializeDpc)
	ASK(KeInsertQueueDpc)

	// time, events and waiting
	ASK(KeInitializeTimerEx)
	// this one says its parameters: an ARM with 32 bits has a number of 64 only in every second place, and leaves one out in front of the time
	size_t KeSetTimer(size_t timer, qword time, size_t call) { return ask("KeSetTimer", timer, time, call); }
	ASK(KeCancelTimer)
	ASK(KeQuerySystemTime)
	ASK(KeStallExecutionProcessor)
	ASK(KeDelayExecutionThread)
	ASK(KeSetEvent)
	ASK(KeWaitForSingleObject)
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
	ASK(NtDeviceIoControlFile)
	ASK(NtFsControlFile)
	ASK(IoCreateSymbolicLink)
	ASK(IoDeleteSymbolicLink)
	ASK(NtOpenSymbolicLinkObject)
	ASK(NtQuerySymbolicLinkObject)

	// disks
	ASK(IoCreateDevice)
	ASK(IoStartPacket)
	ASK(IoStartNextPacket)
	ASK(IofCompleteRequest)
	ASK(IoMarkIrpMustComplete)
	ASK(IoInvalidDeviceRequest)
	ASK(IoSynchronousDeviceIoControlRequest)
	ASK(IoSynchronousFsdRequest)

	// the display, and the settings that the bus has of a chip
	ASK(AvSendTVEncoderOption)
	ASK(AvSetDisplayMode)
	ASK(AvGetSavedDataAddress)
	ASK(AvSetSavedDataAddress)
	ASK(HalReadWritePCISpace)

	// the console itself
	ASK(HalRegisterShutdownNotification)
	ASK(HalIsResetOrShutdownPending)
	ASK(HalReturnToFirmware)
	ASK(KeBugCheck)
	ASK(HalInitiateShutdown)
	ASK_AT(DbgPrint, 36d1e2)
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
	ASK_AT(XcHMAC, 2d6f96)

	// dates, texts and errors
	ASK(RtlTimeToTimeFields)
	ASK(RtlTimeFieldsToTime)
	ASK(RtlInitAnsiString)
	ASK(RtlEqualString)
	ASK(RtlAnsiStringToUnicodeString)
	ASK(RtlUnicodeStringToAnsiString)
	ASK(RtlNtStatusToDosError)
}
