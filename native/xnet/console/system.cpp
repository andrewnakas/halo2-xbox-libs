// What the network library asks of the console besides the kernel proper: settings, the hard disk, the header of the program, and a few functions of the
// base library and the C library. All names and keys in here are made up. Begin with system_start.
#include "console.h"
#include "win32_values.h"

s_console_setup g_setup;

// ---- what stands at a fixed place in the console: the block of the processor and the header of the running program

s_processor g_processor;

static s_certificate g_certificate;
static dword g_requests, g_disk_requests;                // of the online library: for memory, and to the hard disk
s_executable g_executable;

dword disk_delay() { return g_setup.disk_delay; }
bool memory_is_refused() { return g_setup.memory_refused != 0 && ++g_requests == g_setup.memory_refused; }
bool disk_is_refused() { return g_setup.disk_refused != 0 && ++g_disk_requests == g_setup.disk_refused; }

void system_start(const s_console_setup *setup)
{
	g_setup = *setup;
	g_requests = g_disk_requests = 0;
	devices_start(setup);
	g_certificate.title_id = 0x12345678;
	g_certificate.version = 1;
	for (long i = 0; i < k_key_size; i++)
		g_certificate.lan_key[i] = (byte)(0x30 + i);
	g_executable.certificate = &g_certificate;
	// The disk of a console that was in use before: it has settings, though nothing is set. The first random numbers are made from them as well, and two
	// runs have to be equal.
	s_settings settings;
	memset(&settings, 0, sizeof(settings));
	save_settings(&settings);
}

// ---- keys that each console has for itself, and one that all have

extern "C"
{
	XBOX_KEY_DATA XboxHDKey = { 'k', 'e', 'y', ' ', 'o', 'f', ' ', 't', 'h', 'e', ' ', 'd', 'i', 's', 'k', '.' };
	XBOX_KEY_DATA XboxLANKey = { 'k', 'e', 'y', ' ', 'f', 'o', 'r', ' ', 'n', 'e', 't', 'w', 'o', 'r', 'k', 's' };
	UCHAR XePublicKeyData[284];
	XBOX_KRNL_VERSION XboxKrnlVersion;    // only the challenge of the logon server reads this and the key above
}

// ---- settings that stay while the console is switched off

enum { k_serial_number_size = 12 };

// Gives a setting of the console. All that the libraries ask for are bytes.
extern "C" long __stdcall ExQueryNonVolatileSetting_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size)
{
	static const byte k_own_key[k_key_size] = { 'e', 'n', 'c', 'i', 'p', 'h', 'e', 'r', 'e', 'd', ' ', 'k', 'e', 'y', '.', '.' };
	byte all[k_console_settings_size];            // all settings in one piece: only noise for the random numbers
	char serial_number[] = "000000000001";
	const void *from;

	memset(all, 0x5a, sizeof(all));
	serial_number[k_serial_number_size - 1] += (char)g_setup.role;           // so the consoles of a run differ
	if (index == XC_FACTORY_ETHERNET_ADDR)
		from = g_setup.mac, *result_size = sizeof(g_setup.mac);
	else if (index == XC_MAX_ALL)
		from = all, *result_size = sizeof(all);
	else if (index == XC_FACTORY_SERIAL_NUMBER)
		from = serial_number, *result_size = k_serial_number_size;
	else if (index == XC_FACTORY_ONLINE_KEY)
		from = k_own_key, *result_size = sizeof(k_own_key);
	else
		return STATUS_OBJECT_NAME_NOT_FOUND;
	if (size < *result_size)
		return STATUS_BUFFER_TOO_SMALL;
	*type = 3;                                    // REG_BINARY of Windows
	memcpy(data, from, *result_size);
	return STATUS_SUCCESS;
}

// ---- the hard disk: only the sectors 8 to 31, which have the settings

enum { k_disk_sector = 512, k_disk_first = 8 * k_disk_sector, k_disk_end = 32 * k_disk_sector };
static byte g_disk[k_disk_end - k_disk_first];
static HANDLE const k_disk_handle = (HANDLE)0x64;

extern "C"
{
	STRING HalDiskModelNumber = { 12, 13, (PCHAR)"MADE-UP DISK" };
	STRING HalDiskSerialNumber = { 4, 5, (PCHAR)"0001" };

	VOID NTAPI RtlInitAnsiString(PANSI_STRING to, PCSZ from)
	{
		to->Buffer = (PCHAR)from;
		to->Length = (USHORT)strlen(from);
		to->MaximumLength = to->Length + 1;
	}

	NTSTATUS NTAPI NtOpenFile(PHANDLE handle, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, ULONG, ULONG)
	{
		*handle = k_disk_handle;
		return STATUS_SUCCESS;
	}

	// Closes the disk, a file of the online library, or an event of kernel_make_event.
	NTSTATUS NTAPI NtClose(HANDLE handle)
	{
		if (handle == 0)
			return STATUS_INVALID_HANDLE;
		if (handle != k_disk_handle && !close_file(handle))
			ObfDereferenceObject(handle);
		return STATUS_SUCCESS;
	}

	static byte *disk_place(HANDLE disk, dword size, const LARGE_INTEGER *offset)
	{
		if (disk != k_disk_handle || offset->QuadPart < k_disk_first || offset->QuadPart + size > k_disk_end)
			stop_with("the disk has nothing at this place", (dword)offset->QuadPart);
		return g_disk + (dword)offset->QuadPart - k_disk_first;
	}

	NTSTATUS NTAPI NtReadFile(HANDLE disk, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK status, PVOID data, ULONG size, PLARGE_INTEGER offset)
	{
		dword moved;
		if (!transfer_file(disk, data, size, (int64 *)offset, false, &moved))
			memcpy(data, disk_place(disk, size, offset), moved = size);
		status->Information = moved;
		return moved == 0 && size != 0 ? STATUS_END_OF_FILE : STATUS_SUCCESS;
	}

	NTSTATUS NTAPI NtWriteFile(HANDLE disk, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK, PVOID data, ULONG size, PLARGE_INTEGER offset)
	{
		dword moved;
		if (!transfer_file(disk, data, size, (int64 *)offset, true, &moved))
			memcpy(disk_place(disk, size, offset), data, size);
		return STATUS_SUCCESS;
	}
}

// How much room there is on a disk, a gigabyte and some more, and how much memory: goes into the first random numbers, which so differ from console to
// console. The caller may leave each of the three numbers out.
extern "C" long __stdcall GetDiskFreeSpaceExA(const char *, void *available, void *total, void *free)
{
	void *const places[3] = { available, total, free };
	for (long i = 0; i < 3; i++)
		if (places[i] != 0)
			*(qword *)places[i] = (1 << 30) + g_setup.noise;
	return 1;
}

extern "C" NTSTATUS NTAPI MmQueryStatistics(PMM_STATISTICS statistics)
{
	memset(statistics, 0, sizeof(*statistics));
	statistics->AvailablePages = 1000;
	return STATUS_SUCCESS;
}

// Memory of a program, from the same pool as that of the kernel.
extern "C" void *__stdcall LocalAlloc(unsigned int flags, unsigned long size)
{
	void *memory = ExAllocatePoolWithTag(size, 'lcoL');
	if (memory != 0 && (flags & LMEM_ZEROINIT))
		memset(memory, 0, size);
	return memory;
}

extern "C" void *__stdcall LocalFree(void *memory)
{
	ExFreePool(memory);
	return 0;
}

// ---- errors, texts and arithmetic

extern "C"
{
	// Turns a status into an error of Windows. The library only has such as were made of an error (0x8007....), and the one of a disk that refuses a request.
	ULONG NTAPI RtlNtStatusToDosError(NTSTATUS status)
	{
		if ((status & 0xffff0000) == 0x80070000)
			return status & 0xffff;
		if (status == (NTSTATUS)0xc0000185)            // STATUS_IO_DEVICE_ERROR
			return 1117;                               // ERROR_IO_DEVICE
		stop_with("a status that this kernel does not know", status);
		return 0;
	}

	static int small_letter(int c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; }

	int __cdecl _strnicmp(const char *a, const char *b, size_t count)
	{
		for (; count > 0; count--, a++, b++)
		{
			int difference = small_letter((byte)*a) - small_letter((byte)*b);
			if (difference != 0 || *a == 0)
				return difference;
		}
		return 0;
	}

	int __cdecl _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t count)
	{
		for (; count > 0; count--, a++, b++)
		{
			int difference = small_letter(*a) - small_letter(*b);
			if (difference != 0 || *a == 0)
				return difference;
		}
		return 0;
	}

	// From UTF-8, for characters below 0x10000. A `size` of -1 stands for a text up to its zero. With a `result_size` of 0 it only counts the characters.
	int __stdcall MultiByteToWideChar(unsigned int, dword, const char *text, int size, wchar_t *result, int result_size)
	{
		int count = 0;
		if (size == -1)
			size = strlen(text) + 1;
		for (int at = 0; at < size; count++)
		{
			byte first = text[at];
			int length = first < 0x80 ? 1 : first < 0xe0 ? 2 : 3;
			dword character = length == 1 ? first : first & (0xff >> (length + 1));
			for (int i = 1; i < length && at + i < size; i++)
				character = character << 6 | (text[at + i] & 0x3f);
			at += length;
			if (result_size == 0)
				continue;
			if (count == result_size)
				return 0;
			result[count] = (wchar_t)character;
		}
		return count;
	}

	int __stdcall MulDiv(int a, int b, int c)
	{
		if (c == 0)
			return -1;
		int64 product = (int64)a * b;
		return (int)((product + ((product < 0) == (c < 0) ? c / 2 : -(c / 2))) / c);
	}
}

// ---- what only the challenge of the logon server asks for, which does not run here

extern "C"
{
	static void not_here(const char *name) { stop_with(name, 0); }

	NTSTATUS NTAPI ObReferenceObjectByName(POBJECT_STRING, ULONG, POBJECT_TYPE, PVOID, PVOID *) { not_here("ObReferenceObjectByName"); return 0; }
	PIRP NTAPI IoBuildSynchronousFsdRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PLARGE_INTEGER, PKEVENT, PIO_STATUS_BLOCK)
	{
		not_here("IoBuildSynchronousFsdRequest");
		return 0;
	}
	NTSTATUS FASTCALL IofCallDriver(PDEVICE_OBJECT, PIRP) { not_here("IofCallDriver"); return 0; }
}
