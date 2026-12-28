// The start of a title. Begin with mainCRTStartup, the entry of the executable, then mainXapiStartup, which runs as the first
// thread, and XapiInitProcess, which sets up heap and drives and may restart the console into the title's update.
// @flags /O1 /Oi
#include "xapi_heap.h"
#include "layout_checks.h"

typedef void (__cdecl *initializer)(void);

extern "C"
{
	void WINAPI _cinit(void);
	void WINAPI _rtinit(void);
	void __cdecl title_main_012190(int, char **, char **);   // the title's main function

	extern OBJECT_STRING g_drive_d;                           // "\\??\\D:", where the title was started from
	extern OBJECT_STRING g_cdrom_device;                      // "\\Device\\CdRom0"
	extern OBJECT_STRING g_data_partition;                    // "\\Device\\Harddisk0\\partition1\\"
	extern HAL_SHUTDOWN_REGISTRATION g_shutdown_registration;  // makes the kernel call XapiShutdownNotification
	extern HANDLE g_process_heap;                             // the heap behind LocalAlloc
	extern DWORD g_thread_storage_size;                       // bytes for the variables of a thread, with 4 for the pointer in front
	extern const s_tls_directory g_tls_directory;             // the first values of the variables that each thread has for itself
	extern initializer g_floating_point_initializer;          // optional start of the floating point library
	extern initializer g_runtime_initializers[];              // functions that run first at the start
	extern initializer g_runtime_initializers_end[];          // end of that table
	extern initializer g_c_initializers[];                    // functions that start parts of the C library
	extern initializer g_c_initializers_end[];                // end of that table
	extern initializer g_cpp_initializers[];                  // constructors of global objects
	extern initializer g_cpp_initializers_end[];              // end of that table
	extern qword g_original_code_selector;                    // before its limit was lowered; 0 if it was not
}

#define k_dashboard_blocks_wanted 16           // with drive 'T': the room that the title needs, probably in blocks of the memory display

// The variables of each thread. They stand in errors.cpp as well: the linker joins them.
__declspec(thread) DWORD thread_index_first;
__declspec(thread) DWORD thread_last_error;

// The title's first thread: starts the library, runs the initializers and calls the title's main function. If that returns, the
// console goes back to the dashboard.
// @retail 0x2d0a7a
DWORD WINAPI mainXapiStartup(void *)
{
	XapiApplyKernelPatches();
	XapiInitProcess();
	s_debug_monitor *monitor = current_processor()->monitor;
	s_debug_monitor::s_monitor_startup *startup = monitor != 0 ? monitor->startup : 0;
	if (startup != 0)
	{
		startup->tls_offset = (BYTE *)&thread_last_error - (BYTE *)current_thread()->Tcb.TlsData;
		startup->valid = 1;
	}
	_rtinit();
	_cinit();
	title_main_012190(0, 0, 0);
	XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_general, 0);
	return 0;
}

// The entry of the executable: works out how much memory each thread needs for its variables and starts the first thread.
// Without a thread the console restarts into the dashboard.
// @retail 0x2d0aee
void __cdecl mainCRTStartup(void)
{
	s_executable *executable = EXECUTABLE;
	DWORD size = executable->headers_size - (DWORD)executable->certificate + k_executable_base;   // what the headers have room for
	if (size < executable->certificate->size)
		executable->certificate->size = size;
	// the variables of a thread stand in front of its record: the index is negative, counted in pointers
	g_thread_storage_size = (g_tls_directory.data_end - g_tls_directory.data_start + g_tls_directory.zero_size + 15 & ~15) + 4;
	*g_tls_directory.index = (int)g_thread_storage_size / -4;
	HANDLE thread = CreateThread(0, 0, mainXapiStartup, 0, 0, 0);
	if (thread == 0)
		XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_general, 0);
	CloseHandle(thread);
}

// Calls the functions of a table. Entries 0 and -1 are left out.
__forceinline void run_initializers(initializer *entry, initializer *end)
{
	while (entry < end)
	{
		if (*entry != 0 && *entry != (initializer)-1)
			(*entry)();
		entry++;
	}
}

// Starts the C library and then runs the constructors of global objects.
// @retail 0x2d1cbd
void WINAPI _cinit(void)
{
	if (g_floating_point_initializer != 0)
		g_floating_point_initializer();
	run_initializers(g_c_initializers, g_c_initializers_end);
	run_initializers(g_cpp_initializers, g_cpp_initializers_end);
}

// Runs the initializers that must come before those of _cinit.
// @retail 0x2d1d15
void WINAPI _rtinit(void)
{
	run_initializers(g_runtime_initializers, g_runtime_initializers_end);
}

// ---- the kernel image

struct s_selector                            // how the processor wants the description of a segment
{
	WORD limit_low;                          // the limit is the last page or byte of the segment
	WORD base_low;
	DWORD base_middle : 8;
	DWORD type : 5;                          // k_code_selector
	DWORD privilege : 2;
	DWORD present : 1;
	DWORD limit_high : 4;
	DWORD system : 1;
	DWORD reserved : 1;
	DWORD wide : 1;                          // 32 bits
	DWORD pages : 1;                         // the limit counts pages
	DWORD base_high : 8;
};
CHECK_SIZE(s_selector, 0x8);

#define k_code_selector 0x1b                   // code that may be read, and has been used

struct s_image_header                        // of a Windows program (PE), as the kernel is one
{
	DWORD magic;
	WORD machine, section_count;
	BYTE unknown_08[0xc];
	WORD optional_size, flags;               // 0x14
	BYTE optional[1];                        // 0x18; the sections follow behind it
};
CHECK_SIZE(s_image_header, 0x1c);

struct s_image_section                       // 0x28 bytes
{
	DWORD name[2];
	DWORD size, address;                     // 0x8
	BYTE unknown_10[0x18];
};
CHECK_SIZE(s_image_section, 0x28);

#define k_kernel_image 0x80010000              // where the kernel stands in memory
#define k_image_header_at 0x3c                 // offset of a number that says where its s_image_header is
#define k_patch_from 0x20c5048d                // lea eax, [eax * 8 + 0x20]
#define k_patch_to 0x28c5048d                  // lea eax, [eax * 8 + 0x28]
#define k_init_name 0x54494e49                 // 'INIT'

extern "C" qword WINAPI XapiChangeCodeSelectorLimit(s_selector selector);   // code_selector.asm; returns the old one

// Lowers the limit of the kernel's code selector to where its start-up code began, so that nothing behind it can be executed;
// that code is the last section of the image and is not needed any more. As the limit is the last page that counts, the first page of
// that section can still be executed.
// @retail 0x2d1e10
void WINAPI XapiRestrictCodeSelectorLimit(void)
{
	s_image_header *header = (s_image_header *)(k_kernel_image + *(DWORD *)(k_kernel_image + k_image_header_at));
	s_image_section *section = (s_image_section *)(header->optional + header->optional_size) + (header->section_count - 1);
	if (section->name[0] == k_init_name)      // the kernel's start-up code
	{
		s_selector selector;
		DWORD limit = (k_kernel_image + section->address) >> PAGE_SHIFT;
		selector.base_low = 0;
		selector.base_middle = 0;
		selector.type = k_code_selector;
		selector.privilege = 0;
		selector.present = 1;
		selector.limit_high = (WORD)(limit >> 16);
		selector.system = 0;
		selector.reserved = 0;
		selector.wide = 1;
		selector.pages = 1;
		selector.base_high = 0;
		selector.limit_low = (WORD)limit;
		g_original_code_selector = XapiChangeCodeSelectorLimit(selector);
	}
}

// Changes a number in one instruction of four known versions of the kernel from 0x20 to 0x28; what it mends is not known. Then
// lowers the limit of the code selector, unless a debug monitor runs.
// @retail 0x2d1e74
void WINAPI XapiApplyKernelPatches(void)
{
	BOOLEAN retail = (XboxHardwareInfo.Flags & XBOX_HW_FLAG_DEVKIT_KERNEL) == 0;
	DWORD address;
	switch (XboxKrnlVersion.Build)
	{
	case 4817:
	case 4818:
		address = retail ? 0x800299a0 : 0x8003838f;
		break;
	case 4039:
		address = retail ? 0x8002ab98 : 0x800398cd;
		break;
	case 4034:
		address = retail ? 0x8002ab88 : 0;
		break;
	case 3944:
		address = retail ? 0x8002abba : 0x80039749;
		break;
	default:
		address = 0;
		break;
	}
	DWORD *code = (DWORD *)address;
	if (code != 0 && *code == k_patch_from)
	{
		ULONG protect = MmQueryAddressProtect(code);
		MmSetAddressProtect(code, sizeof(*code), PAGE_READWRITE);
		__asm cli
		*code = k_patch_to;
		__asm sti
		MmSetAddressProtect(code, sizeof(*code), protect);
	}
	if (current_processor()->monitor == 0)
		XapiRestrictCodeSelectorLimit();
}

// ---- heap and drives

// Connects the drives and checks the rating. FALSE if the title cannot run: the dashboard then gets the reason and its two
// parameters. A function of its own only for the compiler.
__forceinline BOOL prepare_drives(DWORD *reason, DWORD *parameter_1, DWORD *parameter_2)
{
	NTSTATUS status;
	DWORD rating;
	BOOL ready = TRUE;

	if (g_process_heap == 0)
	{
		*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		*parameter_1 = k_dashboard_error_general;
		return FALSE;
	}
	if (!(EXECUTABLE->flags & k_executable_no_disk) && !NT_SUCCESS(XapiFormatFATVolume(&g_data_partition)))
	{
		*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		*parameter_1 = k_dashboard_error_disk;
		ready = FALSE;
		goto done;
	}
	if (!(XboxHardwareInfo.Flags & XBOX_HW_FLAG_ARCADE))
	{
		status = IoCreateSymbolicLink(&g_drive_d, &g_cdrom_device);
		if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_COLLISION)
		{
			*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
			*parameter_1 = k_dashboard_error_general;
			return FALSE;
		}
	}
	if (!(EXECUTABLE->flags & (k_executable_no_disk | k_executable_no_title_drives)))
	{
		const WCHAR *title = EXECUTABLE->certificate->title_name;
		status = XapiSetupPerTitleDriveLetters(EXECUTABLE->certificate->title_id, title);
		if (!NT_SUCCESS(status))
		{
			if (status == STATUS_DISK_FULL)
			{
				*reason = LDT_LAUNCH_DASHBOARD_REASON_SAVEDATA;
				*parameter_1 = 'T';
				*parameter_2 = k_dashboard_blocks_wanted;
			}
			else
			{
				*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
				*parameter_1 = k_dashboard_error_disk;
			}
			return FALSE;
		}
	}
	if (!(EXECUTABLE->flags & k_executable_no_disk) && (EXECUTABLE->flags & k_executable_utility_drive))
	{
		if (!XMountUtilityDrive(EXECUTABLE->flags & k_executable_format_utility_drive))
			XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_disk, 0);
	}
	rating = EXECUTABLE->certificate->rating;
	if (rating < XGetParentalControlSetting())
	{
		*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		*parameter_1 = k_dashboard_error_rating;
		*parameter_2 = rating;
		return FALSE;
	}
done:
	return ready;
}

// Starts the library: the process heap, the drives, and a restart into the title's update if there is one. If the title cannot
// run here, the console restarts into the dashboard with the reason.
// @retail 0x2d1b4e
void WINAPI XapiInitProcess(void)
{
	s_heap_parameters parameters;
	DWORD reason, parameter_1;
	DWORD parameter_2 = 0;
	PLAUNCH_DATA_PAGE page = 0;

	HalRegisterShutdownNotification(&g_shutdown_registration, TRUE);
	XapiInitAutoPowerDown();
	memset(&parameters, 0, sizeof(parameters));
	parameters.length = sizeof(parameters);
	g_process_heap = RtlCreateHeap(HEAP_GROWABLE, 0, EXECUTABLE->heap_reserve, EXECUTABLE->heap_commit, 0, &parameters);
	if (prepare_drives(&reason, &parameter_1, &parameter_2))
	{
		if (LaunchDataPage != 0 && *LaunchDataPage != 0)
		{
			page = *LaunchDataPage;
			s_saved_d_drive *saved = (s_saved_d_drive *)page->Pad;
			if (saved->valid & 1)                                  // the type of the first launch counts, not that of the update
				page->Header.dwLaunchDataType = saved->type;
		}
		XapipUpdateRebootIfNecessary();
		if (page != 0 && page->Header.dwLaunchDataType == LDT_NONE)
		{
			*LaunchDataPage = 0;
			MmFreeContiguousMemory(page);
		}
	}
	else
		XapiBootToDash(reason, parameter_1, parameter_2);
}
