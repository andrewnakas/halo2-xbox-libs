// Runs with signature files (src/xonlines): such a file says what the bytes of the other files in its folder have to be. The base library finds content by it.
// The test compares each file that is written here, byte by byte.
#include "runs.h"
#include "signatures.h"

extern "C"                        // functions of the base library that no header declares
{
	HANDLE WINAPI XFindFirstContent(const char *root, DWORD kinds, s_find_content_data *data);
	BOOL WINAPI XFindNextContent(HANDLE find, s_find_content_data *data);
	BOOL WINAPI XFindClose(void *find);
	BOOL WINAPI XInstallContentSignaturesEx(DWORD title_id, const char *source_path, const char *directory, DWORD flags);
	s_loaded_content *WINAPI XLoadContentSignaturesEx(DWORD title_id, const char *directory);
	void WINAPI XCloseContentSignatures(s_loaded_content *content);
	dword __stdcall XNetGetEthernetLinkStatus();
}
extern char g_signature_file_folder[];                  // src/xonlines/signature_file.cpp: where files are that come without their bytes

static BYTE g_bytes[0x8000];                            // what is in the files

// Begins the signature file of the folder T:\$C\1234006400000000 + `offer`.
static void begin(dword offer, DWORD flags, const void *description, DWORD size)
{
	char path[64];

	CreateDirectoryA("T:\\$C", 0);
	sprintf(g_signature_file_folder, "T:\\$C\\%016llX", 0x1234006400000000ll + offer);
	step(g_signature_file_folder, CreateDirectoryA(g_signature_file_folder, 0));
	sprintf(path, "%s\\ContentMeta.xbx", g_signature_file_folder);
	say("begun: %d\n", XcsCreateSignatureFile(path, g_signature_file_folder));
	say("the head: %d\n", XcsSetSignatureFileInformationEx(0x12340064, offer, 0x12340064, 1, flags, description, size));
}

// The caller has a signature for each file, and gives the same one twice now and then.
static void with_given_signatures()
{
	static const char *const k_names[] = { "zebra.map", "alpha.map", "Middle.map", "sub\\one.dat", "sub\\two.dat", "last", "beta.txt" };

	begin(1, 0, 0, 0);
	for (dword i = 0; i < sizeof(k_names) / sizeof(k_names[0]); i++)
	{
		fill(g_bytes, 20, (byte)(i % 3));
		say("%s: %d\n", k_names[i], XcsRegisterSignatureWithData(k_number_later, k_signature_of_part, g_bytes, 20, k_names[i], 0, 100 + i, g_bytes, 100 + i));
	}
	say("written: %d\n", XcsWriteSignatureFile());
}

// The library computes the signatures: of two parts of each of 70 files, more than its tables have room for at first. Every second file it reads from the disk
// by itself, a long one in pieces.
static void with_computed_signatures()
{
	static const DWORD k_sizes[] = { 1, 300, 0x2000, 0x2001, 30000 };
	const DWORD flags = k_signature_of_part | k_signature_made_here;
	char name[32], path[96];
	DWORD written;

	begin(2, 0, 0, 0);
	for (dword i = 0; i < 70; i++)
	{
		const DWORD size = k_sizes[random_number(sizeof(k_sizes) / sizeof(k_sizes[0]))], middle = size / 2;
		const BYTE *data = i & 1 ? 0 : g_bytes;
		for (DWORD j = 0; j < size; j++)
			g_bytes[j] = (BYTE)random_number(256);
		sprintf(name, "level%02u.map", (unsigned)(i * 37 % 70));
		sprintf(path, "%s\\%s", g_signature_file_folder, name);
		HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
		WriteFile(file, g_bytes, size, &written, 0);
		CloseHandle(file);
		say("%s: %d", name, XcsRegisterSignatureWithData(k_number_later, flags, 0, 0, name, 0, middle, data, data != 0 ? size : 0));
		say(", %d\n", XcsRegisterSignatureWithData(k_number_later, flags, 0, 0, name, middle, 0, data, data != 0 ? size : 0));
	}
	say("a file that is not there: %d\n", XcsRegisterSignatureWithData(k_number_later, flags, 0, 0, "no.map", 0, 0, 0, 0));
	say("written: %d\n", XcsWriteSignatureFile());
}

// The functions of the online library for a signature with the key of the logon. The key is made up: the signature is the sum of all bytes.
static dword g_sum;

static void *__stdcall logon_begin(unsigned long kind)
{
	static dword context;
	context = kind;                                     // such a record begins with it
	g_sum = 0;
	return &context;
}

static unsigned long __stdcall logon_add(void *, const void *data, unsigned long size)
{
	for (unsigned long i = 0; i < size; i++)
		g_sum = g_sum * 31 + ((const byte *)data)[i];
	return 0;
}

static unsigned long __stdcall logon_end(void *, void *signature)
{
	for (dword i = 0; i < k_online_signature_size; i++)
		((byte *)signature)[i] = (byte)(g_sum >> i % 4 * 8);
	return 0;
}

// The file is also signed with the key of the user's logon.
static void with_logon()
{
	g_online_signature_begin_call = logon_begin;
	g_online_signature_add_call = logon_add;
	g_online_signature_end_call = logon_end;
	begin(3, k_content_has_options, "what the content is called", 26);
	say("a.map: %d\n", XcsRegisterSignatureWithData(k_number_later, k_signature_of_part | k_signature_made_here, 0, 0, "a.map", 0, 5, (const BYTE *)"maps!", 5));
	say("written: %d", XcsWriteSignatureFile());
	say(", the sum: %x\n", (unsigned)g_sum);
}

void signature_files()
{
	with_given_signatures();
	with_computed_signatures();
	with_logon();
	say("the cable: %x\n", (unsigned)XNetGetEthernetLinkStatus());
}

static void say_content()
{
	s_find_content_data found;
	HANDLE find = XFindFirstContent("T:\\", 0, &found);

	for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = XFindNextContent(find, &found))
	{
		say("found %s, offer %x %x:", found.directory, (unsigned)found.offering_high, (unsigned)found.offering_low);
		for (dword i = 0; found.display_name[i] != 0; i++)
			say(" %x", (unsigned)found.display_name[i]);
		say("\n");
	}
	say("no more: %u\n", (unsigned)GetLastError());
	if (find != INVALID_HANDLE_VALUE)
		XFindClose(find);
}

// The program makes content by itself: writes the signature file, has it signed for this console, finds the content and loads its signatures.
void content()
{
	static const WCHAR k_description[] = L"[Default]\r\nName=Made here\r\n";
	const DWORD k_unchecked_and_usable = 3;

	begin(5, 0, k_description, sizeof(k_description) - sizeof(WCHAR));
	XcsRegisterSignatureWithData(k_number_later, k_signature_of_part | k_signature_made_here, 0, 0, "a.map", 0, 5, (const BYTE *)"maps!", 5);
	say("written: %d\n", XcsWriteSignatureFile());
	say_content();
	step("signed", XInstallContentSignaturesEx(0, 0, g_signature_file_folder, k_unchecked_and_usable));
	say_content();
	s_loaded_content *loaded = XLoadContentSignaturesEx(0, g_signature_file_folder);
	step("loaded", loaded != 0);
	if (loaded != 0)
	{
		for (dword i = 0; i < k_digest_size; i++)
			say("%02x ", loaded->files_data[12 + i]);       // the one signature: it follows three numbers
		say("\n");
		XCloseContentSignatures(loaded);
	}
}
