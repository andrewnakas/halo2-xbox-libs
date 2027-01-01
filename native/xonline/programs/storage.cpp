// The programs about storage: files at a server, which are either one block of memory or a whole folder. It sends a block and reads it back, asks for one that
// nobody has sent, sends a folder with the maps of a game, and lets the library install it in the usual place for such files, twice. Begin with storage.
#include "made_up_service.h"

static const dword k_services[] = { k_service_storage, k_service_signatures };          // the second one gives the key with which a folder is signed
static const qword k_date = 130000000000000000LL;
static void *g_task;              // of the present transfer
static byte g_data[40000], g_buffer[6000];

// The name of a file at the server: that of a user, or of the game.
struct s_path { wchar text[k_storage_text_most]; };
static s_path path_of(long facility, const wchar *name, qword team = 0)
{
	s_path path;
	char text[k_storage_text_most];
	dword size = k_storage_text_most;
	memset(&path, 0, sizeof(path));
	HRESULT result = XOnlineStorageCreateServerPath(facility, k_player_one, team, name, path.text, &size);
	for (dword i = 0; i < size; i++)
		text[i] = (char)path.text[i];
	note("XOnlineStorageCreateServerPath: %x, %s", result, text);
	return path;
}

// Lets a transfer that was just started run to its end, beside the logon, and notes how far it is whenever that has changed.
static HRESULT transfer(const char *what, HRESULT started)
{
	dword percent = 0, last = 0;
	qword done, total;
	HRESULT result;
	note("%s: %x", what, started);
	if (FAILED(started))
		return started;
	while ((result = XOnlineTaskContinue(g_task)) == 0)
	{
		if (SUCCEEDED(XOnlineStorageGetProgress(g_task, &percent, &done, &total)) && percent != last)
			note("%u percent, %u of %u bytes", last = percent, (dword)done, (dword)total);
		play(1);
	}
	note("it ends: %x", result);
	return result;
}

// The same once more if it fails, as a game would do, at most three times. Leaves the last task in g_task.
#define TRY(what, call) \
	for (long tries = 0; ; tries++) \
	{ \
		HRESULT result = transfer(what, call); \
		if (SUCCEEDED(result) || tries == 2) \
			break; \
		close_request(&g_task); \
	}

static void read_block(const wchar *name, dword room, long facility = k_facility_user)
{
	void *data = 0;
	dword size = 0, total = 0;
	s_time times[2];
	memset(times, 0, sizeof(times));
	memset(g_buffer, 0, sizeof(g_buffer));
	transfer("XOnlineStorageDownloadToMemory", XOnlineStorageDownloadToMemory(facility, 0, name, g_buffer, room, 0, g_logon_event,
		(s_file_task **)&g_task));
	if (g_task == 0)
		return;
	note("XOnlineStorageDownloadToMemoryGetResults: %x", XOnlineStorageDownloadToMemoryGetResults((s_file_task *)g_task, &data, &size, &total, &times[0], &times[1]));
	note("%u of %u bytes, in our buffer: %u", size, total, data == g_buffer);
	note_bytes("two dates", times, sizeof(times));
	note_digest("the buffer", g_buffer, sizeof(g_buffer));
	close_request(&g_task);
}

void storage()
{
	static const wchar k_save[] = { 's', 'a', 'v', 'e', 0 }, k_nothing[] = { 'n', 'o', 't', 'h', 'i', 'n', 'g', 0 }, k_maps[] = { 'm', 'a', 'p', 's', 0 };
	make_data(g_data, sizeof(g_data));
	if (start_signed_in(k_services, 2))
	{
		s_path save = path_of(k_facility_user, k_save), nothing = path_of(k_facility_user, k_nothing), maps = path_of(k_facility_title, k_maps);
		TRY("XOnlineStorageUploadFromMemory", XOnlineStorageUploadFromMemory(k_facility_user, 0, save.text, k_date, g_data, 5000, 0, g_logon_event, &g_task));
		close_request(&g_task);
		read_block(save.text, sizeof(g_buffer));
		read_block(save.text, 1000);                   // too little room
		read_block(nothing.text, sizeof(g_buffer));

		disk_make_folder("t:\\maps");
		disk_make_folder("t:\\maps\\more");
		disk_put_file("t:\\maps\\one.map", g_data, sizeof(g_data));
		disk_put_file("t:\\maps\\two.txt", "a text", 6);
		disk_put_file("t:\\maps\\more\\three.map", g_data, 777);
		TRY("XOnlineStorageUploadByServerPath", XOnlineStorageUploadByServerPath(k_facility_title, 0, maps.text, k_date, "t:\\maps\\", 0, g_logon_event, &g_task));
		close_request(&g_task);
		for (long i = 0; i < 2; i++)                   // the second time nothing has changed at the server
		{
			TRY("XOnlineStorageDownload", XOnlineStorageDownload(k_facility_title, 0, maps.text, 0, 0, g_logon_event, (s_install **)&g_task));
			close_request(&g_task);
		}
	}
	stop_signed_in();
}

// folder_and_back: sends a small folder, and lets the library install it. Each is tried three times if it does not work.
void folder_and_back()
{
	static const wchar k_maps[] = { 'm', 'a', 'p', 's', 0 };
	make_data(g_data, sizeof(g_data));
	if (start_signed_in(k_services, 2))
	{
		s_path maps = path_of(k_facility_title, k_maps);
		disk_make_folder("t:\\maps");
		disk_make_folder("t:\\maps\\more");
		disk_put_file("t:\\maps\\one.map", g_data, 2000);
		disk_put_file("t:\\maps\\more\\two.txt", "a text", 6);
		disk_put_file("t:\\maps\\$.$$$", "a part", 6);       // what an upload has left that was broken off: it is not sent
		TRY("XOnlineStorageUploadByServerPath", XOnlineStorageUploadByServerPath(k_facility_title, 0, maps.text, k_date, "t:\\maps\\", 0, g_logon_event, &g_task));
		close_request(&g_task);
		TRY("XOnlineStorageDownload", XOnlineStorageDownload(k_facility_title, 0, maps.text, 0, 0, g_logon_event, (s_install **)&g_task));
		close_request(&g_task);
	}
	stop_signed_in();
}

// storage_of_a_team: a player leaves a file for a team, reads it back, and does both once more. Each request names the teams of the player, for which the
// library first has to ask.
void storage_of_a_team()
{
	static const wchar k_plan[] = { 'p', 'l', 'a', 'n', 0 };
	static const dword k_team_services[] = { k_service_storage, k_service_signatures, k_service_teams };
	const qword k_team = 0x5000;
	make_data(g_data, sizeof(g_data));
	if (start_signed_in(k_team_services, 3))
	{
		s_path plan = path_of(k_facility_team, k_plan, k_team);
		for (long i = 0; i < 2; i++)
		{
			TRY("XOnlineStorageUploadFromMemory", XOnlineStorageUploadFromMemory(k_facility_team, 0, plan.text, k_date, g_data, 5000, 0, g_logon_event, &g_task));
			close_request(&g_task);
			read_block(plan.text, sizeof(g_buffer), k_facility_team);
		}
	}
	stop_signed_in();
}
