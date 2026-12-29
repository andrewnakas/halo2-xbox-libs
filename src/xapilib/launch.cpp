// Starting another title or the dashboard. The console restarts for this. A page of memory that outlives the restart (the launch
// data page, LaunchDataPage) says what comes next and carries data for it. Begin with XLaunchNewImageA and
// XapipLaunchNewImageInternal. XapiBootToDash is for errors.
// @flags /O1 /Oi
#include "xapi_lib.h"

typedef DWORD (WINAPI *launch_hook)(const char *path, void *data, DWORD flags, DWORD type);

extern "C"
{
	extern launch_hook g_launch_hooks[];                      // functions that do the work of XLaunchNewImageA in its place
	extern launch_hook g_launch_hooks_end[];                  // the end of g_launch_hooks
	extern char g_update_path_format[];                       // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
}

// Starts another title, or the dashboard if `path` is 0. The first entry in the table of launch hooks that is not 0 does the
// work, if there is one. The online library puts one there. Returns only on failure, with an error code.
// @retail 0x2d07f2
int WINAPI XLaunchNewImageA(const char *path, void *data)
{
	for (launch_hook *hook = g_launch_hooks; hook < g_launch_hooks_end; hook++)
		if (*hook != 0)
			return (*hook)(path, data, k_launch_update_dashboard, LDT_TITLE);
	return XapipLaunchNewImageInternal(path, data, 0, LDT_TITLE);
}

// Writes into the launch data page what is to be started next. The page outlives the restart. It gets the path, and the 3,072
// bytes of `data` unless `type` is LDT_NONE. `title_id` is the title that may take the data; those of the types LDT_FROM_DASHBOARD
// and k_ldt_for_any_title every title may take. If `with_d_drive` is set, the target of drive D: and a semicolon are in front of the
// path; without `d_drive` the target is the disc drive. A path that is too long is cut. With `path` 0 the page names no program, and
// the next restart starts the dashboard. Returns 0, or STATUS_NO_MEMORY if there is no page.
// @retail 0x2d0834
NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data)
{
	if (0 == *LaunchDataPage)
		*LaunchDataPage = (PLAUNCH_DATA_PAGE)MmAllocateContiguousMemory(PAGE_SIZE);
	if (0 == *LaunchDataPage)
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

// Takes the data that the title before this one has left, 3,072 bytes, with its type (an LDT_ number), and frees its page. Returns
// 0. If there is no page, or if its data is for another title and its type is neither LDT_FROM_DASHBOARD nor k_ldt_for_any_title,
// returns ERROR_NOT_FOUND and leaves everything as it is.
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

// Copies the target of drive D: to `d_drive`, which has room for `size` bytes. If the drive has no target that can be read, the
// name of the disc drive is copied.
// @retail 0x2d0e12
void WINAPI XapipUpdateGetCurrentDDriveMapping(char *d_drive, DWORD size)
{
	copy_d_drive_target(d_drive, size);
}

// Saves the target of drive D: and the path of the program in the unused part of the launch data page, as an s_saved_d_drive, so
// that the program that starts next can connect its drive D: again. Without launch data the page gets the type LDT_TITLE; the
// record keeps the real type, and XapiInitProcess puts it back. The reason for that is not known, since XapiInitProcess frees a
// page of the type LDT_NONE only after the record has been read. Does nothing if the record with both texts does not fit.
// @retail 0x2d0ea4
void WINAPI XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path)
{
	PLAUNCH_DATA_PAGE page = *LaunchDataPage;
	DWORD length = strlen(d_drive) + 1;
	if (strlen(path) + length + offsetof(s_saved_d_drive, text) < sizeof(page->Pad))
	{
		// writes the fields of an s_saved_d_drive one after the other; the moving pointer is there only for the compiler
		BYTE *saved = page->Pad;
		*(WORD *)saved = 1;                                        // valid
		saved += sizeof(WORD);
		*(WORD *)saved = (WORD)length;                             // length
		saved += sizeof(WORD);
		*(DWORD *)saved = page->Header.dwLaunchDataType;           // type
		saved += sizeof(DWORD);
		if (page->Header.dwLaunchDataType == LDT_NONE)
			page->Header.dwLaunchDataType = LDT_TITLE;
		strcpy((char *)saved, d_drive);                            // text
		saved += length;
		strcpy((char *)saved, path);
	}
}

// Restarts the console into a program. `path` may name one on drive D:, one of the title's update (T:\$U\) or, with
// k_launch_drive_y, one on the partition of the dashboard (Y:). If `path` is 0 the dashboard starts. `type`, an LDT_ number,
// counts only for a program that gets `data`. Returns only on failure, with an error code: ERROR_INVALID_PARAMETER if the path is
// another one, or too long on T: or Y:, else that there is no memory for the launch data page. That error can come too late: the
// target of drive D: is saved in the page first, see the remark at the end. A path on drive D: that is too long is cut.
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
	// the launch data page needs the name of a device in front of the path, not a drive letter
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
	// A program on drive D: that gets no data does without the record: its path in the page names the target already. As in the original
	// `status` is looked at only after the record was written: if there was no memory for the launch data page, that goes through a null
	// pointer.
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

// Restarts into the dashboard, which gets a reason (a number LDT_LAUNCH_DASHBOARD_REASON_) and two parameters. If the title is
// the dashboard itself, the console restarts with an error. Returns only if there is no memory for the launch data page.
// @retail 0x2d1ad8
void WINAPI XapiBootToDash(DWORD reason, DWORD parameter_1, DWORD parameter_2)
{
	if (EXECUTABLE->certificate->title_id != k_dashboard_title_id)
	{
		struct                               // the launch data of the dashboard
		{
			DWORD reason;
			DWORD title_id;
			DWORD parameters[2];
			BYTE rest[sizeof((*LaunchDataPage)->LaunchData) - 4 * sizeof(DWORD)];   // 0
		} data;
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
