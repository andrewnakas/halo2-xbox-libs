// The network settings on the hard disk, including the lease and an optional PPP session. Begin with load_settings and
// save_settings. On shutdown save_connection clears the saved PPP session.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

enum
{
	k_sector_data_size = 0x1ec,       // as s_settings
	k_sector_magic = 0x79132568,
	k_sector_end = 0xaa550000,
	k_settings_magic = 0x58425632,    // "2VBX"
	k_settings_end = 0x58424350,      // "PCBX"
	k_first_sector = 8,
	k_sector_count = 24,
	k_signed_size = 0x1b0,            // from s_settings::magic to the end
};

// The settings have 24 sectors in front of the first partition. The network takes the first one; the online library uses others.
struct s_sector
{
	dword magic;
	dword version;                // 0x4
	dword count;                  // 0x8
	byte data[k_sector_data_size];    // 0xc
	dword checksum;               // 0x1f8: over the whole sector, with 0 in this place
	dword end_magic;              // 0x1fc
};
CHECK_SIZE(s_sector, 0x200);

// Opens the whole hard disk; the settings lie in its sectors 8 to 31. Returns INVALID_HANDLE_VALUE if that fails.
// @retail 0x3cf8ae
HANDLE __stdcall open_settings_disk()
{
	HANDLE disk;
	ANSI_STRING name;
	OBJECT_ATTRIBUTES attributes;
	IO_STATUS_BLOCK status;
	RtlInitAnsiString(&name, "\\Device\\Harddisk0\\partition0");
	attributes.RootDirectory = 0;
	attributes.ObjectName = &name;
	attributes.Attributes = OBJ_CASE_INSENSITIVE;
	if (FAILED(NtOpenFile(&disk, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &attributes, &status, FILE_SHARE_READ | FILE_SHARE_WRITE,
		FILE_SYNCHRONOUS_IO_ALERT)))
		disk = INVALID_HANDLE_VALUE;
	return disk;
}

// Closes the disk of open_settings_disk, if it is open. Always returns true.
// @retail 0x3cf8fc
long __stdcall close_settings_disk(HANDLE disk)
{
	if (disk != INVALID_HANDLE_VALUE)
		NtClose(disk);
	return 1;
}

// Returns the sum of all dwords, with the carries added.
// @asm 0x3cf9ac
// @retail 0x3cf9ac
dword __stdcall sum_dwords(const void *data, dword byte_count)
{
	__asm
	{
		mov ecx, data
		mov edx, byte_count
		xor eax, eax
		xor ebx, ebx
		shr edx, 2
		test edx, edx
		je done
next:
		add eax, [ecx]
		adc ebx, 0
		add ecx, 4
		dec edx
		jne next
done:
		add eax, ebx
		adc eax, 0
	}
}

// Gives a sector its checksum.
__forceinline void set_checksum(s_sector *sector)
{
	sector->checksum = 0;
	sector->checksum = ~sum_dwords(sector, sizeof(*sector));
}

// Reads the k_sector_data_size bytes of one of the 24 settings sectors; `data` must have room for all of them, since the size in
// the last parameter does not count. Returns 1, or 0 if there is no sector with this number, if the disk is not open or cannot
// be read, or if the sector is damaged or was never written; `data` then stays as it was.
// @retail 0x3cf9d6
long __stdcall read_settings_sector(HANDLE disk, dword index, void *data, dword)
{
	if (disk == INVALID_HANDLE_VALUE)
		return 0;
	if (index >= k_sector_count)
		return 0;
	s_sector sector;
	IO_STATUS_BLOCK status;
	LARGE_INTEGER offset;
	offset.QuadPart = (index + k_first_sector) * sizeof(sector);
	if (FAILED(NtReadFile(disk, 0, 0, 0, &status, &sector, sizeof(sector), &offset)))
		return 0;
	dword checksum = sector.checksum;
	set_checksum(&sector);
	if (sector.magic != k_sector_magic || sector.end_magic != k_sector_end || sector.version < 1 || sector.count < 1 || sector.checksum != checksum)
		return 0;
	memcpy(data, sector.data, sizeof(sector.data));
	return 1;
}

// Writes k_sector_data_size bytes into one of the 24 settings sectors, with marks and checksum; the size in the last parameter
// does not count. Returns 1, or 0 if there is no sector with this number, or if the disk is not open or cannot be written.
// @retail 0x3cfa8d
long __stdcall write_settings_sector(HANDLE disk, dword index, const void *data, dword)
{
	if (disk == INVALID_HANDLE_VALUE)
		return 0;
	if (index >= k_sector_count)
		return 0;
	s_sector sector;
	IO_STATUS_BLOCK status;
	LARGE_INTEGER offset;
	offset.QuadPart = (index + k_first_sector) * sizeof(sector);
	sector.magic = k_sector_magic;
	sector.version = 1;
	sector.count = 1;
	sector.end_magic = k_sector_end;
	memcpy(sector.data, data, sizeof(sector.data));
	set_checksum(&sector);
	if (FAILED(NtWriteFile(disk, 0, 0, 0, &status, &sector, sizeof(sector), &offset)))
		return 0;
	return 1;
}

// Returns the settings disk that the stack has open, or opens it if there is no stack. done_with_settings_disk goes with it.
__forceinline HANDLE use_settings_disk()
{
	return g_network_stack != 0 ? g_network_stack->disk : open_settings_disk();
}

// Closes the settings disk if use_settings_disk has opened it.
__forceinline void done_with_settings_disk(HANDLE disk)
{
	if (g_network_stack == 0)
		close_settings_disk(disk);
}

// Signs a copy of the network settings with the key of this console and writes it to the disk. Returns 1, or 0 if it cannot be written.
// @retail 0x3cfb30
long __stdcall save_settings(s_settings *settings)
{
	HANDLE disk = use_settings_disk();
	s_settings copy = *settings;
	copy.magic = k_settings_magic;
	copy.end_magic = k_settings_end;
	hmac_digest(&XboxHDKey, k_key_size, &copy.magic, k_signed_size, &copy.magic, sizeof(copy.magic), copy.digest, sizeof(copy.digest));
	long result = write_settings_sector(disk, 0, &copy, sizeof(copy));
	done_with_settings_disk(disk);
	return result;
}

// Reads the network settings from the disk. If their signature is not that of this console, the caller gets empty settings, which
// are also saved: the signed part is zeros but for its two marks, and field_14 is 0. Only the copy on the disk then has the digest
// that fits. Always returns true, even if the disk can neither be read nor written. It is not checked whether the read has worked:
// if it has not, the signature is checked over what the caller has had in `settings`, and `random` keeps those bytes.
// @retail 0x3cfbdc
long __stdcall load_settings(s_settings *settings)
{
	HANDLE disk = use_settings_disk();
	read_settings_sector(disk, 0, settings, sizeof(*settings));
	dword magic = k_settings_magic;
	if (!hmac_is_right(&XboxHDKey, k_key_size, &settings->magic, k_signed_size, &magic, sizeof(magic), settings->digest, sizeof(settings->digest)))
	{
		memset(&settings->magic, 0, k_signed_size);
		settings->field_14 = 0;
		settings->magic = k_settings_magic;
		settings->end_magic = k_settings_end;
		save_settings(settings);
	}
	done_with_settings_disk(disk);
	return 1;
}

// Saves the lease and the PPP session, so that the next start can use the lease and end the session; without `always` only
// if they are new. `forget_session` leaves the PPP session out. Always returns true, also if there is no stack or the disk
// cannot be written.
// @retail 0x3cfc76
long __stdcall save_connection(long always, long forget_session)
{
	if (g_network_stack != 0 && (always || g_network_stack->store_connection(0)))
	{
		s_settings settings;
		load_settings(&settings);
		g_network_stack->store_connection(&settings);
		if (forget_session)
		{
			memset(&settings.ppp_mac, 0, sizeof(settings.ppp_mac));
			settings.ppp_session = 0;
		}
		save_settings(&settings);
	}
	return 1;
}

// Notes which port the router passes on to this console; 0 stands for the usual one. It is saved on the disk only while
// the address is a lease and the router is known (set_forwarded_port). Always returns true.
// @retail 0x3cfce0
long __stdcall network_set_forwarded_port(word number)
{
	if (g_network_stack != 0)
	{
		s_settings settings;
		if (load_settings(&settings) && g_network_stack->set_forwarded_port(&settings, number))
			save_settings(&settings);
	}
	return 1;
}

// Starts the search for an address if the state is k_search_off and the settings can be read from disk. A refused renewal
// can leave this state with an address still in use.
// @retail 0x3cfd2e
void c_client::network_configure_if_idle()
{
	if (g_network_stack->search_state == k_search_off)
	{
		s_settings settings;
		if (load_settings(&settings))
			network_configure(&settings, 0);
	}
}
