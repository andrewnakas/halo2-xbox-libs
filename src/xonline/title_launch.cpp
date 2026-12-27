// Online library: starting another title, its update or the dashboard.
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
#define LAUNCH_WITH_LOGON 8                   // a type of launch data: the online dashboard gets the logon record
#define LOGON_RECORD_OFFSET 0x9fc             // where it is in the launch data
#define LAUNCH_UPDATE_DASHBOARD 1             // flags of online_launch_image
#define LAUNCH_ALLOW_Y 2                      // paths on drive Y are allowed

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(2, 0);
}

extern const char g_online_partition2_path[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char g_online_update_path_format[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"

// Restarts the console with another executable, from the disc, the update folder of the title or drive Y; without a path the
// dashboard, or the online dashboard if the launch data ask for it. Returns only after an error.
// @retail 0x3b0272
dword __stdcall online_launch_image(const char *path, s_launch_data *data, dword flags, dword type)
{
	char d_drive[360];
	char full_path[360];
	const char *drive;
	if (path == 0)
	{
		drive = 0;
		if (data != 0)
		{
			if (data->type <= 5 || (data->type >= 0x100 && data->type < 0x10000))
			{
				if (EXECUTABLE->certificate->domain == DOMAIN_GSRV)
				{
					path = 0;
					drive = 0;
				}
			}
			else
			{
				memset(data->data, 0, sizeof(data->data));
				if (data->type == LAUNCH_WITH_LOGON)
				{
					data->logon_offset = LOGON_RECORD_OFFSET;
					g_online_client->logon_save((s_logon_record *)((byte *)data + LOGON_RECORD_OFFSET));
				}
				else
					data->logon_offset = 0;

				NTSTATUS status = 0;
				ANSI_STRING name;
				OBJECT_ATTRIBUTES attributes;
				IO_STATUS_BLOCK io;
				HANDLE file;
				if (EXECUTABLE->certificate->domain != DOMAIN_GSRV)
				{
					if (flags & LAUNCH_UPDATE_DASHBOARD)
						XapipUpdateDashIfNecessary(data);
					RtlInitAnsiString(&name, "\\Device\\Harddisk0\\partition2\\XODash\\xonlinedash.xbe");
					attributes.RootDirectory = 0;
					attributes.ObjectName = &name;
					attributes.Attributes = 0x40;
					status = NtOpenFile(&file, 0x80100000, &attributes, &io, 1, 0x10);
					if (NT_SUCCESS(status))
					{
						path = "xonlinedash.xbe";
						drive = "\\Device\\Harddisk0\\partition2\\XODash";
						NtClose(file);
					}
				}
				if (EXECUTABLE->certificate->domain == DOMAIN_GSRV || !NT_SUCCESS(status))
				{
					RtlInitAnsiString(&name, "\\Device\\Cdrom0\\XODash\\xonlinedash.xbe");
					attributes.RootDirectory = 0;
					attributes.ObjectName = &name;
					attributes.Attributes = 0x40;
					status = NtOpenFile(&file, 0x80100000, &attributes, &io, 1, 0x10);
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
		return XWriteTitleInfoAndRebootA(path, drive, data != 0 ? 1 : -1, EXECUTABLE->certificate->title_id, data);
	}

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
		else if ((flags & LAUNCH_ALLOW_Y) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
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
	status = XWriteTitleInfoNoReboot(launch_path, launch_drive, with_d_drive, data != 0 ? type : -1, title_id, data);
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
	return ERROR_BAD_PARAMETER;
}

// Starts the update of a title: the one on the hard disk if it is there and valid, else the one on the disc. If bit 4 of the
// flags of the executable is set, the dashboard is started instead.
// @retail 0x3b056f
HRESULT __stdcall online_launch_title_update(s_launch_data *data)
{
	if (EXECUTABLE->flags & 0x10)
	{
		s_launch_data page;
		memset(&page, 0, sizeof(page));
		page.type = 1;
		page.field_4 = 0;
		page.field_8 = 1;
		page.field_c = 0;
		XLaunchNewImageA(0, &page);
	}
	const char *path = "d:\\update.xbe";
	if (SUCCEEDED(XapipUpdateDetectAndVerify("update.xbe", data->title_id, data->version, 0)))
		path = "t:\\$u\\update.xbe";
	online_launch_image(path, data, 0, 0);
	return 0;
}

// Starts the update of the running title.
// @retail 0x3b05ef
HRESULT c_client::title_update_start(dword field_4)
{
	s_launch_data page;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	page.type = 0;
	page.field_4 = field_4;
	page.field_8 = 0;
	page.field_c = 0;
	page.title_id = title_id;
	page.field_14 = 0;
	page.version = title_version;
	online_launch_title_update(&page);
	return 0;
}
