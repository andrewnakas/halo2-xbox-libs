// The part of the title that is online. It signs a player in, finds the other copy of the title through a match, exchanges packets with it, writes a
// statistic, and signs out. It calls the online library src/xonline (docs/NATIVE_ONLINE.md) and the sockets of the network library.
//
// Whatever needs a server takes many pictures, and the title must not wait. So each request gives back a task, which the title calls once for each picture
// until it has a result. g_step says what the title is at. Begin with online_begin and online_step.
#include "online_functions.h"
#include "network_functions.h"
#include "win32_functions.h"
#include "win32_values.h"
#include "accounts.h"
#include "title.h"

HRESULT __stdcall online_signature_install();

// What the server for matches says about a session, as far as the title needs it: the head of a row. The match server of a real service may have another
// one; this is that of ours, native/xonline/tests/match_server.py.
#pragma pack(push, 4)
struct s_found_session { dword size; qword session; byte key[16]; s_console_address host; };
#pragma pack(pop)

// What the two consoles tell each other, ten times a second.
struct s_our_packet { dword number; s_place place; };

enum e_step
{
	k_step_sign_in,
	k_step_offer,                 // the first console asks the server for a session
	k_step_search,                // the second one asks for sessions, again and again
	k_step_play,                  // both send each other packets
	k_step_write,                 // writes the statistic
	k_step_withdraw,              // the first console ends the session
	k_step_done
};

const word k_port = 1000;                              // of our packets. A port from 1000 to 1255 takes less room in them
const dword k_player_one = 0x1001, k_player_two = 0x1002;    // made up, as the servers have them
enum { k_question = 9, k_kind_of_match = k_query_number | 1, k_our_kind = 77, k_room_for_rows = 1024, k_most_rows = 4 };
enum { k_pictures_per_message = 6, k_pictures_per_search = 60, k_last_picture_of_match = 540 };
enum { k_board = 1, k_column_messages = 1 };
const long k_bytes_waiting = 0x4004667f;               // FIONREAD, a public command of ioctlsocket: how much can be read

static e_step g_step;
static bool g_offers;
static void *g_event;                                  // the library sets it when a call is worth it; the title calls at each picture anyway
static s_logon_task *g_logon;                          // runs as long as the player is signed in
static void *g_task;                                   // of the present request, 0 = none
static s_user g_player;
static qword g_session;
static bool g_has_session;
static dword g_socket = INVALID_SOCKET, g_other;       // g_other: the address of the other console, 0 = not known yet
static dword g_sent, g_received;
static s_place g_other_place;

bool online_begin(bool offers)
{
	static dword services[] = { k_service_matches, k_service_stats };
	s_user accounts[k_most_accounts], players[k_most_users];
	dword count = 0;

	g_offers = offers;
	online_signature_install();                        // on the console this runs before the title does, as the constructors do
	if (FAILED(XOnlineStartup(0)))
		return false;
	// On a real console there is an account already. The disk of the made-up one is empty
	if (offers)
		put_account(0, k_player_one, "player one", "key of the user!");
	else
		put_account(0, k_player_two, "player two", "the second key!!");

	XOnlineGetUsers(accounts, &count);
	if (count == 0)
		return false;
	g_player = accounts[0];
	memset(players, 0, sizeof(players));               // up to four players could sign in here
	players[0] = g_player;
	g_event = CreateEventA(0, 0, 0, 0);
	note("XOnlineLogon for %s: %x", g_player.name, XOnlineLogon(players, services, sizeof(services) / sizeof(services[0]), g_event, &g_logon));
	g_step = k_step_sign_in;
	return g_logon != 0;
}

const s_place *online_other() { return g_received != 0 ? &g_other_place : 0; }

// ---- requests

// Goes on with the present request. Returns 0 while it is under way, else its result, and notes that.
static HRESULT go_on(const char *what)
{
	HRESULT result = XOnlineTaskContinue(g_task);
	if (result != 0)
		note("%s: %x", what, result);
	return result;
}

static void close_request()
{
	XOnlineTaskClose(g_task);
	g_task = 0;
}

static void start_offer()
{
	s_query_attribute attribute;                       // by this the other console finds the session: a number that says which kind of match it is
	memset(&attribute, 0, sizeof(attribute));
	attribute.id = k_kind_of_match;
	attribute.value = k_our_kind;
	XOnlineMatchSessionCreate(1, 1, 0, 0, 1, &attribute, g_event, (s_match_task **)&g_task);          // one player is here, there is room for one more
	g_step = k_step_offer;
}

static void start_search()
{
	s_query_attribute attribute;
	memset(&attribute, 0, sizeof(attribute));
	attribute.id = k_kind_of_match;
	attribute.value = k_our_kind;
	XOnlineMatchSearch(k_question, k_most_rows, 1, &attribute, k_room_for_rows, g_event, (s_match_task **)&g_task);
}

static void start_statistic()
{
	s_stats_column column;
	s_stats_row row = { g_player.id, 0, k_board, 1, &column };
	memset(&column, 0, sizeof(column));
	column.id = k_column_messages;
	column.type = _column_dword;
	column.value = g_received;
	XOnlineStatWrite(1, &row, g_event, (s_stats_task **)&g_task);
	g_step = k_step_write;
}

// ---- from console to console

// Both consoles of a match know its number and its key. With them the network library opens a protected channel by itself when the first packet goes out.
static void open_match(qword session, const void *key)
{
	s_socket_address own;

	g_session = session;
	g_has_session = true;
	note("XNetRegisterKey: %d", XNetRegisterKey((s_block8 *)&g_session, key));
	g_socket = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&own, 0, sizeof(own));
	own.family = AF_INET;
	own.port = htons(k_port);
	note("a socket: %d", bind(g_socket, &own, sizeof(own)));
	g_step = k_step_play;
}

static void send_place(const s_place *place)
{
	s_our_packet message = { ++g_sent, *place };
	s_socket_address to;

	memset(&to, 0, sizeof(to));
	to.family = AF_INET;
	to.port = htons(k_port);
	to.address = g_other;
	sendto(g_socket, (char *)&message, sizeof(message), 0, &to, sizeof(to));
}

// Takes all messages that have come. The first console learns from them where the other one is.
static void receive_places()
{
	for (;;)
	{
		s_our_packet message;
		s_socket_address from;
		long size = sizeof(from);
		dword waiting = 0;

		ioctlsocket(g_socket, k_bytes_waiting, &waiting);
		if (waiting == 0 || recvfrom(g_socket, (char *)&message, sizeof(message), 0, &from, &size) != sizeof(message))
			return;
		if (g_other == 0)
			g_other = from.address;
		if (g_received++ == 0)
			note("the first message of the other console: number %u, %u, %u", message.number, message.place.x, message.place.y);
		g_other_place = message.place;
	}
}

// ---- the steps

// The answer to a search: takes the first session, if there is one.
static void take_found_session()
{
	byte **rows;
	dword count = 0;

	if (FAILED(XOnlineMatchSearchGetResults((s_match_task *)g_task, &rows, &count)) || count == 0)
		return;
	s_found_session found;
	memcpy(&found, rows[0], sizeof(found));
	open_match(found.session, found.key);
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&found.host, (s_block8 *)&g_session, &g_other));
}

static void take_own_session()
{
	qword session;
	byte key[16];

	if (SUCCEEDED(XOnlineMatchSessionGetInfo((s_match_task *)g_task, &session, (xuid_t *)key)))
		open_match(session, key);
}

void online_step(dword picture, const s_place *own)
{
	HRESULT result = XOnlineTaskContinue(g_logon);     // as long as the player is signed in: the task keeps the connection and brings news

	switch (g_step)
	{
	case k_step_sign_in:
		if (result == 0)
			break;
		note("signed in: %x, at picture %u", result, picture);
		if (result != k_online_logged_on)
			g_step = k_step_done;
		else if (g_offers)
			start_offer();
		else
			g_step = k_step_search;
		break;
	case k_step_offer:
		if (go_on("the match is offered") == 0)
			break;
		take_own_session();
		close_request();
		break;
	case k_step_search:
		if (g_task == 0)
		{
			if (picture % k_pictures_per_search == 0)
				start_search();
		}
		else if (go_on("the search") != 0)
		{
			take_found_session();
			close_request();
		}
		break;
	case k_step_play:
		receive_places();
		if (g_other != 0 && picture % k_pictures_per_message == 0)
			send_place(own);
		if (picture == k_last_picture_of_match)
		{
			note("messages: %u sent, %u received", g_sent, g_received);
			start_statistic();
		}
		break;
	case k_step_write:
		if (go_on("the statistic is written") == 0)
			break;
		close_request();
		g_step = k_step_done;
		if (g_offers)
		{
			XOnlineMatchSessionDelete(g_session, g_event, (s_match_task **)&g_task);
			g_step = k_step_withdraw;
		}
		break;
	case k_step_withdraw:
		if (go_on("the match is over") == 0)
			break;
		close_request();
		g_step = k_step_done;
		break;
	case k_step_done:
		break;
	}
}

void online_end()
{
	note("signs out, all done: %u", g_step == k_step_done);
	if (g_task != 0)
		close_request();
	if (g_socket != INVALID_SOCKET)
		closesocket(g_socket);
	if (g_has_session)
		note("XNetUnregisterKey: %d", XNetUnregisterKey((s_block8 *)&g_session));
	XOnlineTaskClose(g_logon);                         // this signs the player out
	note("XOnlineCleanup: %x", XOnlineCleanup());
	CloseHandle(g_event);
}
