// The programs about what the service has for the game itself: whether there is new content for it, and a new version of the game. If the ticket server says
// that this version is too old, the game asks the library to start the update. That is a program of its own, on the hard disk or else on the disc, and to
// start it the console begins anew: so XOnlineTitleUpdate does not come back. Begin with new_content.
#include "made_up_service.h"
#include "win32_values.h"
#include <xboxkrnl/xboxkrnl.h>

struct s_content_task;
static const dword k_services[] = { k_service_content };
static const qword k_hour = 36000000000LL;             // in units of 100 ns
static s_content_task *g_task;    // of the present question

static void ask_for_content()
{
	finish("XOnlineOfferingIsNewContentAvailable", XOnlineOfferingIsNewContentAvailable(3, g_logon_event, &g_task), &g_task);
	close_request(&g_task);
}

// Puts an answer into the file in which the library looks before it asks. Nothing in this library does so: whatever else writes that file on a real console
// can forbid questions up to a time, and say from which time on content is new.
static void store_answer(qword not_before, qword since)
{
#pragma pack(push, 4)
	struct { dword title_id; byte country; dword reserved_8; qword since, not_before; } answer;      // s_content_record in src/xonline/content.cpp
#pragma pack(pop)
	const byte k_america = 0x67;
	c_cache *file;
	c_cache_task *task;
	memset(&answer, 0, sizeof(answer));
	answer.title_id = g_online.title_id;
	answer.country = k_america;
	answer.since = since;
	answer.not_before = not_before;
	g_online.cache_open(k_cache_kind_content, 0, g_logon_event, k_from_title, &file, &task);
	play_until_end(task);
	g_online.cache_store(file, task, &answer, 0, k_save_later);
	play_until_end(task);
	g_online.cache_save_and_close(file, task);
	play_until_end(task);
	close_task(task);
}

// new_content: asks before anybody has signed in, so that the console logs on alone for it, and twice after that. Then an earlier answer
// forbids a question; the next one says from when on content is new, and goes away when there is some.
void new_content()
{
	start_with_accounts();
	g_logon_event = CreateEventA(0, 0, 0, 0);
	ask_for_content();
	CloseHandle(g_logon_event);
	if (sign_in(1, k_services, 1))
	{
		add_task("the logon", g_logon, 0);
		ask_for_content();
		ask_for_content();
		qword now;
		GetSystemTimeAsFileTime(&now);
		store_answer(now + k_hour, 0);
		ask_for_content();
		store_answer(now, now - k_hour);
		ask_for_content();
		ask_for_content();
	}
	stop_signed_in();
}

// new_content_elsewhere: asks before anybody has signed in, and twice after that, the second time with a library that was started anew. After each logon notes
// which country the disk has for this console.
void new_content_elsewhere()
{
	start_with_accounts();
	g_logon_event = CreateEventA(0, 0, 0, 0);
	ask_for_content();
	CloseHandle(g_logon_event);
	for (long evening = 0; evening < 2; evening++)
	{
		if (evening > 0)
		{
			stop_client();
			start_client();
		}
		byte sector[k_settings_sector_size];
		if (sign_in(1, k_services, 1))
			ask_for_content();
		get_settings(g_online.settings, SETTINGS_FIRST(&g_online) + k_settings_machine, sector, sizeof(sector));
		note("the country on the disk: %x", *(const dword *)(sector + sizeof(s_machine)));
		sign_out();
	}
	stop_all();
}

// ---- the update

static void start_update()
{
	start_with_accounts();
	if (!sign_in(1, k_services, 1))
	{
		sign_out();
		note("XOnlineTitleUpdate: %x", XOnlineTitleUpdate(7));
	}
	stop_all();
}

// update_from_the_disk: the hard disk has an update. A program that is on the disc would have brought it.
void update_from_the_disk()
{
	disk_make_folder("t:\\$u");
	disk_put_file("t:\\$u\\update.xbe", "a program", 9);
	start_update();
}

// update_from_the_disc: there is none, so the program on the disc is started.
void update_from_the_disc() { start_update(); }

// ---- what the system does to start another program: src/xapilib/launch.cpp and title_update.cpp

extern "C"
{
	// The real one looks at the signature and at the versions for which the update is. Here every update is good.
	HRESULT __stdcall XapipUpdateDetectAndVerify(const char *name, dword title_id, dword version, dword)
	{
		byte attributes[0x40];
		note("is there an update %s for %x, version %u?", name, title_id, version);
		return GetFileAttributesExA("t:\\$u\\update.xbe", 0, attributes) ? 0 : E_FAIL;
	}

	void __stdcall XapipUpdateGetCurrentDDriveMapping(char *d_drive, dword size) { lstrcpynA(d_drive, "\\Device\\CdRom0", size); }

	long __stdcall XWriteTitleInfoNoReboot(const char *path, const char *d_drive, long with_d_drive, dword type, dword title_id, void *data)
	{
		const s_launch_data *page = (const s_launch_data *)data;
		note("next comes %s on %s, %d, of the type %u, from %x", path, d_drive != 0 ? d_drive : "its own drive", with_d_drive, type, title_id);
		note("it gets %u, %u, %u, %u, %x, %u, %u", page->type, page->number, page->parameter_1, page->parameter_2, page->title_id, page->reserved_14, page->version);
		return 0;
	}

	void __stdcall XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path) { note("drive D is %s, for %s", d_drive, path); }

	// The program that called this never goes on.
	void NTAPI HalReturnToFirmware(FIRMWARE_REENTRY how)
	{
		note("the console begins anew: %u", how);
		disk_note_files();
		note("the program has ended");
		for (;;)
			Sleep(1000000);
	}

	// Only an update that has failed, and a newer dashboard, come to these.
	int __stdcall XLaunchNewImageA(const char *, void *) { stop_with("there is no dashboard", 0); return 0; }
	dword __stdcall XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, dword type, dword title_id, void *data)
	{
		note("next comes the dashboard: %s on %s, of the type %u, from %x", path != 0 ? path : "the usual one", d_drive != 0 ? d_drive : "its own drive", type,
			title_id);
		note_digest("it gets", data, sizeof(s_launch_data));
		HalReturnToFirmware(HalQuickRebootRoutine);
		return 0;
	}
	void __stdcall XapipUpdateDashIfNecessary(void *) { stop_with("there is no dashboard", 0); }
}
