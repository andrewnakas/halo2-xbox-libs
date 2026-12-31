// The program of the run `tickets`: gets the tickets of a logon from a made-up ticket server and shows one to a made-up service. The functions
// under test are those of kerberos_requests.cpp, with the coder of the messages below them. The server (native/xonline/tests/ticket_server.py) takes
// each message apart and looks at all that is in it. The order is that of a logon, see src/xonline/README.md.
#include "made_up_service.h"

static byte g_message[0x600], g_reply[0x600];
static dword g_size;                    // of the reply

// Sends the message and waits for the reply. `what`: for the note.
static void ask(const char *what, long built, dword size)
{
	note("%s: %x, %u bytes", what, built, size);
	g_size = ask_server(k_ticket_port, g_message, size, g_reply, sizeof(g_reply));
}

static void note_time(const char *what, int64 time)
{
	note("%s: %x %x", what, (dword)(time >> 32), (dword)time);
}

static void note_ticket(const s_ticket *ticket)
{
	note("for %s, a name of kind %s, in %s; ticket service in %s", ticket->client_name + strlen(ticket->client_name) + 1, ticket->client_name,
		ticket->client_realm, ticket->server_realm);
	note("console %x, users %x %x, %u bytes", (dword)ticket->machine_id, (dword)ticket->user_ids[0], (dword)ticket->user_ids[1], ticket->ticket_size);
	note_bytes("key", ticket->key, sizeof(ticket->key));
	note_time("from", ticket->start);
	note_time("to", ticket->end);
}

// Fills in an account as the library keeps it.
static void make_account(s_account *account, dword id, const char *name, const char *key)
{
	memset(account, 0, sizeof(*account));
	account->id = id;
	lstrcpynA(account->name, name, sizeof(account->name));
	lstrcpynA(account->domain, "names.example", sizeof(account->domain));
	lstrcpynA(account->realm, "TICKETS.EXAMPLE", sizeof(account->realm));
	memcpy(account->key, key, sizeof(account->key));
}

static void get_services(s_ticket *ticket, s_services_ticket *services)
{
	dword size = sizeof(g_message);
	long result = g_online.services_ticket_encode_request(ticket, g_message, &size, services);
	ask("asks for the services", result, size);
	result = g_online.services_ticket_decode_reply(ticket, g_reply, g_size, services);
	note("the reply: %x, status %x, address %a, limits %x", result, services->status, services->address, services->send_limits);
	note("for %s, %u bytes, user %x %x", services->client_name + strlen(services->client_name) + 1, services->ticket_size, services->user_results[0],
		services->user_flags[0]);
	note_bytes("key", services->key, sizeof(services->key));
}

void tickets()
{
	static s_ticket for_user, for_console;
	static s_services_ticket few, many;
	s_account account;
	start_at(ADDRESS(192, 0, 2, 1), 0, 0, 0);
	start_client();

	// a user: the server first wants to see some data of its own again, then says that the clock is wrong, then gives the ticket
	make_account(&account, k_player_one, "player one", "key of the user!");
	for (long i = 0; i < 3; i++)
	{
		dword size = sizeof(g_message);
		long result = g_online.ticket_encode_request(0, &account, g_message, &size, &for_user);
		ask("asks for a user", result, size);
		result = g_online.ticket_decode_reply(g_reply, g_size, &for_user);
		int64 now;
		GetSystemTimeAsFileTime(&now);
		note("the reply: %x, %u bytes for the next request", result, for_user.error_data_size);
		note_time("the clock", now);
	}
	note_ticket(&for_user);

	// the console, on top of that ticket. Its own account comes along
	make_account(&account, 0x2001, "console", "key of the box!!");
	for_console.previous = &for_user;
	dword size = sizeof(g_message);
	long result = g_online.ticket_encode_request(1, &account, g_message, &size, &for_console);
	ask("asks for the console", result, size);
	note("the reply: %x", g_online.ticket_decode_reply(g_reply, g_size, &for_console));
	note_ticket(&for_console);
	if (for_console.account != 0)
	{
		note("account %x, name %s, domain %s, realm %s", (dword)for_console.account->id, for_console.account->name, for_console.account->domain,
			for_console.account->realm);
		note_bytes("key", for_console.account->key, sizeof(for_console.account->key));
		g_online.heap_free(for_console.account);
	}

	// three services. The server knows them in another order, and one not at all
	few.count = 3;
	few.ids[0] = 6;
	few.ids[1] = 2;
	few.ids[2] = 0x10001;
	get_services(&for_console, &few);
	for (dword i = 0; i < few.count; i++)
		note("service %x: %x, port %u", few.ids[i], few.results[i], few.ports[i]);

	// fourteen: then short and long numbers have lists of their own
	many.count = 14;
	for (dword i = 0; i < k_short_list_count; i++)
		many.short_ids[i] = (byte)(i + 1);
	many.long_ids[0] = 0x10001;
	many.long_ids[1] = 0x10002;
	get_services(&for_console, &many);
	for (dword i = 0; i < k_short_list_count; i++)
		note("service %x: %x, port %u", many.short_ids[i], many.results[i], many.short_ports[i]);
	for (dword i = 0; i < 2; i++)
		note("service %x: %x, port %u", many.long_ids[i], many.long_results[i], many.long_ports[i]);

	// the ticket is shown to a service, with a digest; the answer has another one
	int64 time;
	byte data[20], answer[20];
	memset(answer, 0, sizeof(answer));
	for (dword i = 0; i < sizeof(data); i++)
		data[i] = (byte)(i * 11);
	size = sizeof(g_message);
	result = g_online.service_encode_request(&few, &time, data, sizeof(data), g_message, &size);
	ask("shows the ticket", result, size);
	note("the reply: %x", g_online.service_decode_reply(&few, &time, 1, answer, sizeof(answer), g_reply, g_size));
	note_bytes("what the service says", answer, sizeof(answer));
	stop_client();
	stop_network();
}
