// The program: writes and reads a file, starts a thread, waits for an event and for a timer, talks with a second copy of itself if it has a cable, and looks
// whether it has given everything back. Begin with title_main.
#include "example.h"
#include "win32_functions.h"
#include "win32_values.h"
#include "title_memory.h"
#include <xboxkrnl/xboxkrnl.h>

s_own_title g_own_title = { 0x50430002, "Example" };    // names the folders of its drives T: and U:, see docs/NATIVE_PC.md

// a function of the base library that no shared header declares: src/xapilib/threads.cpp
extern "C" void *__stdcall CreateThread(void *security, dword stack_size, dword (*start)(void *), void *parameter, dword flags, dword *number);

// Writes a file and reads it back, into memory from the function from which the libraries take theirs, too.
static bool save_and_load()
{
	static const char k_text[] = "The hero is in the third room.";
	static const char k_path[] = "U:\\hero.sav";
	char *back = (char *)XMemAlloc(sizeof(k_text), 0);
	dword moved = 0;

	void *file = CreateFileA(k_path, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	if (back == 0 || file == INVALID_HANDLE_VALUE)
		return false;
	bool good = WriteFile(file, k_text, sizeof(k_text), &moved, 0) && SetFilePointer(file, 0, 0, FILE_BEGIN) == 0
		&& ReadFile(file, back, sizeof(k_text), &moved, 0) && memcmp(back, k_text, sizeof(k_text)) == 0;
	CloseHandle(file);
	printf("%s has %u bytes: %.*s\n", k_path, (unsigned int)moved, (int)moved, back);
	XMemFree(back, 0);
	return good;
}

// Calculates for 50 ms and sets the event. Nobody else runs meanwhile, but the clock goes on.
static dword calculate(void *event)
{
	for (const dword start = GetTickCount(); GetTickCount() - start < 50;)
		;
	SetEvent(event);
	return 0;
}

// Starts a thread, and waits until that sets an event, and then until it has ended.
static bool wait_for_thread()
{
	void *event = CreateEventA(0, FALSE, FALSE, 0);
	const dword start = GetTickCount();
	void *thread = CreateThread(0, 0, calculate, event, 0, 0);
	const bool good = thread != 0 && WaitForSingleObject(event, 1000) == WAIT_OBJECT_0;
	printf("the event was set after %u ms\n", (unsigned int)(GetTickCount() - start));
	const bool ended = WaitForSingleObject(thread, 1000) == WAIT_OBJECT_0;
	CloseHandle(thread);
	CloseHandle(event);
	return good && ended;
}

// Waits for a timer. The base library has none for a program, so this asks the kernel.
static bool wait_for_timer()
{
	KTIMER timer;
	LARGE_INTEGER due;

	due.QuadPart = -100 * 10000;                        // from now on 100 ms, in units of 100 ns
	KeInitializeTimerEx(&timer, NotificationTimer);
	const dword start = GetTickCount();
	KeSetTimer(&timer, due, 0);
	const bool good = KeWaitForSingleObject(&timer, UserRequest, UserMode, FALSE, 0) == STATUS_SUCCESS;
	printf("the timer ran out after %u ms\n", (unsigned int)(GetTickCount() - start));
	return good;
}

// Compares what the program has now with what it had at its start.
static bool nothing_is_left(const s_left *before)
{
	const s_left now = what_is_left();
	printf("left: %d handles, %d objects, %d threads, %d blocks, %d pages, %d ranges, %d blocks of the game\n", (int)(now.handles - before->handles),
		(int)(now.objects - before->objects), (int)(now.threads - before->threads), (int)(now.blocks - before->blocks), (int)(now.pages - before->pages),
		(int)(now.ranges - before->ranges), (int)(now.game_blocks - before->game_blocks));
	return memcmp(&now, before, sizeof(now)) == 0;
}

int title_main(int, char **, char **)
{
	const s_left before = what_is_left();
	bool good = save_and_load();

	good = wait_for_thread() && good;
	good = wait_for_timer() && good;
	if (g_console_number != 0)
		good = talk() && good;
	good = nothing_is_left(&before) && good;
	puts(good ? "all is well" : "something went wrong");
	program_ends(good ? 0 : 1);
	return 0;
}
