// The program: writes and reads a saved game, starts a thread, waits for an event and for a timer, plays a tone, talks with a second copy of itself if it has a
// cable, and looks whether it has given everything back. Begin with title_main.
#include "example.h"
#include "win32_functions.h"
#include "win32_values.h"
#include <xboxkrnl/xboxkrnl.h>

s_own_title g_own_title = { 0x50430002, "Example" };    // drive T: is the folder partition1/TDATA/50430002 of this program, and U: is in UDATA

extern "C"                        // two functions of the base library that no shared header declares: src/xapilib/saved_games.cpp, threads.cpp
{
	dword __stdcall XCreateSaveGame(const char *drive, const wchar_t *name, dword how, dword flags, char *path, unsigned int path_size);
	void *__stdcall CreateThread(void *security, dword stack_size, dword (*start)(void *), void *parameter, dword flags, dword *number);
}

// Writes a saved game and reads it back.
static bool save_and_load()
{
	static const char k_text[] = "The hero is in the third room.";
	char path[260], back[sizeof(k_text)] = "";
	dword moved = 0;

	if (XCreateSaveGame("U:\\", L"Chapter 1", OPEN_ALWAYS, 0, path, sizeof(path)) != 0)
		return false;
	strcat(path, "hero.sav");
	void *file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	const bool good = WriteFile(file, k_text, sizeof(k_text), &moved, 0) && SetFilePointer(file, 0, 0, FILE_BEGIN) == 0
		&& ReadFile(file, back, sizeof(back), &moved, 0);
	CloseHandle(file);
	printf("the saved game %s has %u bytes: %s\n", path, (unsigned int)moved, back);
	return good && memcmp(back, k_text, sizeof(k_text)) == 0;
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
	good = play_tone("T:\\tone.wav") && good;
	if (g_console_number != 0)
		good = talk() && good;
	good = nothing_is_left(&before) && good;
	puts(good ? "all is well" : "something went wrong");
	program_ends(good ? 0 : 1);
	return 0;
}
