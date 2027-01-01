// The program about parts of the online library that work but that nothing in it starts: tasks for folders, answers of the web that come in parts, a request
// for the presence server with a record for its answer, a few calls about the files in which it keeps things, and the names of games when one has to go, and
// a signature that cannot be made. Begin with single_calls.
#include "made_up_service.h"
#include "xonline_cache.h"
#include "signatures.h"

static const dword k_services[] = { k_service_content };
static const dword k_timeout = 30000, k_answer_size = 5000, k_part_size = 2000, k_tag = 1;          // the tag means nothing
static char g_path[0x104], g_target[0x104], g_name[0x200];

// ---- tasks for folders

// Tasks of ours, which the library runs for what it finds: notes the name, and has ended with its second step.
struct s_note_task { task_step run, cleanup; void *event; dword steps; const char *what, *name; };
struct c_client_with_notes : c_client
{
	HRESULT note_name(s_task *task)
	{
		s_note_task *own = (s_note_task *)task;
		if (own->steps++ % 2 == 0)
			return 0;
		note("%s: %s", own->what, own->name);
		return k_online_done;
	}
};

static s_note_task note_task(const char *what, const char *name)
{
	task_step step = static_cast<HRESULT (c_client::*)(s_task *)>(&c_client_with_notes::note_name);
	s_note_task made = { step, 0, g_logon_event, 0, what, name };
	return made;
}

static void find_files(const char *pattern, long kinds, dword steps)
{
	s_note_task each = note_task("found", g_path), last = note_task("the last task", pattern);
	s_folder_task *task = (s_folder_task *)g_online.memory_allocate_cleared(sizeof(s_folder_task), k_tag);
	HRESULT result = 0;
	strcpy(g_path, pattern);
	note("folder_task_init: %x", g_online.folder_task_init(k_folder_find, g_path, strlen(g_path), sizeof(g_path), g_name, kinds, &each, &last, g_logon_event,
		task));
	while (steps-- > 0 && (result = XOnlineTaskContinue(task)) == 0) {}
	note("the search: %x", result);
	close_task(task);                                  // ends the search, also in the middle
}

static void walk(dword steps)
{
	s_walk_task *task = (s_walk_task *)g_online.memory_allocate_cleared(sizeof(s_walk_task), k_tag);
	s_note_task folder = note_task("a folder", g_path), file = note_task("a file in", g_target);
	HRESULT result = 0;
	strcpy(g_path, "t:\\tree\\");
	strcpy(g_target, "u:\\copy\\");
	note("folder_walk_init: %x", g_online.folder_walk_init(g_path, g_target, sizeof(g_path), 0, &folder, &file, g_logon_event, task));
	while (steps-- > 0 && (result = XOnlineTaskContinue(task)) == 0) {}
	note("the walk: %x", result);
	close_task(task);
}

static void folders()
{
	enum { k_files = 1, k_folders = 2 };               // for a search
	disk_make_folder("t:\\tree");
	disk_make_folder("t:\\tree\\inner");
	disk_make_folder("t:\\tree\\inner\\deep");
	disk_put_file("t:\\tree\\one.txt", "1", 1);
	disk_put_file("t:\\tree\\two.map", "2", 1);
	disk_put_file("t:\\tree\\inner\\deep\\three.txt", "3", 1);
	find_files("t:\\tree\\*.*", k_files | k_folders, 100);
	find_files("t:\\tree\\*.*", k_files, 100);
	find_files("t:\\tree\\*.*", k_folders, 2);
	walk(100);
	walk(5);
}

// ---- requests

// Starts a request for the page that gives k_answer_size bytes, with room for only a part of them.
static s_request *ask(dword room)
{
	s_request *request = 0;
	note("web_request_send: %x", g_online.web_request_send(k_service_content, 0, "/made-up/bytes", 0, &room, 0, 0, 0, 0, k_timeout, g_logon_event, 0, &request));
	return request;
}

// An answer that comes in parts. The server wants time between two calls, so that the second request has to wait.
static void request_by_parts()
{
	for (long i = 0; i < 2; i++)
	{
		s_request *request = ask(k_part_size);
		byte *data;
		dword size;
		HRESULT result;
		if (request == 0)
			return;
		note("it waits for %u milliseconds", request->delay);
		request->flags |= k_request_by_parts;
		while ((result = play_until_end(request)) == k_request_part_ready)
		{
			g_online.web_request_get_results(request, &data, &size, 0, 0, 0, 0);
			note_digest("a part", data, size);
		}
		note("it ends: %x", result);
		close_task(request);
	}
}

// The run of a friends task that waits for one request, with a task of ours behind it, and copies parts of the answer.
static void request_of_friends()
{
	static byte copy[0x54];                            // s_reply_copy in src/xonline/friends_requests.cpp
	s_note_task after = note_task("behind the request", "a task");
	s_friends_task task;
	HRESULT result;
	memset(&task, 0, sizeof(task));
	note("without a request: %x", g_online.friends_request_run(&task));
	task.requests = (s_open_request *)g_online.memory_allocate_cleared(sizeof(s_open_request), k_tag);
	task.requests->request = ask(k_answer_size + 0x400);
	if (task.requests->request == 0)
		return;
	task.requests->request->stream.after = (s_task *)&after;
	task.copy = (s_reply_copy *)copy;
	while ((result = g_online.friends_request_run(&task)) == 0)
		play(1);
	note("friends_request_run: %x, is it still there: %u", result, task.requests != 0);
	note_bytes("the copy", copy, sizeof(copy));
}

// ---- files in which the library keeps things

static void kept_files()
{
	c_cache *cache = g_online.caches[k_cache_kind_services];
	s_transfer transfer, *own = (s_transfer *)g_online.memory_allocate_cleared(sizeof(s_transfer), k_tag);
	s_socket_transfer *connection = (s_socket_transfer *)g_online.memory_allocate_cleared(sizeof(s_socket_transfer), k_tag);
	c_range part;                                      // the first block
	note("the file is open: %u, the task that has opened it: %u", cache != 0, g_online.cache_get_open_task(cache) != 0);
	note("read_part: %x", cache->read_part(&part, &transfer));
	note("it ends: %x", play_until_end(&transfer));
	note("bytes: %u", transfer.done);
	g_online.services_file_delete();
	note("the file is open: %u", g_online.caches[k_cache_kind_services] != 0);
	g_online.file_transfer_free(own);
	g_online.socket_transfer_free(connection);
}

// ---- the names of games

static void note_names(const c_title_names *names)
{
	note("names: %u, bytes: %u", names->count, names->used);
	for (dword i = 0; i < names->count; i++)
	{
		note("of the game %x", names->items[i].title_id);
		if (names->items[i].name != 0)
			note_bytes("it is", names->items[i].name, lstrlenW(names->items[i].name) * sizeof(wchar));
	}
}

// The library drops a name when the entry list or the space for names fills up. Here the test calls drop_name directly with three names.
// The running game goes first, then the first entry.
static void names_of_games()
{
	static const dword k_own_title = 0x12345678;
	static const wchar k_names[3][5] = { { 'o', 'n', 'e', 0 }, { 't', 'h', 'i', 's', 0 }, { 't', 'w', 'o', 0 } };
	static const dword k_titles[3] = { 0x11112222, k_own_title, 0x12349999 };
	static c_title_names names;
	names.init_names(&g_online, k_own_title);
	for (long i = 0; i < 3; i++)
		names.ask_for_name(k_titles[i], 1);
	for (long i = 0; i < 3; i++)
		names.store_name(k_titles[i], 1, k_names[i]);
	note_names(&names);
	for (long i = 0; i < 2; i++)
	{
		note("drop_name: %x", names.drop_name());
		note_names(&names);
	}
}

// ---- a signature that cannot be made

void signature_file_give_up();                         // src/xonlines/signature_file.cpp

// Begins a signature file and wants the digest of a file that is not on the disk. The entry is taken out again, and the whole file is given up.
static void digest_of_nothing()
{
	note("XcsCreateSignatureFile: %x", XcsCreateSignatureFile("t:\\signatures.xbx", "t:\\"));
	note("XcsSetSignatureFileInformationEx: %x", XcsSetSignatureFileInformationEx(g_online.title_id, 0, 0, 0, 0, 0, 0));
	note("XcsRegisterSignatureWithData: %x", XcsRegisterSignatureWithData(k_number_later, k_signature_of_part | k_signature_made_here, 0, 0, "nothing.txt", 0, 0,
		0, 0));
	signature_file_give_up();
}

void single_calls()
{
	if (start_signed_in(k_services, 1))
	{
		note("the content service is at %x, that for teams at %x", g_online.network_get_service_address(k_service_content),
			g_online.network_get_service_address(k_service_teams));      // the logon has not asked for the second one
		names_of_games();
		folders();
		request_by_parts();
		request_of_friends();
		kept_files();
		digest_of_nothing();
	}
	stop_signed_in();
}
