// Runs with files, folders, saved games, and what one program leaves for the next.
#include "runs.h"

extern "C"                        // functions of the base library that no header declares
{
	DWORD WINAPI XCreateSaveGame(const char *root, const WCHAR *name, DWORD disposition, DWORD flags, char *result, UINT result_size);
	DWORD WINAPI XDeleteSaveGame(const char *root, const WCHAR *name);
	HANDLE WINAPI XFindFirstSaveGame(const char *root, s_find_save_data *data);
	BOOL WINAPI XFindNextSaveGame(HANDLE find, s_find_save_data *data);
	BOOL WINAPI XFindClose(void *find);
	DWORD WINAPI XCalculateSignatureGetSize(DWORD kind);
	HANDLE WINAPI XCalculateSignatureBegin(DWORD kind);
	DWORD WINAPI XCalculateSignatureUpdate(HANDLE context, const void *data, DWORD size);
	DWORD WINAPI XCalculateSignatureEnd(HANDLE context, BYTE *signature);
	BOOL WINAPI XFormatUtilityDrive(void);
	DWORD WINAPI XGetLaunchInfo(DWORD *type, void *data);
	HRESULT WINAPI XoUpdateLoadXBEInfo(const char *path, s_certificate *certificate);
	NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data);
	DWORD WINAPI GetFileAttributesA(const char *path);
	BOOL WINAPI SetFileAttributesA(const char *path, DWORD attributes);
}

static HANDLE open_file(const char *path, DWORD how, DWORD flags = FILE_ATTRIBUTE_NORMAL)
{
	HANDLE file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, 0, how, flags, 0);
	step(path, file != INVALID_HANDLE_VALUE);
	return file;
}

static void make(const char *path, const char *text)
{
	DWORD written;
	HANDLE file = open_file(path, CREATE_ALWAYS);
	WriteFile(file, text, (DWORD)strlen(text), &written, 0);
	CloseHandle(file);
}

// Reads from where a file is, and says what comes.
static void say_text(HANDLE file, DWORD size)
{
	char text[64] = "";
	DWORD count = 0;
	const BOOL good = ReadFile(file, text, MIN(size, sizeof(text) - 1), &count, 0);
	say("read %d, %u bytes: %s\n", good, (unsigned)count, text);
}

void files()
{
	LARGE_INTEGER far, position;
	DWORD written, high = 0;
	HANDLE file = open_file("T:\\notes.txt", CREATE_NEW);

	say("written: %d", WriteFile(file, "The first line\r\nThe second line\r\n", 33, &written, 0));
	say(", %u bytes\n", (unsigned)written);
	say("to 4: %u\n", (unsigned)SetFilePointer(file, 4, 0, FILE_BEGIN));
	say_text(file, 10);
	say("back from the end: %u\n", (unsigned)SetFilePointer(file, -6, 0, FILE_END));
	say_text(file, 10);
	step("before the start", SetFilePointer(file, -1, 0, FILE_BEGIN));
	far.QuadPart = 0x100000005LL;                       // more than 32 bits
	say("far away: %d", SetFilePointerEx(file, far, &position, FILE_BEGIN));
	say(", %x %x\n", (unsigned)position.HighPart, (unsigned)position.LowPart);
	SetFilePointer(file, 15, 0, FILE_BEGIN);
	step("cut off", SetEndOfFile(file));
	say("%u bytes", (unsigned)GetFileSize(file, &high));
	say(", %u\n", (unsigned)high);
	open_file("T:\\notes.txt", OPEN_EXISTING);          // the first one lets nobody else in
	step("closed", CloseHandle(file));
	step("closed twice", CloseHandle(file));
	CloseHandle(open_file("T:\\none.txt", OPEN_EXISTING));

	// a transfer that need not have ended when the call comes back
	s_overlapped transfer;
	memset(&transfer, 0, sizeof(transfer));
	transfer.offset = 100;
	transfer.event = CreateEventA(0, FALSE, FALSE, 0);
	file = open_file("T:\\overlapped.dat", CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED);
	say("begun: %d\n", WriteFile(file, "far behind", 10, 0, &transfer));
	say("done: %d", GetOverlappedResult(file, &transfer, &written, TRUE));
	say(", %u bytes, the event: %x\n", (unsigned)written, (unsigned)WaitForSingleObject(transfer.event, 0));
	CloseHandle(transfer.event);
	CloseHandle(file);
	step("deleted", DeleteFileA("T:\\overlapped.dat"));
	step("deleted twice", DeleteFileA("T:\\overlapped.dat"));
}

static void search(const char *pattern)
{
	s_find_data found;
	HANDLE find = FindFirstFileA(pattern, &found);

	say("search for %s:\n", pattern);
	for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = FindNextFileA(find, &found))
		say("  %s, attributes %x, %u bytes\n", found.name, (unsigned)found.attributes, (unsigned)found.size_low);
	say("  error %u\n", (unsigned)GetLastError());
	if (find != INVALID_HANDLE_VALUE)
		CloseHandle(find);
}

void folders()
{
	step("made", CreateDirectoryA("T:\\maps", 0));
	step("made twice", CreateDirectoryA("T:\\maps", 0));
	make("T:\\maps\\two.map", "second");
	make("T:\\maps\\one.map", "first map");
	make("T:\\maps\\read me.txt", "");
	SetFileAttributesA("T:\\maps\\one.map", FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN);
	search("T:\\maps\\*");
	search("T:\\maps\\*.map");
	search("T:\\maps\\?e*");
	search("T:\\*.bmp");
	step("deleted", DeleteFileA("T:\\maps\\one.map"));
	step("the folder is deleted", RemoveDirectoryA("T:\\maps"));
	say("attributes: %x\n", (unsigned)GetFileAttributesA("T:\\maps\\one.map"));
	// the drive for temporary files, which is emptied
	say("drive Z: %d\n", XMountUtilityDrive(TRUE));
	make("Z:\\temporary.dat", "for now");
	say("emptied: %d\n", XFormatUtilityDrive());
	search("Z:\\*");
}

void saved_games()
{
	static const WCHAR *const k_names[] = { L"Chapter 1", L"The third room", L"\x00fc\x20ac" };
	char path[k_path_size];
	s_find_save_data found;
	BYTE signature[32];

	for (const WCHAR *name : k_names)
	{
		say("a saved game: %u", (unsigned)XCreateSaveGame("U:\\", name, CREATE_NEW, 0, path, sizeof(path)));
		say(", %s\n", path);
		strcat(path, "hero.sav");
		make(path, "the hero");
	}
	say("made twice: %u\n", (unsigned)XCreateSaveGame("U:\\", k_names[0], CREATE_NEW, 0, path, sizeof(path)));
	say("deleted: %u\n", (unsigned)XDeleteSaveGame("U:\\", k_names[1]));
	HANDLE find = XFindFirstSaveGame("U:\\", &found);
	for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = XFindNextSaveGame(find, &found))
	{
		say("found %s:", found.directory);
		for (dword i = 0; found.display_name[i] != 0; i++)
			say(" %x", (unsigned)found.display_name[i]);
		say("\n");
	}
	step("the search ends", XFindClose(find));
	// a signature, by which a game sees that nobody has changed what it has saved
	for (DWORD kind = 0; kind < 3; kind++)
	{
		HANDLE context = XCalculateSignatureBegin(kind);
		const DWORD size = XCalculateSignatureGetSize(kind);
		memset(signature, 0, sizeof(signature));
		XCalculateSignatureUpdate(context, "the ", 4);
		XCalculateSignatureUpdate(context, "hero", 4);
		say("signature %u: %u, %u bytes:", (unsigned)kind, (unsigned)XCalculateSignatureEnd(context, signature), (unsigned)size);
		for (DWORD i = 0; i < size && i < sizeof(signature); i++)
			say(" %02x", signature[i]);
		say("\n");
	}
}

// The library reads the certificate of another program, by the header of its file: there an address is a number with 32 bits.
void program_on_the_disc()
{
	const DWORD k_base = 0x10000, k_certificate_at = 0x178, k_certificate = k_base + k_certificate_at;
	BYTE file[k_certificate_at + sizeof(s_certificate)] = "XBEH";
	s_certificate certificate = {};
	DWORD written;

	memcpy(file + 0x104, &k_base, sizeof(k_base));      // the places of s_executable::base and certificate on the console
	memcpy(file + 0x118, &k_certificate, sizeof(k_certificate));
	file[k_certificate_at + 8] = 0x64;                  // the first byte of s_certificate::title_id
	HANDLE handle = open_file("T:\\new.xbe", CREATE_ALWAYS);
	WriteFile(handle, file, sizeof(file), &written, 0);
	CloseHandle(handle);
	say("read: %x", (unsigned)XoUpdateLoadXBEInfo("T:\\new.xbe", &certificate));
	say(", title %x\n", (unsigned)certificate.title_id);
}

void next_program()
{
	static BYTE data[0xc00];                            // as long as the page has room
	DWORD type = 77;

	step("nothing was left before", XGetLaunchInfo(&type, data));
	say("%u\n", (unsigned)type);
	for (dword i = 0; i < sizeof(data); i++)
		data[i] = (BYTE)(i * 7);
	say("written: %x\n", (unsigned)XWriteTitleInfoNoReboot("D:\\next.xbe", 0, FALSE, LDT_TITLE, 0x12340064, data));
	say("%s\n", (*LaunchDataPage)->Header.szLaunchPath);
	HalReturnToFirmware(HalQuickRebootRoutine);     // the page is a file then, which the test compares
}
