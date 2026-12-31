// What the programs of this folder share: they begin and end the online library, and let its tasks run as a game does. Begin with start_client.
#include "made_up_service.h"
#include "accounts.h"

void note_digest(const char *what, const void *data, dword size)
{
	byte state[k_sha1_context_size], digest[k_digest_size];
	XcSHAInit_2d6f90(state);
	XcSHAUpdate_2d6f8a(state, data, size);
	XcSHAFinal_2d6f84(state, digest);
	note("%s: %u bytes", what, size);
	note_bytes("their digest", digest, sizeof(digest));
}

void make_data(byte *data, dword size)
{
	for (dword i = 0; i < size; i++)
		data[i] = (byte)(i * i >> 7);
}

// ---- the library

HRESULT __stdcall online_signature_install();              // src/xonline/content_hash.cpp: runs before the program, on the console

void start_client()
{
	EXECUTABLE->certificate->version = 3;
	EXECUTABLE->certificate->region = 1;
	online_signature_install();
	for (long tries = 0; tries < 2; tries++)           // a game that has no memory for it makes some and tries again
	{
		HRESULT result = XOnlineStartup(0);
		note("XOnlineStartup: %x", result);
		if (SUCCEEDED(result))
			break;
	}
	g_client_object = g_online_client;
}

void stop_client()
{
	note("XOnlineCleanup: %x", XOnlineCleanup());
}

// ---- tasks

HRESULT run_task(void *task, void *event, dword most_seconds)
{
	dword end = GetTickCount() + most_seconds * 1000;
	HRESULT result;
	while ((result = XOnlineTaskContinue(task)) == 0 && (long)(GetTickCount() - end) < 0)
	{
		WaitForSingleObject(event, 100);               // the event says when it is worth it; a game calls once in each frame anyway
		Sleep(1);                                      // no code takes time here, and some tasks set the event at each call until an answer is there
	}
	return result;
}

void close_task(void *task) { note("XOnlineTaskClose: %x", XOnlineTaskClose(task)); }

enum { k_most_running = 8, k_frame = 20 };
struct s_running { const char *name; void *task; void (*news)(); HRESULT last; };
static s_running g_running[k_most_running];

void add_task(const char *name, void *task, void (*news)())
{
	for (s_running *running = g_running; running < g_running + k_most_running; running++)
		if (running->task == 0)
		{
			s_running made = { name, task, news, 0 };
			*running = made;
			return;
		}
	stop_with("too many tasks", k_most_running);
}

void remove_task(void *task)
{
	for (s_running *running = g_running; running < g_running + k_most_running; running++)
		if (running->task == task)
			running->task = 0;
}

void play(dword frames)
{
	for (; frames > 0; frames--)
	{
		for (s_running *running = g_running; running < g_running + k_most_running; running++)
		{
			if (running->task == 0)
				continue;
			HRESULT result = XOnlineTaskContinue(running->task);
			if (result == k_online_news && running->news != 0)
				running->news();
			else if (result != running->last && (FAILED(result) || result == k_online_done))
				note("%s: %x", running->name, result);
			running->last = result;
		}
		Sleep(k_frame);
	}
}

HRESULT play_until_end(void *task)
{
	HRESULT result;
	remove_task(task);
	while ((result = XOnlineTaskContinue(task)) == 0 || result == k_online_news)
		play(1);
	return result;
}

// `started` is the result of the call that has started the request and put its task into `task_place`, the address of a pointer to a task of any kind. If
// the request could not be started its task is closed, else it stays, so that its results can be read.
HRESULT finish(const char *what, HRESULT started, void *task_place)
{
	note("%s: %x", what, started);
	if (FAILED(started))
	{
		close_request(task_place);
		return started;
	}
	HRESULT result = play_until_end(*(void **)task_place);
	note("it ends: %x", result);
	return result;
}

void close_request(void *task_place)
{
	void *task = *(void **)task_place;
	if (task != 0)
		close_task(task);
	*(void **)task_place = 0;
}

// ---- accounts

// The accounts of the first console are two players; the second console of a run has only the second one.
void put_accounts()
{
	if (first())
		put_account(0, k_player_one, "player one", "key of the user!");
	put_account(first() ? 1 : 0, k_player_two, "player two", "the second key!!");
}

// ---- the logon

s_logon_task *g_logon;
void *g_logon_event;
s_user g_accounts[k_most_accounts];

dword list_accounts()
{
	dword count = 0;
	HRESULT result = XOnlineGetUsers(g_accounts, &count);
	note("XOnlineGetUsers: %x", result);
	if (FAILED(result))
		return 0;
	for (dword i = 0; i < count; i++)
		note("an account: %x, %s", (dword)g_accounts[i].id, g_accounts[i].name);
	return count;
}

// Signs in and notes how that ends. Returns whether the console is logged on.
bool sign_in_as(const s_user *players, const dword *services, long service_count)
{
	const dword k_most_seconds = 100;
	g_logon_event = CreateEventA(0, 0, 0, 0);
	HRESULT result = 0;
	for (long tries = 0; tries < 2; tries++)
	{
		g_logon = 0;
		result = XOnlineLogon((s_user *)players, (dword *)services, service_count, g_logon_event, &g_logon);
		note("XOnlineLogon: %x", result);
		if (result != E_OUTOFMEMORY)
			break;
	}
	if (FAILED(result))
		return false;
	result = run_task(g_logon, g_logon_event, k_most_seconds);
	note("the logon: %x", result);
	return result == k_online_logged_on;
}

bool sign_in(dword count, const dword *services, long service_count)
{
	s_user players[k_most_users];
	dword listed = list_accounts();
	memset(players, 0, sizeof(players));
	memcpy(players, g_accounts, MIN(count, listed) * sizeof(s_user));
	return sign_in_as(players, services, service_count);
}

s_user guest_of(const s_user *player)
{
	const dword k_first_guest = 1;                     // in the bits of k_guest_number_mask
	s_user guest = *player;
	guest.flags |= k_first_guest;
	return guest;
}

void sign_out()
{
	remove_task(g_logon);
	close_request(&g_logon);
	CloseHandle(g_logon_event);
	g_logon = 0;
}

// ---- how most programs begin and end

void start_client_at_home()
{
	start_at(first() ? ADDRESS(192, 0, 2, 1) : ADDRESS(192, 0, 2, 2), ADDRESS(192, 0, 2, 254), ADDRESS(192, 0, 2, 53), 0);
	start_client();
}

void start_with_accounts()
{
	start_client_at_home();
	put_accounts();
}

bool start_signed_in(const dword *services, long service_count)
{
	start_with_accounts();
	bool good = sign_in(1, services, service_count);
	if (good)
		add_task("the logon", g_logon, 0);
	return good;
}

void stop_all()
{
	stop_client();
	disk_note_files();
	stop_network();
}

void stop_signed_in()
{
	sign_out();
	stop_all();
}
