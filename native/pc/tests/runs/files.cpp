// Runs with files, folders, and signatures of what is in a file.
#include "runs.h"

extern "C"                        // functions of the base library that no header declares
{
	DWORD WINAPI XCalculateSignatureGetSize(DWORD kind);
	HANDLE WINAPI XCalculateSignatureBegin(DWORD kind);
	DWORD WINAPI XCalculateSignatureUpdate(HANDLE context, const void *data, DWORD size);
	DWORD WINAPI XCalculateSignatureEnd(HANDLE context, BYTE *signature);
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
}

// Signatures of the base library, by which a game sees that nobody has changed what it has saved.
void signatures()
{
	BYTE signature[32];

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
