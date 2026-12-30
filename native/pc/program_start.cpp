// The start of a program, as far as it is a matter of the base library. On the console that is src/xapilib/startup.cpp, which connects the drives with folders
// whose names only the executable has. docs/NATIVE_SYSTEM.md says what a port does in its place, and this does it. Begin with program_starts.
#include "parts.h"
#include "xapi_lib.h"
#include "xapi_heap.h"
#include "console_records.h"

extern "C" RTL_CRITICAL_SECTION g_thread_notify_lock;      // src/xapilib/threads.cpp

// Makes the folder of this program for a drive, and has the letter stand for it.
static void drive_letter(const char *letter, const char *folder)
{
	char path[k_path_size];
	OBJECT_STRING name, target;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	HANDLE handle;

	snprintf(path, sizeof(path), "\\Device\\Harddisk0\\partition1\\%s\\%08x", folder, (unsigned int)EXECUTABLE->certificate->title_id);
	RtlInitAnsiString(&name, letter);
	RtlInitAnsiString(&target, path);
	InitializeObjectAttributes(&attributes, &target, OBJ_CASE_INSENSITIVE, 0, 0);
	if (NtCreateFile(&handle, SYNCHRONIZE | FILE_LIST_DIRECTORY, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN_IF,
		FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT) != STATUS_SUCCESS)
		stop_with("there is no folder for a drive of the program", 0);
	NtClose(handle);
	IoCreateSymbolicLink(&name, &target);
}

// Connects the drives, and makes the heap of the program and the lock that threads take when they begin.
static void library_start()
{
	OBJECT_STRING disc_letter, disc;

	RtlInitAnsiString(&disc_letter, "\\??\\D:");
	RtlInitAnsiString(&disc, "\\Device\\CdRom0");
	IoCreateSymbolicLink(&disc_letter, &disc);
	drive_letter("\\??\\T:", "data of titles");
	drive_letter("\\??\\U:", "saved games");
	RtlInitializeCriticalSection(&g_thread_notify_lock);
	g_process_heap = RtlCreateHeap(HEAP_GROWABLE, 0, EXECUTABLE->heap_reserve, EXECUTABLE->heap_commit, 0, 0);
}

// The first thread that a program starts on the console: its own function, and behind that the end.
static DWORD WINAPI first_thread(void *)
{
	title_main(0, 0, 0);
	HalReturnToFirmware(HalRebootRoutine);
	return 0;
}

void program_starts()
{
	library_start();
	CloseHandle(CreateThread(0, 0, first_thread, 0, 0, 0));
	PsTerminateSystemThread(0);                         // this thread has nothing more to do, and the program would end if it came back
}
