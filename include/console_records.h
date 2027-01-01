// Records of the running program and of the kernel that several libraries read at fixed places: the header of the executable with its
// certificate, and the kernel's block for the processor with the debug monitor. At the end are the numbers with which the libraries start
// another program.
#pragma once
#include "xl.h"
#include "cipher_sizes.h"
#include "layout_checks.h"

// ---- the header of the running executable, always mapped at 0x10000

#define k_alternate_titles 16

struct s_certificate                         // 0x1ec bytes
{
	dword size;                              // in bytes
	dword time;                              // in seconds since 1970
	dword title_id;                          // 0x8
	word title_name[40];                     // 0xc
	dword alternate_title_ids[k_alternate_titles];   // 0x5c: other titles whose data this one may use; a 0 ends the list if it is not full
	dword allowed_media;                     // 0x9c: bits, for the kinds of disc and disk that the title may start from
	dword region;                            // 0xa0: the regions in which the title may run, as bits (the numbers of XGetGameRegion)
	dword rating;                            // 0xa4: the lower the number, the older the players that the title is for
	dword disk_number;                       // 0xa8
	dword version;                           // 0xac
	byte lan_key[k_key_size];                // 0xb0: all copies of the program have the same
	byte unknown_c0[0x1d4 - 0xc0];           // no library looks at it
	dword domain;                            // 0x1d4: four letters that name another set of servers; 0 for the public one
	byte unknown_1d8[0x1ec - 0x1d8];         // no library looks at it
};
CHECK_SIZE(s_certificate, 0x1ec);

struct s_tls_directory
{
	byte *data_start;                        // the first values of a thread's variables
	byte *data_end;                          // first byte past the initial values to copy
	dword *index;                            // start-up writes a negative index in pointer slots from the end of the thread's storage
	void **callbacks;
	dword zero_size;                         // 0x10: bytes that follow and are only cleared
	dword characteristics;
};
CHECK_SIZE(s_tls_directory, 0x18);

struct s_executable
{
	dword magic;
	byte signature[0x100];
	dword base;                              // 0x104
	dword headers_size;                      // 0x108: bytes of this header with everything that belongs to it, such as the certificate
	dword image_size;                        // 0x10c
	dword image_header_size;                 // 0x110
	dword time;                              // 0x114: in seconds since 1970
	s_certificate *certificate;              // 0x118
	dword section_count;                     // 0x11c
	struct _XBE_SECTION_HEADER *sections;    // 0x120
	dword flags;                             // 0x124: k_executable_ flags
	void *entry;                             // 0x128
	s_tls_directory *tls;                    // 0x12c
	dword stack_size;                        // 0x130: bytes, for each thread that does not ask for another size
	dword heap_reserve;                      // 0x134: bytes, for the process heap
	dword heap_commit;                       // 0x138: how much of these is committed at once
	byte unknown_13c[0x184 - 0x13c];         // no library looks at it
};
CHECK_SIZE(s_executable, 0x184);

#define k_executable_base 0x10000
#define EXECUTABLE ((s_executable *)k_executable_base)

#define k_executable_utility_drive 1           // the title wants drive Z: at its start
#define k_executable_format_utility_drive 2    // and formatted each time
#define k_executable_no_disk 8                 // the title does without the disk
#define k_executable_no_title_drives 0x10      // no drives T: and U:, and the dashboard with an error in place of an update of the title
#define k_executable_cluster_shift 30          // the upper two bits, 0 to 3: a cluster of a utility drive has 16, 32, 64 or 128 KB

// ---- the kernel's block for the processor. The segment register fs points to a record of the kernel that holds, among other things, the
// address of this block (0x20), the interrupt level (0x24) and the running thread (0x28)

struct s_debug_monitor                       // how the libraries talk to a debug monitor, which only development consoles have
{
	byte unknown_00[0x14];                             // no library looks at it
	int (__stdcall *notify)(dword code, void *data);   // 0x14: a k_monitor_ code
	byte unknown_18[8];                                // no library looks at it
	void *graphics_data;                     // 0x20: s_debug_data of src/d3d8/device.cpp, or 0
	struct s_monitor_startup { byte valid; dword tls_offset; } *startup;   // 0x24: where a thread's last error is, in bytes from its TlsData on
};
CHECK_SIZE(s_debug_monitor, 0x28);

#define k_monitor_restart 2                    // the console is about to restart
#define k_monitor_allocated 10                 // with an s_heap_notify
#define k_monitor_freed 11                     // the same
#define k_monitor_exception 12                 // an exception that no handler takes; TRUE if the monitor has dealt with it

struct s_processor
{
	struct _KTHREAD *thread;                 // the running one
	byte unknown_04[0x24c - 4];              // the kernel's own
	void *network_driver;                    // 0x24c: a driver that other code has installed, s_driver of xnet.h; the network library then uses it
	                                         // in place of its own. 0 if there is none
	s_debug_monitor *monitor;                // 0x250: 0 if there is none
};
CHECK_SIZE(s_processor, 0x254);

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }
// The interrupt level: from DISPATCH_LEVEL on the kernel does not change to another thread.
__forceinline byte current_irql() { __asm movzx eax, byte ptr fs:[0x24] }

// Tells a debug monitor, if there is one, that the console restarts.
__forceinline void tell_monitor_restart()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(k_monitor_restart, 0);
}

// ---- starting another program: src/xapilib/launch.cpp, and src/xonline/title_launch.cpp for the online library

#define k_short_path_size 360                  // bytes of the paths that launches and updates put together
// flags of XapipLaunchNewImageInternal, of a launch hook and of online_launch_image
#define k_launch_update_dashboard 1            // looks for a newer dashboard first
#define k_launch_drive_y 2                     // the path may be on drive Y:
#define k_dashboard_error_general 1            // first parameter for the dashboard with LDT_LAUNCH_DASHBOARD_REASON_ERROR
