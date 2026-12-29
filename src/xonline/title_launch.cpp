// Online library: starting another executable. online_launch_image is the place to begin: it leaves a page with paths and data in memory for the
// executable that comes next and restarts the console. XLaunchNewImageA (src/xapilib/launch.cpp) calls it for all titles that use this library,
// also for the dashboard. The other two start the update of a title: title_update_start is what the title calls, and
// online_launch_title_update chooses between the two places of the update. None of them returns if all goes well.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>

extern "C"
{
	int __stdcall XLaunchNewImageA(const char *path, void *data);
	long __stdcall XWriteTitleInfoNoReboot(const char *path, const char *d_drive, long with_d_drive, dword type, dword title_id, void *data);
	dword __stdcall XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, dword type, dword title_id, void *data);
	HRESULT __stdcall XapipUpdateDetectAndVerify(const char *name, dword title_id, dword version, dword);
	void __stdcall XapipUpdateDashIfNecessary(void *data);
	void __stdcall XapipUpdateGetCurrentDDriveMapping(char *d_drive, dword size);
	void __stdcall XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path);
}

#define EXECUTABLE ((s_executable *)0x10000)
#define k_executable_starts_dashboard 0x10      // s_executable.flags: instead of an update; named after its only use, below

// s_launch_data.type: for the dashboard one of LDT_LAUNCH_DASHBOARD_REASON_..
#define k_launch_title_update 0
#define k_launch_with_logon 8                   // the online dashboard gets the logon record; LDT_LAUNCH_DASHBOARD_REASON_SERVER_INFO
#define k_dashboard_error_general 1             // parameter_1 with LDT_LAUNCH_DASHBOARD_REASON_ERROR, as in xapi_lib.h
#define k_logon_record_offset (sizeof(s_launch_data) - sizeof(s_logon_record))   // where it is in the launch data
// reasons for which the ordinary dashboard is started: up to the first number, and from the second up to the third; all others are for the
// online dashboard. What the second range is for is not visible here
#define k_last_ordinary_reason 5
#define k_ordinary_reasons_from 0x100
#define k_ordinary_reasons_end 0x10000

#define k_short_path_size 360                   // bytes; the name is that of launch.cpp in xapilib, which has the same buffers

// flags of online_launch_image
#define k_launch_update_dashboard 1             // looks for a newer dashboard first
#define k_launch_allow_y 2                      // paths on drive Y are allowed

#define k_monitor_reboot 2                      // what the debug monitor is told

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

// tells a debug monitor, if there is one, that the console restarts
__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(k_monitor_reboot, 0);
}

// opens a file only to see in `status` whether it is there. A macro, since with a function the compiler makes other code
#define OPEN_TO_SEE(path_of_device) \
	RtlInitAnsiString(&name, path_of_device); \
	attributes.RootDirectory = 0; \
	attributes.ObjectName = &name; \
	attributes.Attributes = OBJ_CASE_INSENSITIVE; \
	status = NtOpenFile(&file, GENERIC_READ | SYNCHRONIZE, &attributes, &io, FILE_SHARE_READ, FILE_SYNCHRONOUS_IO_ALERT)

extern const char g_online_partition2_path[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char g_online_update_path_format[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"

// Restarts the console with another executable: from where drive D points to (d:\, mostly the disc), the update folder of the title (t:\$u\) or,
// if allowed, drive Y. Without a path it starts the dashboard; the reason in data->type decides whether that is the ordinary one or the online
// dashboard. That one is looked for on the hard disk (not for an executable of the domain GSRV) and then on the disc, and gets the logon with it
// if that is the reason; if it is not there, the ordinary one starts. `data` are left in memory for the executable, and `type` (LDT_..) says
// what they are; for the dashboard it does not count. Returns only after an error, a number of Win32: k_error_bad_parameter for any other path,
// or for one on t: or y: that is too long. One on d: is cut off instead.
// @retail 0x3b0272
dword __stdcall online_launch_image(const char *path, s_launch_data *data, dword flags, dword type)
{
	char d_drive[k_short_path_size];
	char full_path[k_short_path_size];
	const char *drive;
	if (path == 0)
	{
		// a dashboard: without a path and drive it is the ordinary one
		drive = 0;
		if (data != 0)
		{
			if (data->type <= k_last_ordinary_reason || (data->type >= k_ordinary_reasons_from && data->type < k_ordinary_reasons_end))
			{
				if (EXECUTABLE->certificate->domain == k_domain_gsrv)     // as in the original: without effect, both are 0 already
				{
					path = 0;
					drive = 0;
				}
			}
			else
			{
				memset(data->data, 0, sizeof(data->data));
				if (data->type == k_launch_with_logon)
				{
					data->logon_offset = k_logon_record_offset;
					g_online_client->logon_save((s_logon_record *)((byte *)data + k_logon_record_offset));
				}
				else
					data->logon_offset = 0;

				NTSTATUS status = 0;
				ANSI_STRING name;
				OBJECT_ATTRIBUTES attributes;
				IO_STATUS_BLOCK io;
				HANDLE file;
				if (EXECUTABLE->certificate->domain != k_domain_gsrv)
				{
					if (flags & k_launch_update_dashboard)
						XapipUpdateDashIfNecessary(data);
					OPEN_TO_SEE("\\Device\\Harddisk0\\partition2\\XODash\\xonlinedash.xbe");
					if (NT_SUCCESS(status))
					{
						path = "xonlinedash.xbe";
						drive = "\\Device\\Harddisk0\\partition2\\XODash";
						NtClose(file);
					}
				}
				if (EXECUTABLE->certificate->domain == k_domain_gsrv || !NT_SUCCESS(status))
				{
					OPEN_TO_SEE("\\Device\\Cdrom0\\XODash\\xonlinedash.xbe");
					if (NT_SUCCESS(status))
					{
						path = "xonlinedash.xbe";
						drive = "\\Device\\Cdrom0\\XODASH";
						NtClose(file);
					}
				}
			}
		}
		if (g_online_client != 0)
			g_online_client->client_flush_files();
		return XWriteTitleInfoAndRebootA(path, drive, data != 0 ? LDT_LAUNCH_DASHBOARD : LDT_NONE, EXECUTABLE->certificate->title_id, data);
	}

	// another executable: its path as the launch data page needs it, then the page and the restart
	dword title_id = EXECUTABLE->certificate->title_id;
	long with_d_drive = 1;
	long on_d_drive = 0;
	const char *launch_path;
	const char *launch_drive;
	XapipUpdateGetCurrentDDriveMapping(d_drive, sizeof(d_drive));
	if ((path[0] == 'D' || path[0] == 'd') && path[1] == ':' && path[2] == '\\')
	{
		launch_path = path + 3;
		path = launch_path;
		launch_drive = d_drive;
		on_d_drive = 1;
	}
	else
	{
		if ((path[0] == 'T' || path[0] == 't') && path[1] == ':' && path[2] == '\\' && path[3] == '$'
			&& (path[4] == 'U' || path[4] == 'u') && path[5] == '\\')
		{
			path += 6;
			if (online_print(full_path, sizeof(full_path), g_online_update_path_format, title_id, path) < 0)
				goto invalid;
		}
		else if ((flags & k_launch_allow_y) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
		{
			path += 3;
			if (online_print(full_path, sizeof(full_path), "%s%s", g_online_partition2_path, path) < 0)
				goto invalid;
		}
		else
			goto invalid;
		launch_drive = 0;
		launch_path = full_path;
		with_d_drive = 0;
	}
	NTSTATUS status;
	status = XWriteTitleInfoNoReboot(launch_path, launch_drive, with_d_drive, data != 0 ? type : LDT_NONE, title_id, data);
	if (!on_d_drive || data != 0)
		XapipUpdateSaveDDriveMappingToLaunchPage(d_drive, path);
	if (NT_SUCCESS(status))
	{
		if (g_online_client != 0)
			g_online_client->client_flush_files();
		tell_monitor_reboot();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
invalid:
	return k_error_bad_parameter;
}

// Starts the update of a title: the one on the hard disk if it is there and valid, else the one on the disc. If the executable has the flag
// k_executable_starts_dashboard, the dashboard is started instead, and shows an error; only if that fails the update is tried.
// Returns only after an error, and then 0 all the same.
// @retail 0x3b056f
HRESULT __stdcall online_launch_title_update(s_launch_data *data)
{
	if (EXECUTABLE->flags & k_executable_starts_dashboard)
	{
		s_launch_data page;
		memset(&page, 0, sizeof(page));
		page.type = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		page.number = 0;
		page.parameter_1 = k_dashboard_error_general;
		page.parameter_2 = 0;
		XLaunchNewImageA(0, &page);
	}
	const char *path = "d:\\update.xbe";
	if (SUCCEEDED(XapipUpdateDetectAndVerify("update.xbe", data->title_id, data->version, 0)))
		path = "t:\\$u\\update.xbe";
	online_launch_image(path, data, 0, LDT_TITLE);
	return 0;
}

// Starts the update of the running title. `number` is a number of the caller that goes into the launch data as it is; what stands behind
// `version` in them is not cleared. Returns only after an error, and then 0 all the same; k_online_not_started without a client.
// @retail 0x3b05ef
HRESULT c_client::title_update_start(dword number)
{
	s_launch_data page;
	if (this == 0)
		return k_online_not_started;
	page.type = k_launch_title_update;
	page.number = number;
	page.parameter_1 = 0;
	page.parameter_2 = 0;
	page.title_id = title_id;
	page.field_14 = 0;
	page.version = title_version;
	online_launch_title_update(&page);
	return 0;
}
