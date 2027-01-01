// The functions of the base library that the test can name: those that a game and the other libraries call, and a few inner ones.
#include "console.h"

#define EACH_FUNCTION(X) \
	/* the start */ \
	X(XapiInitProcess) X(XapiInitAutoPowerDown) X(XAutoPowerDownResetTimer) X(XapiShutdownNotification) \
	/* files */ \
	X(CreateFileA) X(ReadFile) X(WriteFile) X(SetEndOfFile) X(SetFilePointer) X(SetFilePointerEx) X(GetFileTime) X(FlushFileBuffers) X(GetFileSizeEx) \
	X(GetFileSize) X(GetOverlappedResult) X(CreateDirectoryA) X(RemoveDirectoryA) X(FindFirstFileA) X(FindNextFileA) X(SetFileAttributesA) \
	X(GetFileAttributesA) X(GetFileAttributesExA) X(DeleteFileA) X(XapiNukeDirectory) \
	/* disks */ \
	X(GetDiskFreeSpaceExA) X(XGetDiskClusterSizeA) X(XMountUtilityDrive) X(XFormatUtilityDrive) X(XMountSecondaryUtilityDrive) \
	/* saved games, added content, signatures */ \
	X(XCreateSaveGame) X(XDeleteSaveGame) X(XFindFirstSaveGame) X(XFindNextSaveGame) X(XFindClose) X(XFindFirstContent) X(XFindNextContent) X(XapiFillInContentData) \
	X(XGetContentInstallLocationFromIDs) X(XInstallContentSignaturesEx) X(XRemoveContent) X(XLoadContentSignaturesEx) X(XCloseContentSignatures) \
	X(XCalculateSignatureGetSize) X(XCalculateSignatureBegin) X(XCalculateSignatureBeginEx) X(XCalculateSignatureUpdate) X(XCalculateSignatureEnd) \
	/* other programs */ \
	X(XLaunchNewImageA) X(XGetLaunchInfo) X(XWriteTitleInfoNoReboot) X(XWriteTitleInfoAndRebootA) X(XapiBootToDash) X(XapipUpdateDashIfNecessary) \
	X(XapipLaunchNewImageInternal) X(BuildUpdateFilePath) X(XapipUpdateDetectAndVerify) \
	X(XapipUpdateRebootIfNecessary) X(section_load) X(section_free) X(XGetSectionHandleA) X(XGetSectionSize) \
	/* memory */ \
	X(XMemAllocDefault) X(XMemFreeDefault) X(HeapCreate) X(HeapDestroy) X(HeapFree) X(GetProcessHeap) X(LocalAlloc) X(LocalFree) X(VirtualAlloc) \
	X(VirtualFree) X(GlobalMemoryStatus) X(IsBadReadPtr) X(IsBadWritePtr) X(IsBadCodePtr) X(XPhysicalAlloc) X(XPhysicalAllocEx) X(XPhysicalProtect) \
	X(RtlAllocateHeap) X(RtlReAllocateHeap) X(RtlFreeHeap) X(RtlSizeHeap) X(RtlCreateHeap) X(RtlDestroyHeap) \
	/* threads and what they wait for */ \
	X(CreateThread) X(ResumeThread) X(SetThreadPriority) X(SwitchToThread) X(GetCurrentThreadId) X(XRegisterThreadNotifyRoutine) \
	X(XSaveFloatingPointStateForDpc) X(XRestoreFloatingPointStateForDpc) X(CloseHandle) X(DuplicateHandle) X(CreateEventA) X(SetEvent) \
	X(CreateSemaphoreA) X(ReleaseSemaphore) X(CreateMutexA) X(ReleaseMutex) X(WaitForSingleObject) X(WaitForSingleObjectEx) X(WaitForMultipleObjects) \
	X(WaitForMultipleObjectsEx) X(Sleep) X(SleepEx) \
	/* errors and texts */ \
	X(GetLastError) X(SetLastError) X(RaiseException) X(SetUnhandledExceptionFilter) X(UnhandledExceptionFilter) X(OutputDebugStringA) X(lstrcpynA) \
	X(lstrlenA) X(lstrlenW) X(UTF8ToUnicode) X(UnicodeToUTF8) X(MultiByteToWideChar) X(WideCharToMultiByte) \
	/* time and settings */ \
	X(GetTickCount) X(FileTimeToSystemTime) X(SystemTimeToFileTime) X(CompareFileTime) X(GetTimeZoneInformation) X(GetLocalTime) \
	X(RtlpCutoverTimeToSystemTime) \
	X(FileTimeToLocalFileTime) X(QueryPerformanceCounter) X(QueryPerformanceFrequency) X(GetSystemTimeAsFileTime) X(XQueryValue) \
	X(XGetParentalControlSetting) X(XGetVideoStandard) X(XGetVideoFlags) X(XGetLanguage) X(XGetAutoLogonFlag) X(XGetGameRegion)

#define DECLARE(name) void name();
extern "C" { EACH_FUNCTION(DECLARE) }
void mainCRTStartup();

#define ENTRY(name) FUNCTION(name),
static const s_function k_functions[] = { FUNCTION(mainCRTStartup), EACH_FUNCTION(ENTRY) };
KNOWN_FUNCTIONS(k_functions)
