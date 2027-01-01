// The names of drives, folders and files in the base library, and a few numbers, which come from the executable of the game: see native/values/values.h.
// src/xapilib says beside each declaration what it is.
#include "xapi_lib.h"
#include "values.h"

// A name with its length, as the kernel takes it
#define NAME_FOR_THE_KERNEL(name, address) \
	WRITABLE(OBJECT_STRING, name, 1); \
	RECORDS(name, 1, address, "wwt")

extern "C"
{
	void __stdcall XapiShutdownNotification(HAL_SHUTDOWN_REGISTRATION *registration);

	// startup.cpp and title_update.cpp
	NAME_FOR_THE_KERNEL(g_cdrom_device, 0x4618d0)
	NAME_FOR_THE_KERNEL(g_data_partition, 0x4618d8)
	NAME_FOR_THE_KERNEL(g_drive_d, 0x4618c8)
	NAME_FOR_THE_KERNEL(g_drive_y, 0x4618c0)
	WRITABLE(HAL_SHUTDOWN_REGISTRATION, g_shutdown_registration, 1) = { { (PHAL_SHUTDOWN_NOTIFICATION)XapiShutdownNotification } };
	RECORDS(g_shutdown_registration, 1, 0x461d88, "adaa")

	// drive_letters.cpp and content.cpp
	NAME_FOR_THE_KERNEL(g_drive_t, 0x4618e0)
	NAME_FOR_THE_KERNEL(g_title_data_directory, 0x4618e8)
	NAME_FOR_THE_KERNEL(g_drive_u, 0x4618f0)
	NAME_FOR_THE_KERNEL(g_user_data_directory, 0x4618f8)
	NAME_FOR_THE_KERNEL(g_drive_w, 0x461924)

	// utility_drive.cpp
	NAME_FOR_THE_KERNEL(g_drive_z, 0x411c84)
	NAME_FOR_THE_KERNEL(g_drive_n, 0x411c8c)
	NAME_FOR_THE_KERNEL(g_whole_disk, 0x411cb4)

	// launch.cpp, content.cpp, find_content.cpp and saved_games.cpp
	NUMBERS(char, g_dashboard_partition, 30, 0x461870)
	NUMBERS(char, g_update_path_format, 46, 0x461890)
	NUMBERS(char, g_content_metadata_name, 17, 0x411aac)
	NUMBERS(char, g_found_content_metadata_name, 17, 0x416ef4)
	NUMBERS(char, g_find_content_pattern, 5, 0x416f34)
	NUMBERS(char, g_content_directory, 4, 0x416f40)
	NUMBERS(uint16_t, g_language_codes, 19, 0x416f84)
	NUMBERS(char, g_saved_game_metadata_name, 14, 0x416fb8)
	NUMBERS(char, g_find_all_pattern, 2, 0x417040)

	// heap_create.cpp: how a heap begins and when it gives memory back; memory.cpp: how the chips may use their pages
	NUMBERS(uint32_t, g_heap_segment_reserve, 1, 0x461d60)
	NUMBERS(uint32_t, g_heap_segment_commit, 1, 0x461d64)
	NUMBERS(uint32_t, g_heap_decommit_total_threshold, 1, 0x461d68)
	NUMBERS(uint32_t, g_heap_decommit_block_threshold, 1, 0x461d6c)
	NUMBERS(uint32_t, g_physical_protections, 4, 0x461860)

	// threads.cpp: the record of the variables that each thread has for itself. On the console compiled code finds them by _tls_index
	DWORD _tls_index;
	WRITABLE(s_tls_directory, g_tls_directory, 1) = { { 0, 0, &_tls_index } };
	RECORDS(g_tls_directory, 1, 0x411a30, "aaaadd")
}
