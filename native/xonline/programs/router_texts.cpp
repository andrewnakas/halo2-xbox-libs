// The program of the run `router_texts`: reads what a home router says and writes what it gets, with the functions of router_text.cpp in the order in
// which router_task.cpp calls them. The texts come from native/xonline/tests/texts.py, which also reads the request.
#include "made_up_service.h"

static s_router_task g_task;

// Gets a text of the made-up router into the buffer of the task.
static void get_text(const char *name)
{
	g_task.received = ask_server(k_text_port, name, strlen(name), g_task.buffer, sizeof(g_task.buffer) - 1);
	g_task.buffer[g_task.received] = 0;
}

void router_texts()
{
	static const char *const k_answers[] = { "answer", "answer with a name", "answer without a location", "answer from elsewhere" };
	static const char *const k_descriptions[] = { "description", "description with a path", "description of nothing" };
	static const struct { const char *name; dword status; } k_replies[] = { { "reply", 200 }, { "taken", 500 }, { "refused", 500 }, { "reply", 404 } };
	start_at(ADDRESS(192, 0, 2, 1), ADDRESS(192, 0, 2, 254), 0, 0);
	start_client();
	static s_logon_task logon;    // through it router_take_service finds the task
	logon.router_task_memory = &g_task;
	g_online.current = &logon;
	g_task.address = ADDRESS(192, 0, 2, 254);
	g_task.port = 3074;

	for (dword i = 0; i < sizeof(k_answers) / sizeof(k_answers[0]); i++)
	{
		get_text(k_answers[i]);
		long result = g_online.router_read_search_answer(&g_task);
		note("%s: %x, port %u, path %s", k_answers[i], result, g_task.description_port, g_task.description_path);
	}
	for (dword i = 0; i < sizeof(k_descriptions) / sizeof(k_descriptions[0]); i++)
	{
		get_text(k_descriptions[i]);
		long result = g_online.router_read_description(&g_task);
		note("%s: %x, port %u, path %s, over PPP: %u", k_descriptions[i], result, g_task.control_port, g_task.control_path, g_task.is_ppp);
	}

	g_online.router_write_request(&g_task, 3074);
	char read[200];
	dword size = ask_server(k_text_port, g_task.body, g_task.body_size, read, sizeof(read) - 1);
	read[size] = 0;
	note("the router reads: %s", read);

	for (dword i = 0; i < sizeof(k_replies) / sizeof(k_replies[0]); i++)
	{
		get_text(k_replies[i].name);
		note("%s with status %u: %x", k_replies[i].name, k_replies[i].status, g_online.router_read_reply(&g_task, k_replies[i].status));
	}
	for (g_task.tries = 1; g_task.tries < 6; g_task.tries++)
	{
		g_online.router_choose_port(&g_task);
		note("another port: %u", g_task.outer_port);
	}
	stop_client();
	stop_network();
}
