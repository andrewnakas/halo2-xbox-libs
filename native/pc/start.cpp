// Starts the kernel for a program, and ends both. Begin with kernel_start_here.
#include "parts.h"

const int k_exit_restarts = 3;                          // the exit code when the console would restart

dword g_console_number;

void kernel_start_here(const char *folder, dword console_number)
{
	g_console_number = console_number;
	clock_start();
	if (!drives_start(folder))
	{
		char why[k_path_size + 64];
		snprintf(why, sizeof(why), "the drives of the console cannot be made in %s", folder);
		stop_with(why, 0);
	}
	deferred_calls_start();
	interrupts_start();
	settings_start();
	devices_start();                                    // with them comes the memory
	launch_data_start();
	threads_start();
}

s_left what_is_left()
{
	s_left left;
	dword bytes;

	objects_count(&left.handles, &left.objects);
	left.threads = threads_count();
	kernel_count_memory(&left.blocks, &bytes);
	left.pages = kernel_count_pages();
	left.ranges = ranges_count();
	left.game_blocks = g_game_blocks;
	return left;
}

// ---- the end

static LIST_ENTRY g_shutdown = { &g_shutdown, &g_shutdown };         // who wants to be told before the console restarts

// Somebody wants to be told, or, without `add`, no longer.
extern "C" VOID NTAPI HalRegisterShutdownNotification(PHAL_SHUTDOWN_REGISTRATION registration, BOOLEAN add)
{
	LIST_ENTRY *entry = &registration->ListEntry;

	if (add)
		InsertTailList(&g_shutdown, entry)
	else
		RemoveEntryList(entry)
}

void program_ends(int exit_code)
{
	while (g_shutdown.Flink != &g_shutdown)
	{
		LIST_ENTRY *entry = g_shutdown.Flink;
		PHAL_SHUTDOWN_REGISTRATION registration = CONTAINING_RECORD(entry, HAL_SHUTDOWN_REGISTRATION, ListEntry);

		RemoveEntryList(entry)
		InitializeListHead(entry);                      // so that it does no harm if it takes itself out
		registration->NotificationRoutine(registration);
	}
	exit(exit_code);
}

// The console restarts into another program, whose name and data are in the page that outlives this. On a PC the program ends, and whoever has started it
// starts the next one on the same folder.
extern "C" VOID NTAPI HalReturnToFirmware(FIRMWARE_REENTRY)
{
	const LAUNCH_DATA_PAGE *page = *LaunchDataPage;

	launch_data_keep();
	kernel_log("the console restarts: %s%s", page != 0 && page->Header.szLaunchPath[0] != 0 ? "the next program is " : "into its own menu",
		page != 0 ? page->Header.szLaunchPath : "");
	program_ends(k_exit_restarts);
}

// A library cannot go on: ends the program.
extern "C" VOID NTAPI KeBugCheck(ULONG code) { stop_with("the program cannot go on (KeBugCheck)", code); }
