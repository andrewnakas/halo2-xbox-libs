// Updates of the title and of the dashboard. Begin with XapipUpdateRebootIfNecessary, which start-up calls: if there is a valid
// update of the title, the console restarts into it. XapipUpdateDashIfNecessary is for the dashboard: if that is older than the
// updater on drive D:, the console restarts into the updater. The online library can call it before it starts the dashboard for the
// online service.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	extern OBJECT_STRING g_drive_y;                           // "\\??\\Y:", the partition of the dashboard
}

#define k_update_path "t:\\$u\\"
#define k_update_versions 16                   // an update can be for this many versions of the title

// The first bytes of an executable file. They are those of an s_executable, but in a file an address is a number with 32 bits.
struct s_file_header
{
	BYTE unused_000[0x104];
	DWORD base;                              // 0x104: where the program will be in memory
	BYTE unused_108[0x118 - 0x108];
	DWORD certificate;                       // 0x118: where its s_certificate will be then
	BYTE unused_11c[0x184 - 0x11c];
};
CHECK_SIZE(s_file_header, 0x184);

#define k_header_read 0x178                    // bytes of an executable's header that are read; the place of the certificate is among them
#define k_certificate_read 0x1d0               // bytes of its certificate that are read, all but the end

// Writes the path of a file of the title's update to `path`, which has room for `size` bytes, and sets `size` to the length with
// the 0. If the room is too small, returns FALSE with ERROR_INSUFFICIENT_BUFFER, and `size` says how many bytes are needed. As in
// the original a path that fits only without its 0 is taken as well: it then has no end, and `size` comes back one larger than
// the room.
// @retail 0x2d0b60
BOOL WINAPI BuildUpdateFilePath(const char *name, char *path, DWORD *size)
{
	int length = _snprintf(path, *size, k_update_path "%s", name);
	if (length < 0)
	{
		*size = strlen(name) + sizeof(k_update_path);
		SetLastError(ERROR_INSUFFICIENT_BUFFER);
		return FALSE;
	}
	*size = length + 1;
	return TRUE;
}

// Connects drive Y: with the partition of the dashboard. Fails if that partition cannot be used.
// @retail 0x2d0baa
HRESULT WINAPI XapipUpdateMountDashPartition(void)
{
	HRESULT result = 0;
	ANSI_STRING volume, device;
	set_partition_names(&volume, &device, g_dashboard_partition);
	NTSTATUS status = XapiFormatFATVolume(&volume);      // only checks the partition
	if (NT_SUCCESS(status))
	{
		IoDeleteSymbolicLink(&g_drive_y);
		status = IoCreateSymbolicLink(&g_drive_y, &device);
	}
	if (!NT_SUCCESS(status))
		result = HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return result;
}

// Reads the certificate of an executable file, except its last bytes: only k_certificate_read bytes are written. Fails if the
// file cannot be opened or read, and with ERROR_INVALID_DATA if it is too short or its header places the certificate in front of
// the program; nothing else in the header is checked.
// @retail 0x2d0c29
HRESULT WINAPI XoUpdateLoadXBEInfo(const char *path, s_certificate *certificate)
{
	HRESULT result = 0;
	s_file_header header;
	DWORD size;
	HANDLE file = CreateFileA(path, GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_NORMAL, 0);
	if (file == INVALID_HANDLE_VALUE || !ReadFile(file, &header, k_header_read, &size, 0))
		goto error;
	if (size != k_header_read || header.certificate < header.base)
		goto bad;
	size = header.certificate - header.base;            // where the certificate is in the file
	// as in the original a failure of SetFilePointer is not noticed here, because it returns -1 then and not 0: the certificate
	// is read from the wrong place
	if (!SetFilePointer(file, size, 0, FILE_BEGIN) || !ReadFile(file, certificate, k_certificate_read, &size, 0))
		goto error;
	if (size == k_certificate_read)
		goto close;
bad:
	SetLastError(ERROR_INVALID_DATA);
error:
	result = HRESULT_FROM_WIN32(GetLastError());
close:
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return result;
}

// Restarts the console into a program on drive D:, and drive D: keeps the target that it has now. If the target cannot be read,
// it is the disc drive. `path` must begin with "D:\", which is cut off. Returns only on failure.
// @retail 0x2d0cf5
void WINAPI XoRebootToUpdaterWhilePreservingDDrive(const char *path, DWORD type, void *data)
{
	char d_drive[k_launch_path_size];

	copy_d_drive_target(d_drive, sizeof(d_drive));
	XWriteTitleInfoAndRebootA(path + sizeof("D:\\") - 1, d_drive, type, EXECUTABLE->certificate->title_id, data);
}

// Reads what XapipUpdateSaveDDriveMappingToLaunchPage has saved, and the launch data. Returns TRUE if there is such a record:
// then `d_drive` points to the target of drive D: in the page, and `type` is the saved one. Else `d_drive` is 0 and `type` is
// that of the page, or LDT_NONE if there is no page. `data` gets the launch data, unless `type` is LDT_NONE.
// @retail 0x2d0dae
BOOL WINAPI XoUpdateGetSavedDataFromLaunchPage(char **d_drive, DWORD *type, void *data)
{
	BOOL found = FALSE;
	*type = LDT_NONE;
	*d_drive = 0;
	PLAUNCH_DATA_PAGE page;
	if (LaunchDataPage != 0 && *LaunchDataPage != 0)
	{
		page = *LaunchDataPage;
		BYTE *saved = page->Pad;             // an s_saved_d_drive, if there is one; the moving pointer is there only for the compiler
		if (*(WORD *)saved & 1)              // valid
		{
			saved += 2 * sizeof(WORD);
			*type = *(DWORD *)saved;         // type
			saved += sizeof(DWORD);
			*d_drive = (char *)saved;        // text
			found = TRUE;
		}
		else
			*type = page->Header.dwLaunchDataType;
	}
	if (*type != LDT_NONE)
		memcpy(data, page->LaunchData, sizeof(page->LaunchData));
	return found;
}

// Checks whether drive T: has an update for this version of the title. Its signed file, contentmeta.xbx, must have a good signature,
// be marked as usable and list the version, and the program `name` must have the same title id. The last parameter is not used.
// Returns 0 if there is such an update, else ERROR_INVALID_DATA as an HRESULT, whatever failed.
// @retail 0x2d0f25
HRESULT WINAPI XapipUpdateDetectAndVerify(const char *name, DWORD title_id, DWORD version, DWORD)
{
	HRESULT result;
	char path[k_path_size];
	s_content_header header;
	struct { DWORD count; DWORD versions[k_update_versions]; } known;   // the versions of the title that the update is for
	BYTE digest[k_digest_size];
	s_overlapped overlapped;
	sha_context context;
	s_certificate certificate;
	DWORD i;

	HANDLE file = INVALID_HANDLE_VALUE;
	DWORD size = sizeof(path);
	if (!BuildUpdateFilePath("contentmeta.xbx", path, &size))
		goto bad;
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
	if (file == INVALID_HANDLE_VALUE)
		goto bad;
	// the head of the signed file, with its signature
	if (!XapiLoadContentMetadataHeader(file, title_id, TRUE, &header))
		goto bad;
	if (!(header.flags & k_content_usable))
		goto bad;
	// the versions, whose digest is in the head
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.offset = header.description.offset;
	if (header.description.size != sizeof(known))
		goto bad;
	if (!ReadFile(file, &known, sizeof(known), &size, &overlapped) || size != sizeof(known))
		goto bad;
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, &known, sizeof(known));
	XcSHAFinal_2d6f84(context, digest);
	if (memcmp(digest, header.description.digest, sizeof(digest)) != 0)
		goto bad;
	if (known.count > k_update_versions)
		goto bad;
	for (i = 0; i < known.count; i++)
		if (known.versions[i] == version)
			break;
	if (i == known.count)
		goto bad;
	// the program itself
	size = sizeof(path);
	if (!BuildUpdateFilePath(name, path, &size))
	{
		result = HRESULT_FROM_WIN32(GetLastError());   // without effect: `bad` sets it again
		goto bad;
	}
	result = XoUpdateLoadXBEInfo(path, &certificate);
	if (SUCCEEDED(result) && certificate.title_id == title_id)
		goto close;
bad:
	result = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
close:
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return result;
}

// Restarts into the program dashupdate.xbe on drive D: if the dashboard or its online part is older than that program or cannot
// be read. The program gets `data`. Returns if there is no such program, if nothing needs it, or if the restart fails.
// @retail 0x2d10a7
void WINAPI XapipUpdateDashIfNecessary(void *data)
{
	s_certificate certificate;
	XapipUpdateMountDashPartition();
	if (SUCCEEDED(XoUpdateLoadXBEInfo("d:\\dashupdate.xbe", &certificate)))
	{
		DWORD version = certificate.version;
		if (FAILED(XoUpdateLoadXBEInfo("y:\\xboxdash.xbe", &certificate)) || certificate.version < version
			|| FAILED(XoUpdateLoadXBEInfo("y:\\XODash\\xonlinedash.xbe", &certificate)) || certificate.version < version)
			XoRebootToUpdaterWhilePreservingDDrive("d:\\dashupdate.xbe", LDT_LAUNCH_DASHBOARD, data);
	}
}

// Restarts the title into its update, a program that has the same path in T:\$U as the running one has on drive D:, if there is a
// valid one. Start-up calls this. Only a program that was started from the target of drive D: looks for an update, so the update
// itself does not. If the title goes on and a launch has saved the target of drive D:, the drive is connected with it again, unless
// the path of the update was too long; whether that works is not looked at. The dashboard has no update of this kind (see
// XapipUpdateDashIfNecessary). Always returns 0.
// @retail 0x2d129f
int WINAPI XapipUpdateRebootIfNecessary(void)
{
	BYTE data[sizeof((*LaunchDataPage)->LaunchData)];
	char mapping[k_short_path_size];
	char path[k_short_path_size];
	char name[k_short_path_size];
	DWORD type;
	char *saved_drive;
	OBJECT_STRING device;

	DWORD title_id = EXECUTABLE->certificate->title_id;
	if (title_id == k_dashboard_title_id)
		return 0;
	BOOL saved = XoUpdateGetSavedDataFromLaunchPage(&saved_drive, &type, data);
	char *d_drive;
	if (!saved)
	{
		XapipUpdateGetCurrentDDriveMapping(mapping, sizeof(mapping));
		d_drive = mapping;
	}
	else
		d_drive = saved_drive;
	// XeImageFileName is the full path of the running program: does it begin with the target of drive D:?
	DWORD length = strlen(d_drive);
	if (XeImageFileName->Length > length && _strnicmp(XeImageFileName->Buffer, d_drive, length) == 0)
	{
		length++;                            // the backslash
		strncpy(name, XeImageFileName->Buffer + length, XeImageFileName->Length - length);
		name[XeImageFileName->Length - length] = 0;
		if (_snprintf(path, sizeof(path), "%s%s", k_update_path, name) < 0)
			return 0;                        // the path is too long. Drive D: stays as it is then
		if (SUCCEEDED(XapipUpdateDetectAndVerify(name, title_id, EXECUTABLE->certificate->version, 0)))
			XapipLaunchNewImageInternal(path, type == LDT_NONE ? 0 : data, 0, type);
	}
	if (saved)
	{
		device.MaximumLength = device.Length = (USHORT)strlen(d_drive);
		device.Buffer = d_drive;
		IoDeleteSymbolicLink(&g_drive_d);
		IoCreateSymbolicLink(&g_drive_d, &device);
	}
	return 0;
}
