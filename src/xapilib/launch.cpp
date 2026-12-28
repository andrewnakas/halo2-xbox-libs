// Starting another title or the dashboard. The console restarts for it; a page of memory that outlives the restart
// (LaunchDataPage) says what comes next and carries data for it. Begin with XLaunchNewImageA and XapipLaunchNewImageInternal;
// XapiBootToDash is for errors.
// @flags /O1 /Oi
#include "xapi_lib.h"

typedef DWORD (WINAPI *launch_hook)(const char *path, void *data, DWORD flags, DWORD type);

extern "C"
{
	extern launch_hook g_launch_hooks[];                      // functions that take over XLaunchNewImageA
	extern launch_hook g_launch_hooks_end[];                  // end of that table
	extern char g_dashboard_partition[];                      // "\\Device\\Harddisk0\\Partition2\\"
	extern char g_update_path_format[];                       // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
	extern OBJECT_STRING g_drive_d;                           // "\\??\\D:", where the title was started from
}

#define k_short_path_size 360

#define k_saved_head 8                         // bytes of an s_saved_d_drive in front of the texts

// Starts another title, or the dashboard if `path` is 0. The first entry in the table of launch hooks takes over, if there is
// one (XOnline has one). Returns only on failure, with an error code.
// @retail 0x2d07f2
int WINAPI XLaunchNewImageA(const char *path, void *data)
{
	for (launch_hook *hook = g_launch_hooks; hook < g_launch_hooks_end; hook++)
		if (*hook != 0)
			return (*hook)(path, data, k_launch_update_dashboard, LDT_TITLE);
	return XapipLaunchNewImageInternal(path, data, 0, LDT_TITLE);
}

// Writes into the launch data page what is to be started next: the path, with the target of drive D: and a semicolon in front
// if `with_d_drive` is set, and 3,072 bytes of data unless `type` is LDT_NONE. Without `d_drive` the disc drive is the target; a path
// that is too long is cut. The page outlives the restart. STATUS_NO_MEMORY if there is no page.
// @retail 0x2d0834
NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data)
{
	if (*(PLAUNCH_DATA_PAGE volatile *)LaunchDataPage == 0)      // volatile only for the compiler
		*LaunchDataPage = (PLAUNCH_DATA_PAGE)MmAllocateContiguousMemory(PAGE_SIZE);
	if (*LaunchDataPage == 0)
		return STATUS_NO_MEMORY;
	MmPersistContiguousMemory(*LaunchDataPage, PAGE_SIZE, TRUE);
	if (d_drive == 0)
		d_drive = k_disc_drive;
	char *launch_path = (*LaunchDataPage)->Header.szLaunchPath;
	memset(*LaunchDataPage, 0, PAGE_SIZE);
	(*LaunchDataPage)->Header.dwLaunchDataType = type;
	(*LaunchDataPage)->Header.dwTitleId = title_id;
	if (type != LDT_NONE)
		memcpy((*LaunchDataPage)->LaunchData, data, sizeof((*LaunchDataPage)->LaunchData));
	DWORD length = 0;
	if (path != 0)
	{
		if (d_drive != 0 && with_d_drive)
		{
			lstrcpynA(launch_path, d_drive, k_launch_path_size - 1);
			length = strlen(launch_path);
			launch_path[length] = ';';
			length++;
		}
		lstrcpynA(launch_path + length, path, k_launch_path_size - length);
	}
	return 0;
}

// Takes the data that the title before this one has left, 3,072 bytes, and frees their page. ERROR_NOT_FOUND if there are none, or if
// they are for another title; the page stays then.
// @retail 0x2d0915
DWORD WINAPI XGetLaunchInfo(DWORD *type, void *data)
{
	if (*LaunchDataPage != 0)
	{
		if ((*LaunchDataPage)->Header.dwLaunchDataType == LDT_FROM_DASHBOARD
			|| (*LaunchDataPage)->Header.dwLaunchDataType == k_ldt_for_any_title
			|| (*LaunchDataPage)->Header.dwTitleId == EXECUTABLE->certificate->title_id)
		{
			*type = (*LaunchDataPage)->Header.dwLaunchDataType;
			memcpy(data, (*LaunchDataPage)->LaunchData, sizeof((*LaunchDataPage)->LaunchData));
			PLAUNCH_DATA_PAGE page = *LaunchDataPage;
			*LaunchDataPage = 0;
			MmFreeContiguousMemory(page);
			return 0;
		}
	}
	return ERROR_NOT_FOUND;
}

// Writes the launch data page and restarts the console. Returns only if there is no memory for the page, with an error code.
// @retail 0x2d0979
DWORD WINAPI XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, DWORD type, DWORD title_id, void *data)
{
	NTSTATUS status = XWriteTitleInfoNoReboot(path, d_drive, TRUE, type, title_id, data);
	if (NT_SUCCESS(status))
	{
		tell_monitor_restart();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
}

// Copies the target of drive D:, or the name of the disc drive if D: cannot be asked.
// @retail 0x2d0e12
void WINAPI XapipUpdateGetCurrentDDriveMapping(char *d_drive, DWORD size)
{
	char target[k_launch_path_size];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	HANDLE handle;
	NTSTATUS status;

	d_drive[0] = 0;
	InitializeObjectAttributes(&attributes, &g_drive_d, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (NT_SUCCESS(status))
	{
		link.Length = 0;
		link.MaximumLength = sizeof(target);
		link.Buffer = target;
		status = NtQuerySymbolicLinkObject(handle, &link, 0);
		NtClose(handle);
	}
	if (NT_SUCCESS(status))
		lstrcpynA(d_drive, target, size < link.Length + 1 ? size : link.Length + 1);
	else
		lstrcpynA(d_drive, k_disc_drive, size);
}

// Saves the target of drive D: and the path of the program in the unused part of the launch data page, so that the next title
// finds its drive D: again. Does nothing if both are too long for it.
// @retail 0x2d0ea4
void WINAPI XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path)
{
	PLAUNCH_DATA_PAGE page = *LaunchDataPage;
	DWORD length = strlen(d_drive) + 1;
	if (strlen(path) + length + k_saved_head < sizeof(page->Pad))
	{
		BYTE *saved = page->Pad;
		*(WORD *)saved = 1;
		saved += sizeof(WORD);
		*(WORD *)saved = (WORD)length;
		saved += sizeof(WORD);
		*(DWORD *)saved = page->Header.dwLaunchDataType;
		saved += sizeof(DWORD);
		if (page->Header.dwLaunchDataType == LDT_NONE)
			page->Header.dwLaunchDataType = LDT_TITLE;
		strcpy((char *)saved, d_drive);
		saved += length;
		strcpy((char *)saved, path);
	}
}

// Restarts the console into a program on drive D:, of the title's update (T:\$U\) or, with k_launch_drive_y, on the partition of
// the dashboard; into the dashboard if `path` is 0. `type` counts only with `data`. Returns only on failure: ERROR_INVALID_PARAMETER
// for any other path.
// @retail 0x2d111e
DWORD WINAPI XapipLaunchNewImageInternal(const char *path, void *data, DWORD flags, DWORD type)
{
	char d_drive[k_short_path_size];
	char full_path[k_short_path_size];
	if (path == 0)
		return XWriteTitleInfoAndRebootA(0, 0, data != 0 ? LDT_LAUNCH_DASHBOARD : LDT_NONE, EXECUTABLE->certificate->title_id, data);

	DWORD title_id = EXECUTABLE->certificate->title_id;
	BOOL on_d_drive = FALSE;
	BOOL with_d_drive = TRUE;
	const char *launch_path;
	const char *launch_drive;
	XapipUpdateGetCurrentDDriveMapping(d_drive, sizeof(d_drive));
	if ((path[0] == 'D' || path[0] == 'd') && path[1] == ':' && path[2] == '\\')
	{
		launch_path = path + 3;
		path = launch_path;
		launch_drive = d_drive;
		on_d_drive = TRUE;
	}
	else
	{
		if ((path[0] == 'T' || path[0] == 't') && path[1] == ':' && path[2] == '\\' && path[3] == '$'
			&& (path[4] == 'U' || path[4] == 'u') && path[5] == '\\')
		{
			path += 6;
			if (_snprintf(full_path, sizeof(full_path), g_update_path_format, title_id, path) < 0)
				goto invalid;
		}
		else if ((flags & k_launch_drive_y) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
		{
			path += 3;
			if (_snprintf(full_path, sizeof(full_path), "%s%s", g_dashboard_partition, path) < 0)
				goto invalid;
		}
		else
			goto invalid;
		launch_drive = 0;
		launch_path = full_path;
		with_d_drive = FALSE;
	}
	NTSTATUS status;
	status = XWriteTitleInfoNoReboot(launch_path, launch_drive, with_d_drive, data != 0 ? type : LDT_NONE, title_id, data);
	// as in the original: `status` is looked at only afterwards, so without memory for the page this writes through a null pointer
	if (!on_d_drive || data != 0)
		XapipUpdateSaveDDriveMappingToLaunchPage(d_drive, path);
	if (NT_SUCCESS(status))
	{
		tell_monitor_restart();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
invalid:
	return ERROR_INVALID_PARAMETER;
}

// Restarts into the dashboard, which gets a reason (a number LDT_LAUNCH_DASHBOARD_REASON_) and two parameters. If this is the
// dashboard itself, the console restarts with an error. Returns only if the page for the reason cannot be made.
// @retail 0x2d1ad8
void WINAPI XapiBootToDash(DWORD reason, DWORD parameter_1, DWORD parameter_2)
{
	if (EXECUTABLE->certificate->title_id != k_dashboard_title_id)
	{
		struct { DWORD reason; DWORD title_id; DWORD parameters[2]; BYTE unknown_10[0xbf0]; } data;   // the launch data of the dashboard
		memset(&data, 0, sizeof(data));
		data.reason = reason;
		data.title_id = 0;
		data.parameters[0] = parameter_1;
		data.parameters[1] = parameter_2;
		XLaunchNewImageA(0, &data);
	}
	else
		HalReturnToFirmware(HalFatalErrorRebootRoutine);
}
