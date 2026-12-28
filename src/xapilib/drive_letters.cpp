// The drives T: and U: of a title: begin with XapiSetupPerTitleDriveLetters, which start-up calls. A drive letter is a symbolic
// link of the kernel to a folder of the disk.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	extern OBJECT_STRING g_drive_t;                           // "\\??\\T:", the title's own data
	extern OBJECT_STRING g_title_data_directory;              // "\\Device\\Harddisk0\\partition1\\TDATA"
	extern OBJECT_STRING g_drive_u;                           // "\\??\\U:", the saved games
	extern OBJECT_STRING g_user_data_directory;               // "\\Device\\Harddisk0\\partition1\\UDATA"
}

#define k_title_text_size 142                  // characters of the file with the title's name

// Writes a section of the executable into a new file of the folder `path`, whose buffer has `size` bytes. A file that has a
// content already stays as it is. A section that cannot be loaded is no failure.
// @retail 0x2d1668
NTSTATUS WINAPI XapiCopySectionToFile(HANDLE section, char *path, DWORD size, const char *name)
{
	HANDLE file;
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING path_string;
	IO_STATUS_BLOCK io;
	FILE_NETWORK_OPEN_INFORMATION information;

	DWORD length = strlen(path);
	char *end = path + length;
	lstrcpynA(end, name, size - length);
	RtlInitAnsiString(&path_string, path);
	InitializeObjectAttributes(&attributes, &path_string, OBJ_CASE_INSENSITIVE, 0, 0);
	NTSTATUS status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, 0, FILE_ATTRIBUTE_SYSTEM, FILE_SHARE_READ,
		FILE_OPEN_IF, k_open_new_file);
	*end = 0;
	if (NT_SUCCESS(status))
	{
		status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
		if (NT_SUCCESS(status) && information.EndOfFile.LowPart == 0 && information.EndOfFile.HighPart == 0)
		{
			void *data = XLoadSectionByHandle(section);
			if (data != 0)
			{
				status = NtWriteFile(file, 0, 0, 0, &io, data, XGetSectionSize(section), 0);
				XFreeSectionByHandle(section);
			}
		}
		NtClose(file);
	}
	else if (status == STATUS_OBJECT_NAME_COLLISION)
		status = 0;
	return status;
}

// Connects a drive letter with the folder `name` below `directory`. `directory` is made if it is missing, `name` only if `create`
// is set; `touch` sets the time of its last change to now. If `title` is given, the title's name and pictures are written into the
// folder too, unless they are there. Returns the status of the step that failed.
// @retail 0x2d174f
NTSTATUS WINAPI XapiMapLetterToDirectory(OBJECT_STRING *letter, OBJECT_STRING *directory, const char *name, BOOL create, const WCHAR *title, BOOL touch)
{
	HANDLE handle;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK io;
	OBJECT_STRING path_string;
	char path[k_path_size];
	NTSTATUS status;

	InitializeObjectAttributes(&attributes, directory, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtCreateFile(&handle, k_read_directory, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL, k_share_read_write, FILE_OPEN_IF, k_open_directory);
	if (NT_SUCCESS(status))
		NtClose(handle);
	else if (status == STATUS_NOT_A_DIRECTORY)
		status = 0;                          // the next step will tell
	if (NT_SUCCESS(status))
	{
		strcpy(path, directory->Buffer);
		if (path[directory->Length - 1] != '\\')
			path[directory->Length] = '\\';
		else
			directory->Length--;             // as in the original: this changes the caller's text
		strcpy(path + directory->Length + 1, name);
		RtlInitAnsiString(&path_string, path);
		InitializeObjectAttributes(&attributes, &path_string, OBJ_CASE_INSENSITIVE, 0, 0);
		status = NtCreateFile(&handle, k_read_directory | FILE_GENERIC_WRITE, &attributes, &io, 0, FILE_ATTRIBUTE_NORMAL, k_share_read_write,
			create ? FILE_OPEN_IF : FILE_OPEN, k_open_directory);
		if (NT_SUCCESS(status))
		{
			if (touch)
			{
				FILE_BASIC_INFORMATION times;
				memset(&times, 0, sizeof(times));
				KeQuerySystemTime(&times.LastWriteTime);
				NtSetInformationFile(handle, &io, &times, sizeof(times), FileBasicInformation);
			}
			if (title != 0)
			{
				HANDLE info = XGetSectionHandleA("$$XTINFO");
				HANDLE title_image = XGetSectionHandleA("$$XTIMAGE");
				HANDLE save_image = XGetSectionHandleA("$$XSIMAGE");
				if (info != INVALID_HANDLE_VALUE || *title != 0)
				{
					HANDLE file;
					OBJECT_STRING file_string;
					DWORD length = strlen(path);
					char *end = path + length;
					lstrcpynA(end, "\\TitleMeta.xbx", sizeof(path) - length);
					RtlInitAnsiString(&file_string, path);
					InitializeObjectAttributes(&attributes, &file_string, OBJ_CASE_INSENSITIVE, 0, 0);
					status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, 0, FILE_ATTRIBUTE_SYSTEM, FILE_SHARE_READ,
						FILE_OPEN_IF, k_open_new_file);
					*end = 0;
					if (NT_SUCCESS(status))
					{
						FILE_NETWORK_OPEN_INFORMATION information;
						status = NtQueryInformationFile(file, &io, &information, sizeof(information), FileNetworkOpenInformation);
						if (NT_SUCCESS(status) && information.EndOfFile.LowPart == 0 && information.EndOfFile.HighPart == 0)
						{
							void *data;
							if (info != INVALID_HANDLE_VALUE && (data = XLoadSectionByHandle(info)) != 0)
							{
								status = NtWriteFile(file, 0, 0, 0, &io, data, XGetSectionSize(info), 0);
								XFreeSectionByHandle(info);
							}
							else
							{
								WCHAR text[k_title_text_size];
								int length = _snwprintf(text, k_title_text_size, L"%lc%ls%lc%ls%ls", k_unicode_mark, L"TitleName", '=', title, L"\r\n") * sizeof(WCHAR);
								status = NtWriteFile(file, 0, 0, 0, &io, text, length, 0);
							}
						}
						NtClose(file);
					}
					else if (status == STATUS_OBJECT_NAME_COLLISION)
						status = 0;
				}
				if (NT_SUCCESS(status) && title_image != INVALID_HANDLE_VALUE)
					status = XapiCopySectionToFile(title_image, path, sizeof(path), "\\TitleImage.xbx");
				if (NT_SUCCESS(status) && save_image != INVALID_HANDLE_VALUE)
					status = XapiCopySectionToFile(save_image, path, sizeof(path), "\\SaveImage.xbx");
			}
			NtClose(handle);
			if (NT_SUCCESS(status))
				status = IoCreateSymbolicLink(letter, &path_string);
		}
	}
	return status;
}

// Connects T: and U: with the title's folders for its data and for saved games. The title's name and pictures go into the
// second.
// @retail 0x2d1a83
NTSTATUS WINAPI XapiSetupPerTitleDriveLetters(DWORD title_id, const WCHAR *title)
{
	char name[12];
	sprintf(name, "%08lx", title_id);
	NTSTATUS status = XapiMapLetterToDirectory(&g_drive_t, &g_title_data_directory, name, TRUE, 0, FALSE);
	if (NT_SUCCESS(status))
		status = XapiMapLetterToDirectory(&g_drive_u, &g_user_data_directory, name, TRUE, title, FALSE);
	return status;
}
