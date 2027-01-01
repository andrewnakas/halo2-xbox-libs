// The programs about matches. `matches` is for two consoles: the first one offers a session at the server for matches, the second one looks for sessions, finds
// that one, and joins. The server only brings them together: what the players then do goes from console to console, through a channel that is opened with the
// key of the session. `many_sessions` shows how many sessions one console can have. Begin with be_the_host and be_the_guest.
#include "made_up_service.h"
#include "network_functions.h"

// The head of a row in the answer to a search. The library only reads its size; the rest is for the game, and here it is what the made-up server puts
// there (native/xonline/tests/match_server.py): what the console has told that offers the session.
#pragma pack(push, 4)
struct s_found_session
{
	dword size;
	qword session;
	byte key[16];
	s_console_address host;
	dword public_open, private_open, public_filled, private_filled;
};
#pragma pack(pop)
CHECK_SIZE(s_found_session, 0x50);

static const dword k_services[] = { k_service_matches };
const word k_game_port = 1000;
const long k_bytes_waiting = 0x4004667f;               // FIONREAD, a command of ioctlsocket: how much can be read
static s_match_task *g_task;      // of the present request

// The attributes of the session: a number, a text, some bytes, and an empty one.
static void set_attributes(s_query_attribute *attributes)
{
	static const byte k_bytes[] = { 1, 2, 3, 4, 5 };
	memset(attributes, 0, 4 * sizeof(*attributes));
	attributes[0].id = k_query_number | 1;
	attributes[0].value = 0x123456789abcLL;
	attributes[1].id = k_query_text | 2;
	attributes[1].text = k_foreign_text;
	attributes[2].id = k_query_bytes | 3;
	attributes[2].data = k_bytes;
	attributes[2].size = sizeof(k_bytes);
	attributes[3].id = k_query_null | 4;
}

static dword open_game_socket()
{
	s_socket_address own;
	dword handle = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&own, 0, sizeof(own));
	own.family = AF_INET;
	own.port = htons(k_game_port);
	note("a socket for the game: %d", bind(handle, &own, sizeof(own)));
	return handle;
}

static void send_text(dword socket, dword address, const char *text)
{
	s_socket_address to;
	memset(&to, 0, sizeof(to));
	to.family = AF_INET;
	to.port = htons(k_game_port);
	to.address = address;
	note("sends %s: %d", text, sendto(socket, (char *)text, strlen(text) + 1, 0, &to, sizeof(to)));
}

// Plays until a datagram has come from another console, at most for some seconds. Returns the address of its sender, 0 if none has come.
static dword receive_text(dword socket, dword seconds)
{
	for (dword frame = 0; frame < seconds * 50; frame++)
	{
		s_socket_address from;
		long size = sizeof(from);
		char text[64];
		dword waiting = 0;
		ioctlsocket(socket, k_bytes_waiting, &waiting);
		if (waiting != 0 && recvfrom(socket, text, sizeof(text), 0, &from, &size) > 0)
		{
			note("the other console says %s", text);
			return from.address;
		}
		play(1);
	}
	note("the other console says nothing");
	return 0;
}

// The console that offers the session: it lets one player in, tells the server so, sees the player leave, and ends the session.
static void be_the_host()
{
	s_query_attribute attributes[4];
	qword session;
	byte key[16];
	set_attributes(attributes);
	for (long i = 0; i < 3; i++)                       // a game tries again
	{
		if (finish("XOnlineMatchSessionCreate", XOnlineMatchSessionCreate(1, 7, 0, 2, 4, attributes, g_logon_event, &g_task), &g_task) == k_online_done)
			break;
		close_request(&g_task);
	}
	if (g_task == 0)
		return;
	memset(key, 0, sizeof(key));
	note("XOnlineMatchSessionGetInfo: %x", XOnlineMatchSessionGetInfo(g_task, &session, (xuid_t *)key));
	close_request(&g_task);
	note_bytes("the session", &session, sizeof(session));
	note_bytes("its key", key, sizeof(key));
	note("XNetRegisterKey: %d", XNetRegisterKey((s_block8 *)&session, key));

	dword socket = open_game_socket();
	dword player = receive_text(socket, 60);
	if (player != 0)
	{
		send_text(socket, player, "welcome");
		attributes[0].value = 5;                       // only what has changed goes out
		attributes[0].changed = 1;
		finish("XOnlineMatchSessionUpdate", XOnlineMatchSessionUpdate(session, 2, 6, 1, 1, 4, attributes, g_logon_event, &g_task), &g_task);
		close_request(&g_task);
		receive_text(socket, 60);
		finish("XOnlineMatchSessionUpdate", XOnlineMatchSessionUpdate(session, 1, 7, 0, 2, 4, attributes, g_logon_event, &g_task), &g_task);
		close_request(&g_task);
	}
	finish("a session of nobody", XOnlineMatchSessionUpdate(12345, 1, 7, 0, 2, 4, attributes, g_logon_event, &g_task), &g_task);
	finish("XOnlineMatchSessionDelete", XOnlineMatchSessionDelete(session, g_logon_event, &g_task), &g_task);
	close_request(&g_task);
	finish("once more", XOnlineMatchSessionDelete(session, g_logon_event, &g_task), &g_task);
	note("XNetUnregisterKey: %d", XNetUnregisterKey((s_block8 *)&session));
	closesocket(socket);
}

// The attributes of the rows, in the order in which the server has them.
static const s_query_column k_columns[4] = { { k_query_number, 8 }, { k_query_text, 32 }, { k_query_bytes, 6 }, { k_query_bytes, 4 } };

// Notes the sessions that a search has found, and keeps the last one. Returns how many there are.
static dword note_sessions(s_found_session *last)
{
	byte **rows;
	dword count;
	note("XOnlineMatchSearchGetResults: %x", XOnlineMatchSearchGetResults(g_task, &rows, &count));
	for (dword i = 0; i < count; i++)
	{
		byte record[8 + 32 + 2 + 6 + 2 + 4];
		memcpy(last, rows[i], sizeof(*last));
		note("a session of %a, public %u of %u, private %u of %u", last->host.address, last->public_filled, last->public_filled + last->public_open,
			last->private_filled, last->private_filled + last->private_open);
		note_bytes("its number", &last->session, sizeof(last->session));
		memset(record, 0, sizeof(record));
		note("XOnlineMatchSearchParse: %x", XOnlineMatchSearchParse((s_match_row *)rows[i], 0, k_columns, record));
		note_bytes("its attributes", record, sizeof(record));
	}
	return count;
}

// The console that looks for a session: it tries up to five searches. It joins a session, looks it up by ID, then leaves.
static void be_the_guest()
{
	s_query_attribute wanted[2];
	s_found_session found;
	qword session;
	dword host, count = 0;
	memset(wanted, 0, sizeof(wanted));
	wanted[0].id = k_query_number | 1;
	wanted[0].value = 0x123456789abcLL;
	wanted[1].id = k_query_null | 4;
	dword room = XOnlineMatchSearchResultsLen(4, 4, k_columns);
	note("room for four rows: %u", room);
	for (long i = 0; i < 5 && count == 0; i++)
	{
		play(100);
		if (finish("XOnlineMatchSearch", XOnlineMatchSearch(9, 4, 2, wanted, room, g_logon_event, &g_task), &g_task) == k_online_done)
			count = note_sessions(&found);
		close_request(&g_task);
	}
	if (count == 0)
		return;
	session = found.session;
	note("XNetRegisterKey: %d", XNetRegisterKey((s_block8 *)&session, found.key));
	note("XNetXnAddrToInAddr: %d", XNetXnAddrToInAddr(&found.host, (s_block8 *)&session, &host));
	dword socket = open_game_socket();
	send_text(socket, host, "let me in");
	receive_text(socket, 5);
	play(200);
	finish("XOnlineMatchSessionFindFromID", XOnlineMatchSessionFindFromID(found.session, g_logon_event, &g_task), &g_task);
	note_sessions(&found);
	close_request(&g_task);
	send_text(socket, host, "goodbye");
	play(25);
	note("XNetUnregisterKey: %d", XNetUnregisterKey((s_block8 *)&session));
	closesocket(socket);
}

void matches()
{
	if (start_signed_in(k_services, 1))
	{
		if (first())
			be_the_host();
		else
			be_the_guest();
	}
	stop_signed_in();
}

// many_sessions: a console offers five sessions, one after the other. The library knows only the last four that it has offered or changed. The first one
// is changed before the fifth is offered, so it is the second one that this console may not change any longer.
void many_sessions()
{
	const long k_count = 5;
	qword sessions[k_count];
	xuid_t key[2];                                     // room for the 16 bytes of a key
	if (start_signed_in(k_services, 1))
	{
		for (long i = 0; i < k_count; i++)
		{
			if (i == k_count - 1)
			{
				finish("the first one changes", XOnlineMatchSessionUpdate(sessions[0], 2, 6, 0, 2, 0, 0, g_logon_event, &g_task), &g_task);
				close_request(&g_task);
			}
			finish("XOnlineMatchSessionCreate", XOnlineMatchSessionCreate(1, 7, 0, 2, 0, 0, g_logon_event, &g_task), &g_task);
			XOnlineMatchSessionGetInfo(g_task, &sessions[i], key);
			close_request(&g_task);
		}
		for (long i = 0; i < k_count; i++)
		{
			finish("XOnlineMatchSessionUpdate", XOnlineMatchSessionUpdate(sessions[i], 3, 5, 0, 2, 0, 0, g_logon_event, &g_task), &g_task);
			close_request(&g_task);
		}
	}
	stop_signed_in();
}
