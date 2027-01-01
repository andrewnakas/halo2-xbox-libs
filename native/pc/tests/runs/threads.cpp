// Runs with threads, and all that a thread can wait for.
#include "runs.h"

extern "C"
{
	HANDLE WINAPI CreateMutexA(void *security, BOOL owned, const char *name);
	BOOL WINAPI ReleaseMutex(HANDLE mutex);
	DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *objects, BOOL all, DWORD milliseconds);
}

static HANDLE g_ball[2], g_event, g_mutex;
static RTL_CRITICAL_SECTION g_lock;
static int g_score;

// Plays with another one: waits for the ball, and gives it back.
static DWORD WINAPI player(void *me)
{
	const dword number = me == g_ball ? 0 : 1;
	for (dword i = 0; i < 3; i++)
	{
		WaitForSingleObject(g_ball[number], INFINITE);
		g_score = g_score * 3 + number + 1;
		SetEvent(g_ball[1 - number]);
	}
	return 0;
}

// Says when it goes on; its name is the parameter. It has a last error of its own.
static DWORD WINAPI waiter(void *name)
{
	SetLastError(((const char *)name)[0]);
	WaitForSingleObject(g_event, INFINITE);
	say("%s goes on, its error is %u\n", (const char *)name, (unsigned)GetLastError());
	return 0;
}

static DWORD WINAPI counter(void *)
{
	for (int i = 0; i < 100; i++)
	{
		RtlEnterCriticalSection(&g_lock);
		const int before = g_score;
		if (i % 10 == 0)
			Sleep(1);                                   // nobody else gets in meanwhile
		g_score = before + 1;
		RtlLeaveCriticalSection(&g_lock);
	}
	return 0;
}

static DWORD WINAPI sleeper(void *text)
{
	Sleep(strlen((const char *)text));
	say("awake after %u ms\n", (unsigned)strlen((const char *)text));
	return 0;
}

static void WINAPI told_of_threads(BOOL begins) { say("a thread %s\n", begins ? "begins" : "ends"); }

static void wait_and_close(HANDLE *threads, DWORD count)
{
	step("all have ended", WaitForMultipleObjects(count, threads, TRUE, 10000));
	for (DWORD i = 0; i < count; i++)
		CloseHandle(threads[i]);
}

void threads()
{
	HANDLE running[4];
	DWORD number = 0;

	// two take turns
	for (HANDLE &ball : g_ball)
		ball = CreateEventA(0, FALSE, FALSE, 0);
	running[0] = CreateThread(0, 0, player, g_ball, 0, 0);
	running[1] = CreateThread(0, 0, player, g_ball + 1, 0, 0);
	SetEvent(g_ball[0]);
	wait_and_close(running, 2);
	say("the score: %d\n", g_score);
	CloseHandle(g_ball[0]);
	CloseHandle(g_ball[1]);
	// the more important one goes first
	static const char *const k_names[] = { "ordinary", "important", "most important", "unimportant" };
	static const int k_importance[] = { 0, 1, 2, -1 };
	g_event = CreateEventA(0, TRUE, FALSE, 0);
	for (dword i = 0; i < 4; i++)
	{
		running[i] = CreateThread(0, 0, waiter, (void *)k_names[i], CREATE_SUSPENDED, &number);
		step("it has a number", number != 0);
		step("its importance", SetThreadPriority(running[i], k_importance[i]));
		step("was suspended", ResumeThread(running[i]));
	}
	Sleep(5);
	SetEvent(g_event);
	wait_and_close(running, 4);
	CloseHandle(g_event);
	// a lock
	RtlInitializeCriticalSection(&g_lock);
	g_score = 0;
	for (dword i = 0; i < 3; i++)
		running[i] = CreateThread(0, 0, counter, 0, 0, 0);
	wait_and_close(running, 3);
	say("counted: %d\n", g_score);
	// who sleeps longer wakes later. Somebody is told of each beginning and end
	s_thread_notify notify = {};
	notify.routine = told_of_threads;
	XRegisterThreadNotifyRoutine(&notify, TRUE);
	const DWORD start = GetTickCount();
	running[0] = CreateThread(0, 0, sleeper, (void *)"thirty milliseconds is so long", 0, 0);
	running[1] = CreateThread(0, 0, sleeper, (void *)"ten so long", 0, 0);
	wait_and_close(running, 2);
	XRegisterThreadNotifyRoutine(&notify, FALSE);
	say("%u ms\n", (unsigned)(GetTickCount() - start));
}

static DWORD WINAPI ends_with_mutex(void *)
{
	step("not mine", ReleaseMutex(g_mutex));
	step("now it is", WaitForSingleObject(g_mutex, INFINITE));
	return 0;
}

void mutexes()
{
	long before = -1;
	HANDLE second, semaphore = CreateSemaphoreA(0, 1, 2, "places");

	g_mutex = CreateMutexA(0, TRUE, "mine");
	step("mine twice", WaitForSingleObject(g_mutex, 0));
	HANDLE thread = CreateThread(0, 0, ends_with_mutex, 0, 0, 0);
	Sleep(5);
	step("given back", ReleaseMutex(g_mutex));
	step("given back once more", ReleaseMutex(g_mutex));
	WaitForSingleObject(thread, INFINITE);
	step("its owner has ended", WaitForSingleObject(g_mutex, 0));
	second = CreateMutexA(0, FALSE, "mine");
	step("one with the same name", second != 0);
	CloseHandle(second);
	CloseHandle(thread);
	CloseHandle(g_mutex);

	step("a place", WaitForSingleObject(semaphore, 0));
	step("no place", WaitForSingleObject(semaphore, 10));
	step("too many", ReleaseSemaphore(semaphore, 3, 0));
	step("two are given back", ReleaseSemaphore(semaphore, 2, &before));
	say("%d before\n", (int)before);
	step("another handle", DuplicateHandle(0, semaphore, 0, &second, 0, FALSE, DUPLICATE_CLOSE_SOURCE));
	step("the first one", CloseHandle(semaphore));
	step("the second one", WaitForSingleObject(second, 0));
	CloseHandle(second);
}
