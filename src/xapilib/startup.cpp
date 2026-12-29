// The start of a title, and what the library changes in the running kernel. Begin with mainCRTStartup, the entry of the
// executable, then mainXapiStartup, which runs as the first thread, and XapiInitProcess, which makes the heap, connects the
// drives and may restart the console into the title's update. In the middle stand XapiApplyKernelPatches and
// XapiRestrictCodeSelectorLimit, which change the kernel.
// @flags /O1 /Oi
#include "xapi_heap.h"
#include "layout_checks.h"

typedef void (__cdecl *initializer)(void);

extern "C"
{
	void WINAPI _cinit(void);
	void WINAPI _rtinit(void);
	void __cdecl title_main_012190(int, char **, char **);   // the title's main function

	extern OBJECT_STRING g_cdrom_device;                      // "\\Device\\CdRom0": the disc drive
	extern OBJECT_STRING g_data_partition;                    // "\\Device\\Harddisk0\\partition1\\": the data of all titles
	extern HAL_SHUTDOWN_REGISTRATION g_shutdown_registration;  // makes the kernel call XapiShutdownNotification
	extern HANDLE g_process_heap;                             // the heap behind LocalAlloc, which start-up makes
	extern DWORD g_thread_storage_size;                       // bytes for the variables of a thread, with 4 for the pointer in front
	extern const s_tls_directory g_tls_directory;             // the first values of the variables that each thread has for itself
	extern initializer g_floating_point_initializer;          // optional start of the floating point library
	extern initializer g_runtime_initializers[];              // functions that _rtinit calls, first of all
	extern initializer g_runtime_initializers_end[];          // the end of g_runtime_initializers
	extern initializer g_c_initializers[];                    // functions that start parts of the C library, which _cinit calls
	extern initializer g_c_initializers_end[];                // the end of g_c_initializers
	extern initializer g_cpp_initializers[];                  // constructors of global objects, which _cinit calls
	extern initializer g_cpp_initializers_end[];              // the end of g_cpp_initializers
	extern qword g_original_code_descriptor;                  // that of the kernel's code segment before its limit was lowered; 0 if it was not
}

// The second parameter with LDT_LAUNCH_DASHBOARD_REASON_SAVEDATA: how much room the title needs on the drive. The unit does not show.
#define k_dashboard_room_wanted 16

// The variables of each thread. They stand in errors.cpp as well: the linker joins them.
__declspec(thread) DWORD thread_unknown_0;     // not used in this library; it only keeps thread_last_error at its place
__declspec(thread) DWORD thread_last_error;

// Starts the library, runs the initializers and calls the title's main function. This is the title's first thread. If the main
// function returns, the console restarts into the dashboard, which reports an error.
// @retail 0x2d0a7a
DWORD WINAPI mainXapiStartup(void *)
{
	XapiApplyKernelPatches();
	XapiInitProcess();
	s_debug_monitor *monitor = current_processor()->monitor;
	s_debug_monitor::s_monitor_startup *startup = monitor != 0 ? monitor->startup : 0;
	if (startup != 0)
	{
		// tell the debug monitor where each thread keeps its last error
		startup->tls_offset = (BYTE *)&thread_last_error - (BYTE *)current_thread()->Tcb.TlsData;
		startup->valid = 1;
	}
	_rtinit();
	_cinit();
	title_main_012190(0, 0, 0);
	XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_general, 0);
	return 0;
}

// Works out how much memory each thread needs for its variables and starts the first thread. This is the entry of the executable.
// If the thread cannot be started, the console restarts into the dashboard.
// @retail 0x2d0aee
void __cdecl mainCRTStartup(void)
{
	// the certificate must not claim more bytes than the headers still have behind its beginning
	s_executable *executable = EXECUTABLE;
	DWORD size = executable->headers_size - (DWORD)executable->certificate + k_executable_base;
	if (size < executable->certificate->size)
		executable->certificate->size = size;
	// Compiled code finds a thread's variables by a pointer, which it reads at the address in fs:[4] + index * 4. The thread's storage ends
	// at the address in fs:[4] and begins with this pointer, so the index is negative. The 4 bytes more are for the pointer.
	g_thread_storage_size = (g_tls_directory.data_end - g_tls_directory.data_start + g_tls_directory.zero_size + 15 & ~15) + 4;
	*g_tls_directory.index = (int)g_thread_storage_size / -4;
	HANDLE thread = CreateThread(0, 0, mainXapiStartup, 0, 0, 0);
	if (thread == 0)
		XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_general, 0);
	CloseHandle(thread);
}

// Calls the functions of a table, from `entry` up to `end`, except entries that are 0 or -1.
__forceinline void run_initializers(initializer *entry, initializer *end)
{
	while (entry < end)
	{
		if (*entry != 0 && *entry != (initializer)-1)
			(*entry)();
		entry++;
	}
}

// Starts the C library and then runs the constructors of the global objects.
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

struct s_segment_descriptor                  // a segment of memory as the processor wants it described
{
	WORD limit_low;                          // the limit is the last page or byte of the segment
	WORD base_low;
	DWORD base_middle : 8;
	DWORD type : 5;                          // k_code_segment
	DWORD privilege : 2;
	DWORD present : 1;
	DWORD limit_high : 4;
	DWORD system : 1;                        // free for the system
	DWORD reserved : 1;
	DWORD wide : 1;                          // 32 bits
	DWORD pages : 1;                         // the limit counts pages
	DWORD base_high : 8;
};
CHECK_SIZE(s_segment_descriptor, 0x8);

#define k_code_segment 0x1b                    // code that may also be read and that the processor has used already

struct s_image_header                        // of a Windows program (PE), as the kernel is one
{
	DWORD magic;
	WORD machine, section_count;
	BYTE unknown_08[0xc];
	WORD optional_size, flags;               // 0x14: the bytes of `optional`
	BYTE optional[1];                        // 0x18; the sections follow behind it
};
CHECK_SIZE(s_image_header, 0x1c);

struct s_image_section                       // 0x28 bytes
{
	DWORD name[2];
	DWORD size, address;                     // 0x8: in memory; the address is counted from the beginning of the image
	BYTE unknown_10[0x18];
};
CHECK_SIZE(s_image_section, 0x28);

#define k_kernel_image 0x80010000              // where the kernel stands in memory
#define k_image_header_at 0x3c                 // offset of a number that says where its s_image_header is
#define k_patch_from 0x20c5048d                // lea eax, [eax * 8 + 0x20]
#define k_patch_to 0x28c5048d                  // lea eax, [eax * 8 + 0x28]
#define k_init_name 0x54494e49                 // 'INIT': the section with the kernel's start-up code

extern "C" qword WINAPI XapiChangeCodeSelectorLimit(s_segment_descriptor descriptor);   // code_selector.asm; returns the old one

// Lowers the limit of the kernel's code segment to where the kernel's start-up code begins, so that nothing behind it can be
// executed. That code is the last section of the kernel's image and is not needed any more. The limit is counted in pages and the
// last one still belongs to the segment, so the first page of that section can still be executed. Does nothing if the last
// section is another one. The old descriptor goes to g_original_code_descriptor.
// @retail 0x2d1e10
void WINAPI XapiRestrictCodeSelectorLimit(void)
{
	s_image_header *header = (s_image_header *)(k_kernel_image + *(DWORD *)(k_kernel_image + k_image_header_at));
	s_image_section *section = (s_image_section *)(header->optional + header->optional_size) + (header->section_count - 1);
	if (section->name[0] == k_init_name)
	{
		s_segment_descriptor descriptor;
		DWORD limit = (k_kernel_image + section->address) >> PAGE_SHIFT;
		descriptor.base_low = 0;
		descriptor.base_middle = 0;
		descriptor.type = k_code_segment;
		descriptor.privilege = 0;
		descriptor.present = 1;
		descriptor.limit_high = (WORD)(limit >> 16);
		descriptor.system = 0;
		descriptor.reserved = 0;
		descriptor.wide = 1;
		descriptor.pages = 1;
		descriptor.base_high = 0;
		descriptor.limit_low = (WORD)limit;
		g_original_code_descriptor = XapiChangeCodeSelectorLimit(descriptor);
	}
}

// Changes the number in one instruction of the kernel from 0x20 to 0x28, in five known builds and only if the instruction is the
// expected one. What this repairs does not show. Then lowers the limit of the kernel's code segment, unless a debug monitor runs.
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
	DWORD *code = (DWORD *)address;          // 0 for a kernel that is not known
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

// Connects the drives of the title and checks its rating. Returns FALSE if the title cannot run: `reason` and the two parameters are then
// what the dashboard shall be told. A function of its own only for the compiler.
__forceinline BOOL prepare_drives(DWORD *reason, DWORD *parameter_1, DWORD *parameter_2)
{
	NTSTATUS status;
	DWORD rating;
	BOOL ready = TRUE;

	if (g_process_heap == 0)                 // there was no memory for the heap
	{
		*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		*parameter_1 = k_dashboard_error_general;
		return FALSE;
	}
	// the partition with the data of all titles must be usable; XapiFormatFATVolume only checks it
	if (!(EXECUTABLE->flags & k_executable_no_disk) && !NT_SUCCESS(XapiFormatFATVolume(&g_data_partition)))
	{
		*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
		*parameter_1 = k_dashboard_error_disk;
		ready = FALSE;
		goto done;
	}
	// D: is the disc drive, unless the drive is connected already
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
	// T: and U: are the title's own folders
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
				*parameter_2 = k_dashboard_room_wanted;
			}
			else
			{
				*reason = LDT_LAUNCH_DASHBOARD_REASON_ERROR;
				*parameter_1 = k_dashboard_error_disk;
			}
			return FALSE;
		}
	}
	// Z: is for temporary files
	if (!(EXECUTABLE->flags & k_executable_no_disk) && (EXECUTABLE->flags & k_executable_utility_drive))
	{
		if (!XMountUtilityDrive(EXECUTABLE->flags & k_executable_format_utility_drive))
			XapiBootToDash(LDT_LAUNCH_DASHBOARD_REASON_ERROR, k_dashboard_error_disk, 0);
	}
	// a lower number is a rating for older players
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

// Starts the library: makes the process heap, connects the drives, and restarts the console into the title's update if there is
// one. If the title cannot run here, the console restarts into the dashboard, which is told the reason.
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
			// XapipUpdateSaveDDriveMappingToLaunchPage may have changed the type; its record has the real one
			if (saved->valid & 1)
				page->Header.dwLaunchDataType = saved->type;
		}
		XapipUpdateRebootIfNecessary();
		if (page != 0 && page->Header.dwLaunchDataType == LDT_NONE)      // the page has no data for the title
		{
			*LaunchDataPage = 0;
			MmFreeContiguousMemory(page);
		}
	}
	else
		XapiBootToDash(reason, parameter_1, parameter_2);
}
