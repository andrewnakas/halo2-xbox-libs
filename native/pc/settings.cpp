// What the console knows of its owner, of itself, and of the running program: the settings, a few variables of the kernel, and the header of the program. Begin
// with g_settings: a port that wants other settings changes them there.
#include "parts.h"
#include "console_records.h"
#include "win32_values.h"

// ---- settings

enum { k_number = 4, k_bytes = 3 };                     // kinds of values: REG_DWORD and REG_BINARY of Windows
enum { k_longest_setting = 16, k_owner_settings_size = 256 };

struct s_setting { word index; byte kind; word size; byte value[k_longest_setting]; };

#define NUMBER(value) { (byte)(value), (byte)((value) >> 8), (byte)((value) >> 16), (byte)((value) >> 24) }
static s_setting g_settings[] =
{
	// of the owner. The time zone is that of Greenwich, without a time for the summer
	{ XC_TIMEZONE_BIAS, k_number, 4, NUMBER(0) },        // minutes that the local time is behind
	{ XC_TZ_STD_NAME, k_bytes, 4, { 'U', 'T', 'C', 0 } },
	{ XC_TZ_STD_DATE, k_bytes, 4, { 0 } },               // when the winter begins: month, week, day of the week, hour
	{ XC_TZ_STD_BIAS, k_number, 4, NUMBER(0) },
	{ XC_TZ_DLT_NAME, k_bytes, 4, { 'U', 'T', 'C', 0 } },
	{ XC_TZ_DLT_DATE, k_bytes, 4, { 0 } },               // when the summer begins
	{ XC_TZ_DLT_BIAS, k_number, 4, NUMBER(0) },
	{ XC_LANGUAGE, k_number, 4, NUMBER(1) },             // English
	{ XC_VIDEO, k_number, 4, NUMBER(0) },
	{ XC_AUDIO, k_number, 4, NUMBER(0) },                // two speakers
	{ XC_P_CONTROL_GAMES, k_number, 4, NUMBER(0) },      // titles for players of any age
	{ XC_MISC, k_number, 4, NUMBER(0) },                 // the console does not switch itself off
	{ XC_MAX_OS, k_bytes, k_owner_settings_size },       // all of them in one piece, see owner_settings
	// of the factory
	{ XC_FACTORY_SERIAL_NUMBER, k_bytes, 12, { '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0' } },          // ends with g_console_number
	{ XC_FACTORY_ETHERNET_ADDR, k_bytes, 6, { 0x00, 0x50, 0xf2, 0, 0, 0 } },          // the first three bytes say who made the network chip; ends with the same
	{ XC_FACTORY_ONLINE_KEY, k_bytes, 16, "a made-up key.." },
	{ XC_FACTORY_AV_REGION, k_number, 4, NUMBER(0x400100) },      // America, 60 pictures a second
	{ XC_FACTORY_GAME_REGION, k_number, 4, NUMBER(1) },           // America
};

static s_setting *find_setting(dword index)
{
	for (s_setting &setting : g_settings)
		if (setting.index == index)
			return &setting;
	return 0;
}

// Puts the owner's settings into one piece, as the console keeps them: four bytes for each, in this order, and zeros behind them.
static void owner_settings(byte *to)
{
	const word k_gap = 0xffff;
	static const word k_order[] = { k_gap, XC_TIMEZONE_BIAS, XC_TZ_STD_NAME, XC_TZ_DLT_NAME, k_gap, k_gap, XC_TZ_STD_DATE, XC_TZ_DLT_DATE, k_gap, k_gap,
		XC_TZ_STD_BIAS, XC_TZ_DLT_BIAS, XC_LANGUAGE, XC_VIDEO, XC_AUDIO, XC_P_CONTROL_GAMES, XC_P_CONTROL_PASSWORD, XC_P_CONTROL_MOVIES, XC_ONLINE_IP_ADDRESS,
		XC_ONLINE_DNS_ADDRESS, XC_ONLINE_DEFAULT_GATEWAY_ADDRESS, XC_ONLINE_SUBNET_ADDRESS, XC_MISC };

	memset(to, 0, k_owner_settings_size);
	for (word index : k_order)
	{
		const s_setting *setting = find_setting(index);
		if (setting != 0)
			memcpy(to, setting->value, setting->size);
		to += 4;
	}
}

extern "C"
{
	// Reads a setting. `kind` and `length` may be 0. Only the network library asks for XC_MAX_ALL, and only as noise for its random numbers: it gets some.
	NTSTATUS NTAPI ExQueryNonVolatileSetting(ULONG index, PULONG kind, PVOID value, ULONG size, PULONG length)
	{
		static const s_setting k_all = { XC_MAX_ALL, k_bytes, k_owner_settings_size };
		const s_setting *setting = index == XC_MAX_ALL ? &k_all : find_setting(index);
		if (setting == 0 || setting->size == 0)
			return STATUS_OBJECT_NAME_NOT_FOUND;
		if (kind != 0)
			*kind = setting->kind;
		if (length != 0)
			*length = setting->size;
		if (size < setting->size)
			return STATUS_BUFFER_TOO_SMALL;
		if (index == XC_MAX_ALL)
			system_noise(value, setting->size);
		else if (index == XC_MAX_OS)
			owner_settings((byte *)value);
		else
			memcpy(value, setting->value, setting->size);
		return STATUS_SUCCESS;
	}

	// The libraries call it by the address of its jump in the original, too (src/imports).
	long __stdcall ExQueryNonVolatileSetting_2d6f9c(unsigned long index, unsigned long *kind, void *value, unsigned long size, unsigned long *length)
	{
		return ExQueryNonVolatileSetting(index, kind, value, size, length);
	}

	// Changes a setting until the program ends. With a size of 0 it cannot be read anymore. The owner's settings in one piece (XC_MAX_OS) are made anew of the
	// single ones each time, so of these only kind and size change; no library writes them.
	NTSTATUS NTAPI ExSaveNonVolatileSetting(ULONG index, ULONG kind, const PVOID value, ULONG size)
	{
		s_setting *setting = find_setting(index);
		if (setting == 0 || size > k_longest_setting && index != XC_MAX_OS)
			return STATUS_INVALID_PARAMETER;
		setting->kind = (byte)kind;
		setting->size = (word)size;
		if (index != XC_MAX_OS)
			memcpy(setting->value, value, size);
		return STATUS_SUCCESS;
	}
}

// ---- the console itself

extern "C"
{
	XBOX_HARDWARE_INFO XboxHardwareInfo = { 0, 0xa3, 0xd4 };          // no hub is built in; then the revisions of two chips
	XBOX_KRNL_VERSION XboxKrnlVersion = { 1, 0, 1, 0 };   // of no kernel that the base library wants to mend (XapiApplyKernelPatches)
	ULONG HalDiskCachePartitionCount = 3;                // for temporary files: partition3 to partition5
	STRING HalDiskModelNumber = { 12, 13, (PCHAR)"MADE-UP DISK" };
	STRING HalDiskSerialNumber = { 4, 5, (PCHAR)"0001" };
	ULONG HalBootSMCVideoMode;                           // the kind of cable to the television: none that carries sound
	IDE_CHANNEL_OBJECT IdexChannelObject;                // of the disk. The base library stops it before a restart. It never has a request here

	// Keys. Those of a real console are not in this project. Two consoles only hear each other if they have the same XboxLANKey
	XBOX_KEY_DATA XboxHDKey = { 'k', 'e', 'y', ' ', 'o', 'f', ' ', 't', 'h', 'e', ' ', 'd', 'i', 's', 'k', '.' };
	XBOX_KEY_DATA XboxLANKey = { 'k', 'e', 'y', ' ', 'f', 'o', 'r', ' ', 'n', 'e', 't', 'w', 'o', 'r', 'k', 's' };
	XBOX_KEY_DATA XboxSignatureKey = { 'k', 'e', 'y', ' ', 'o', 'f', ' ', 't', 'h', 'e', ' ', 't', 'i', 't', 'l', 'e' };
	XBOX_KEY_DATA XboxAlternateSignatureKeys[16];
	UCHAR XePublicKeyData[284];
}

// ---- the running program

static s_certificate g_certificate;
s_executable g_executable;                              // the header that a program for the console has at its beginning
static char g_image_path[] = "\\Device\\CdRom0\\default.xbe";
extern "C" { ANSI_STRING XeImageFileName[1]; PLAUNCH_DATA_PAGE LaunchDataPage[1]; }

void settings_start()
{
	find_setting(XC_FACTORY_SERIAL_NUMBER)->value[11] += (byte)g_console_number;
	find_setting(XC_FACTORY_ETHERNET_ADDR)->value[5] = (byte)g_console_number;
	RtlInitAnsiString(XeImageFileName, g_image_path);

	g_certificate.size = sizeof(g_certificate);
	g_certificate.title_id = g_own_title.number;            // names the folders of its drives T: and U:
	g_certificate.version = 1;
	for (dword i = 0; g_own_title.name[i] != 0 && i < sizeof(g_certificate.title_name) / sizeof(word) - 1; i++)
		g_certificate.title_name[i] = (byte)g_own_title.name[i];
	memcpy(g_certificate.lan_key, "key of the title", sizeof(g_certificate.lan_key));
	g_executable.certificate = &g_certificate;
	g_executable.headers_size = LOWER_HALF(&g_certificate + 1) - LOWER_HALF(&g_executable);
	g_executable.stack_size = 0x10000;
	g_executable.heap_reserve = 0x100000;
	g_executable.heap_commit = PAGE_SIZE;
}

// ---- the page that a program leaves for the next one: a file beside the drives

const char k_launch_data[] = "\\Device\\launch_data";

void launch_data_start()
{
	char path[k_path_size];
	s_system_file *file;
	dword moved;

	if (!partition_file(k_launch_data, path) || system_file_open(path, false, &file) != _answer_good)
		return;
	*LaunchDataPage = (PLAUNCH_DATA_PAGE)MmAllocateContiguousMemory(PAGE_SIZE);
	memset(*LaunchDataPage, 0, PAGE_SIZE);
	system_file_read(file, 0, *LaunchDataPage, PAGE_SIZE, &moved);
	system_file_close(file);
	system_delete(path, false);
}

void launch_data_keep()
{
	char path[k_path_size];
	s_system_file *file;

	if (*LaunchDataPage == 0 || !partition_file(k_launch_data, path))
		return;
	system_file_make(path);
	if (system_file_open(path, true, &file) != _answer_good)
		return;
	system_file_write(file, 0, *LaunchDataPage, PAGE_SIZE);
	system_file_close(file);
}
