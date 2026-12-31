// What the programs of this folder share: the players, the way to the small made-up servers, how to begin and end the online library and let its tasks run,
// and the disk. Each program is a run of the tests; more_programs.cpp has the list. The servers are in native/xonline/tests, in Python.
#pragma once
#include "online_functions.h"
#include "basics.h"
#include "disk.h"

// ---- the players, as the servers know them (USERS in presence_server.py)

enum
{
	k_player_one = 0x1001, k_player_two = 0x1002,      // have accounts on this console
	k_anna = 0x3001, k_boris, k_carla, k_dora          // play elsewhere
};
static inline s_user_id user(dword number)
{
	s_user_id made = { number, 0 };
	return made;
}

// A text with two letters that take more than one byte in UTF-8: u with two dots, and the sign of the euro.
static const wchar k_foreign_text[] = { 'O', 'n', 'e', ' ', 0xfc, 0x20ac, 0 };

// ---- ask_server.cpp

enum
{
	k_ticket_port = 88,           // the port of Kerberos
	k_text_port = 7001,           // gives texts by their names, and reads heads and requests
	k_package_port = 7003,        // gives the parts of a packed file
};

// Sends a question to the port of a server, in one datagram, and waits for the answer. Returns its size, 0 if none has come after five seconds.
dword ask_server(word port, const void *question, dword size, void *answer, dword room);

// ---- starting.cpp

extern c_client *g_online_client;                      // src/xonline/client.cpp: the object that all methods of the library belong to
#define g_online (*g_online_client)
extern c_client *g_client_object;                      // the same for the programs of native/xnet/programs

void start_client();                                   // XOnlineStartup
void stop_client();
void note_digest(const char *what, const void *data, dword size);
void make_data(byte *data, dword size);                // bytes without much order, DATA in runs_storage.py
HRESULT run_task(void *task, void *event, dword most_seconds);      // until it has a result
void close_task(void *task);

// The tasks that go on side by side, as in a game: `play` calls each of them once in a frame of 20 milliseconds, and notes when one has another result
// than before. Without news of its own a task has the result 0, k_online_logged_on or k_online_idle; `news` is called when it says k_online_news.
void add_task(const char *name, void *task, void (*news)());
void remove_task(void *task);
void play(dword frames);
HRESULT play_until_end(void *task);                    // plays until this task, one of these or another one, has ended; removes it. Returns its result
HRESULT finish(const char *what, HRESULT started, void *task_place);          // the same for the task of a request that was just started, with notes
void close_request(void *task_place);                  // closes the task that is there, if there is one, and forgets it

void put_accounts();                                   // on the disk: player one and player two, or on the second console of a run only the latter
extern s_user g_accounts[];                            // the accounts of the console, as XOnlineGetUsers lists them
extern s_logon_task *g_logon;
extern void *g_logon_event;
dword list_accounts();                                 // fills g_accounts and notes them. Returns how many there are
bool sign_in(dword count, const dword *services, long service_count);          // lists the accounts, and signs in with so many of them
bool sign_in_as(const s_user *players, const dword *services, long service_count);     // with these four players, some of whom may be empty
void sign_out();
s_user guest_of(const s_user *player);                 // somebody without an account, who plays on that of this player: a flag tells them apart

// How most programs begin and end. start_signed_in signs in with the first account, and lets the task of the logon go on beside the others.
void start_client_at_home();                           // with an address of its own behind the router
void start_with_accounts();                            // the same, with the accounts on the disk
bool start_signed_in(const dword *services, long service_count);
void stop_signed_in();
void stop_all();                                       // without signing out; notes the files on the disk

// ---- friends.cpp

// Starts the tasks for friends, which go on beside that of the logon, and ends them again. `news` is called when the list has changed; it may be 0.
void begin_friends(void (*news)());
void end_friends();
