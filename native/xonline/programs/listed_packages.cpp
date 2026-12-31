// The program about packages that come from a list of servers, encrypted. The calls of the online library for it are not in the game, so nothing in the
// library starts such a package; the program does by itself what a call for it would have to do: it asks a service for the list, and lets the
// installation, src/xonline/package.cpp, take that and go through the servers on it. Begin with listed_packages.
#include "made_up_service.h"


static const dword k_services[] = { k_service_storage, k_service_signatures, k_service_content };
static const dword k_title = 0x12345678, k_timeout = 30000, k_tag = 0x204c;            // the tag is that of any other package
enum { k_place_title_content = 0 };                    // of online_content_get_folder: a folder for content on the drive of the title
static byte g_data[40000];         // of the large file
static byte g_list[0x800];         // the answer of the service: the servers
static s_install *g_task;

// Sends the folder that is to become a package, as a stored file. The server makes the encrypted package of it.
static void send_folder()
{
	static const wchar k_name[] = { 'm', 'a', 'p', 's', 0 };
	wchar path[k_storage_text_most];
	dword size = k_storage_text_most;
	void *task = 0;
	make_data(g_data, sizeof(g_data));
	disk_make_folder("t:\\maps");
	disk_put_file("t:\\maps\\one.map", g_data, sizeof(g_data));
	disk_put_file("t:\\maps\\two.txt", "a text", 6);
	XOnlineStorageCreateServerPath(k_facility_title, k_player_one, 0, k_name, path, &size);
	finish("XOnlineStorageUploadByServerPath", XOnlineStorageUploadByServerPath(k_facility_title, 0, path, 130000000000000000LL, "t:\\maps\\", 0, g_logon_event,
		&task), &task);
	close_request(&task);
}

// Starts the installation of a package: a request for the list of servers, and the download that waits for its answer.
static HRESULT install(const char *question, qword id, dword flags)
{
	g_task = (s_install *)g_online.memory_allocate_cleared(sizeof(s_install), k_tag);
	HRESULT result = g_online.package_init(g_task, 0, k_title, (dword)id, (dword)(id >> 32), k_place_title_content, flags, k_timeout, 0, 0, g_logon_event);
	if (SUCCEEDED(result))
		result = g_online.web_request_init(k_service_content, 0, question, g_list, sizeof(g_list), 0, 0, 0, 0, k_timeout, g_logon_event, &g_task->request, 0, 0);
	if (SUCCEEDED(result))
	{
		g_task->flags |= k_request_plain_socket;       // the servers on the list are such as anybody can reach: no channel leads to them
		result = g_online.web_download_start("", 0, 0, 0, 0, 0, 0, g_task);
	}
	return result;
}

// Installs a package, as often as it takes, at most four times. Each time all that is known of the attempt before is what lies on the disk.
static void install_until_done(const char *question, qword id, dword flags)
{
	for (long tries = 0; tries < 4; tries++)
	{
		HRESULT result = finish("the package", install(question, id, flags), &g_task);
		if (g_task != 0)
		{
			note("room for %u clusters is needed", g_task->needed);
			if (g_task->missing != 0)
				note("%u of them are missing", g_task->missing);
		}
		close_request(&g_task);
		disk_note_files();
		if (SUCCEEDED(result) || result == k_e_disk_full || result == k_e_not_found)
			break;
	}
}

void listed_packages()
{
	if (start_signed_in(k_services, 3))
	{
		send_folder();
		install_until_done("/made-up/nothing", 0x500000001LL, 0);
		install_until_done("/made-up/too-large", 0x500000002LL, 0);
		// what an older version has left, which goes away first
		disk_make_folder("t:\\$c");
		disk_make_folder("t:\\$c\\0000000500000003");
		disk_make_folder("t:\\$c\\0000000500000003\\old");
		disk_make_folder("t:\\$c\\0000000500000003\\old\\maps");
		disk_put_file("t:\\$c\\0000000500000003\\one.map", "an older one", 12);
		disk_put_file("t:\\$c\\0000000500000003\\old\\maps\\zero.map", g_data, 5000);
		install_until_done("/made-up/maps", 0x500000003LL, 0);
		install_until_done("/made-up/maps", 0x500000003LL, 0);         // it is there already
		install_until_done("/made-up/changed", 0x500000004LL, 0);
	}
	stop_signed_in();
}
