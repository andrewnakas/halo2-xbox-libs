// The base library: what the title and its libraries call instead of Windows. Most functions have the names of Win32 and do what its
// public documentation says; the comments tell what is different here. A title starts in startup.cpp (mainCRTStartup), and most of the
// rest is a thin layer over the kernel: begin with CreateFileA and ReadFile in file_io.cpp for the usual form.
// This header has what all parts need: the executable's header, the processor's block, error numbers, the records of files, content and
// time, and the functions. The heap has its own header, xapi_heap.h.
//
// Words that all comments use:
//   the title         the game
//   the owner         whoever has set up the console: the settings that can be chosen in the dashboard are the owner's
//   a status          a result of the kernel (NTSTATUS), negative if something failed. XapiSetLastNTError turns it into an error code
//   an error code     a number of Win32, 0 if all is well
//   the last error    the error code that the thread has set last; GetLastError returns it
//   the dashboard     the console's own program, which runs when no title does
//   a debug monitor   a program that watches the title. On an ordinary console there is none
//   a path            begins with a drive letter (D:\name) and is looked up in the kernel's folder of these letters, ObDosDevicesDirectory().
//                     A path of the kernel begins with \Device or with \?? and needs no such folder
//   content           what was added to a title later. It has a signed file, whose head is an s_content_header
//   the title's update   newer programs of the title, in the folder T:\$U of the disk
//   a utility drive   a drive for temporary files (Z: and N:). It stands for a cache partition, one of a number that all titles share
//   a time            units of 100 ns since the year 1601, if nothing else is said
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#pragma warning(disable: 4035)   // inline functions that leave their result in eax

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	unsigned int __cdecl strlen(const char *);
	char *__cdecl strcpy(char *, const char *);
	char *__cdecl strncpy(char *, const char *, unsigned int);
	int __cdecl _strnicmp(const char *, const char *, unsigned int);
	int __cdecl sprintf(char *, const char *, ...);
	int __cdecl _snprintf(char *, unsigned int, const char *, ...);
	int __cdecl _snwprintf(WCHAR *, unsigned int, const WCHAR *, ...);
}

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

// ---- the header of the running executable, always mapped at 0x10000

#define k_alternate_titles 16

struct s_certificate                         // 0x1ec bytes
{
	DWORD size;                              // in bytes
	DWORD time;                              // in seconds since 1970
	DWORD title_id;                          // 0x8
	WCHAR title_name[40];                    // 0xc
	DWORD alternate_title_ids[k_alternate_titles];   // 0x5c: other titles whose data this one may use; a 0 ends the list if it is not full
	DWORD allowed_media;                     // 0x9c: bits, for the kinds of disc and disk that the title may start from
	DWORD region;                            // 0xa0: the regions in which the title may run, as bits (the numbers of XGetGameRegion)
	DWORD rating;                            // 0xa4: the lower the number, the older the players that the title is for
	DWORD disk_number;                       // 0xa8
	DWORD version;                           // 0xac
	BYTE keys[0x1ec - 0xb0];                 // not used in this library
};
CHECK_SIZE(s_certificate, 0x1ec);

struct s_tls_directory
{
	BYTE *data_start;                        // the first values of a thread's variables
	BYTE *data_end;
	DWORD *index;                            // where the start-up code notes how to find a thread's variables
	void **callbacks;
	DWORD zero_size;                         // 0x10: bytes that follow and are only cleared
	DWORD characteristics;
};
CHECK_SIZE(s_tls_directory, 0x18);

struct s_executable
{
	DWORD magic;
	BYTE signature[0x100];
	DWORD base;                              // 0x104
	DWORD headers_size;                      // 0x108: bytes of this header with everything that belongs to it, such as the certificate
	DWORD image_size;                        // 0x10c
	DWORD image_header_size;                 // 0x110
	DWORD time;                              // 0x114: in seconds since 1970
	s_certificate *certificate;              // 0x118
	DWORD section_count;                     // 0x11c
	XBE_SECTION_HEADER *sections;            // 0x120
	DWORD flags;                             // 0x124: k_executable_ flags
	void *entry;                             // 0x128
	s_tls_directory *tls;                    // 0x12c
	DWORD stack_size;                        // 0x130: bytes, for each thread that does not ask for another size
	DWORD heap_reserve;                      // 0x134: bytes, for the process heap
	DWORD heap_commit;                       // 0x138: how much of these is committed at once
	BYTE unknown_13c[0x184 - 0x13c];         // not used in this library
};
CHECK_SIZE(s_executable, 0x184);

#define k_executable_base 0x10000
#define EXECUTABLE ((s_executable *)k_executable_base)

#define k_executable_utility_drive 1           // the title wants drive Z: at its start
#define k_executable_format_utility_drive 2    // and formatted each time
#define k_executable_no_disk 8                 // the title does without the disk
#define k_executable_no_title_drives 0x10      // no drives T: and U:
#define k_executable_cluster_shift 30          // the upper two bits, 0 to 3: a cluster of a utility drive has 16, 32, 64 or 128 KB

#define k_dashboard_title_id 0xfffe0000

// ---- the kernel's block for the processor. The segment register fs points to a record of the kernel that holds, among other things, the
// address of this block (0x20), the interrupt level (0x24) and the running thread (0x28)

struct s_debug_monitor                       // how the library talks to a debug monitor
{
	BYTE unknown_00[0x14];
	int (__stdcall *notify)(DWORD code, void *data);   // 0x14: a k_monitor_ code
	BYTE unknown_18[0x24 - 0x18];
	struct s_monitor_startup { BOOLEAN valid; DWORD tls_offset; } *startup;   // 0x24: where a thread's last error is, in bytes from its TlsData on
};
CHECK_SIZE(s_debug_monitor, 0x28);

#define k_monitor_restart 2                    // the console is about to restart
#define k_monitor_allocated 10                 // with an s_heap_notify
#define k_monitor_freed 11                     // the same
#define k_monitor_exception 12                 // an exception that nobody handles; TRUE if the monitor has dealt with it

struct s_processor
{
	KTHREAD *thread;                         // the running one
	BYTE unknown_04[0x250 - 4];
	s_debug_monitor *monitor;                // 0x250: 0 if there is none
};
CHECK_SIZE(s_processor, 0x254);

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }
// The interrupt level: from DISPATCH_LEVEL on the kernel does not change to another thread
__forceinline KIRQL current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline ETHREAD *current_thread() { __asm mov eax, fs:[0x28] }

// ---- Win32

#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define WINAPI __stdcall
#define INFINITE 0xffffffff
#define WAIT_FAILED 0xffffffff
#define INVALID_SET_FILE_POINTER 0xffffffff
#define INVALID_FILE_SIZE 0xffffffff
#define k_any_address 0xffffffff               // for XPhysicalAlloc: the memory may be anywhere
#define CREATE_NEW 1                         // for CreateFileA: the file must be missing
#define CREATE_ALWAYS 2                      // makes it, or empties the one that is there
#define OPEN_EXISTING 3                      // it must be there
#define OPEN_ALWAYS 4                        // opens it, or makes it if it is missing
#define TRUNCATE_EXISTING 5                  // it must be there and is emptied
#define FILE_BEGIN 0                         // for SetFilePointer, where the distance starts: at the beginning of the file
#define FILE_CURRENT 1                       // at the present position
#define FILE_END 2                           // at the end
#define EXCEPTION_EXECUTE_HANDLER 1          // what a filter returns: this handler deals with the exception
#define EXCEPTION_CONTINUE_SEARCH 0          // another one may
#define EXCEPTION_CONTINUE_EXECUTION -1      // goes on where the exception happened
#define LMEM_ZEROINIT 0x40
#define k_path_size 260                        // characters of a path, with the 0 at the end
#define k_unicode_mark 0xfeff                  // stands in front of a text in UTF-16
#define PAGE_SHIFT 12

#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_INVALID_DATA 13
#define ERROR_NO_MORE_FILES 18
#define ERROR_NOT_SUPPORTED 50
#define ERROR_FILE_EXISTS 80
#define ERROR_CANNOT_MAKE 82
#define ERROR_INVALID_PARAMETER 87
#define ERROR_DISK_FULL 112
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_NEGATIVE_SEEK 131
#define ERROR_ALREADY_EXISTS 183
#define ERROR_IO_INCOMPLETE 996
#define ERROR_NOT_FOUND 1168
#define ERROR_NO_MATCH 1169

// statuses that the kernel's public header leaves out
#define STATUS_NO_SUCH_FILE ((DWORD)0xc000000f)
#define STATUS_DISK_FULL ((DWORD)0xc000007f)
#define STATUS_INTERNAL_DB_CORRUPTION ((DWORD)0xc00000e4)
#define STATUS_NOT_A_DIRECTORY ((DWORD)0xc0000103)
#define STATUS_UNRECOGNIZED_VOLUME ((DWORD)0xc000014f)

// flags of CreateFileA
#define FILE_FLAG_WRITE_THROUGH 0x80000000
#define FILE_FLAG_OVERLAPPED 0x40000000
#define FILE_FLAG_NO_BUFFERING 0x20000000
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_SEQUENTIAL_SCAN 0x8000000
#define FILE_FLAG_DELETE_ON_CLOSE 0x4000000
#define FILE_FLAG_BACKUP_SEMANTICS 0x2000000

// how the kernel is asked to open a file or folder: who else may use it (k_share_), what is wanted (k_read_), and the options (k_open_)
#define k_share_read_write (FILE_SHARE_READ | FILE_SHARE_WRITE)
#define k_share_all (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)
#define k_read_directory (SYNCHRONIZE | FILE_LIST_DIRECTORY)
#define k_open_directory (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_BACKUP_INTENT)
#define k_open_for_sizes (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_FREE_SPACE_QUERY)
#define k_open_new_file (FILE_SYNCHRONOUS_IO_NONALERT | FILE_WRITE_THROUGH)

// bits of the setting XC_MISC, besides XC_MISC_FLAG_DISABLE_DST
#define k_misc_power_down 1                    // the console switches itself off
#define k_misc_no_auto_logon 4

// attributes of XMemAllocDefault and of the title's allocator: how memory shall be, in one double word
#define k_attribute_physical 0x80000000        // contiguous in physical memory too; without this bit it comes from the process heap
#define k_attribute_zero 0x40000000            // cleared
#define k_attribute_protection_shift 28        // two bits: the index in g_physical_protections
#define k_attribute_protection_mask 3
#define k_attribute_alignment_shift 24         // four bits: the power of 2 to which physical memory is aligned; 0 stands for a page
#define k_attribute_alignment_mask 0xf
#define k_alignment_page 12
#define k_alignment_low_memory 1               // not an alignment: a page in the first 16 megabytes
#define k_low_memory_last 0xffffff             // the last byte of these
// Of all memory that this library takes from the title: from the process heap, not cleared. The third byte, 0x83, says who asks: the title's
// allocator may treat the libraries differently.
#define k_memory_attributes 0x24830000

typedef struct _OVERLAPPED
{
	ULONG_PTR Internal, InternalHigh;
	DWORD Offset, OffsetHigh;
	HANDLE hEvent;
} OVERLAPPED;
CHECK_SIZE(OVERLAPPED, 0x14);

typedef DWORD (WINAPI *thread_start)(void *);

// ---- starting another title. The kernel's public header has the launch data page and the LDT_ numbers

#define k_launch_update_dashboard 1            // flags of XapipLaunchNewImageInternal and of a launch hook: a hook may update the dashboard first
#define k_launch_drive_y 2                     // the path may be on drive Y:

#define k_ldt_for_any_title 3                  // a type of launch data: whatever title comes next may take them, as with LDT_FROM_DASHBOARD
#define k_launch_path_size sizeof((*LaunchDataPage)->Header.szLaunchPath)   // 520 bytes
#define k_short_path_size 360                  // bytes of the paths that launches and updates put together
#define k_disc_drive "\\Device\\Cdrom0"

#define k_dashboard_error_general 1            // first parameter of XapiBootToDash with LDT_LAUNCH_DASHBOARD_REASON_ERROR
#define k_dashboard_error_disk 2               // the disk cannot be used
#define k_dashboard_error_rating 4             // the owner does not allow this rating, which is the second parameter

struct s_saved_d_drive                       // stands behind the header of the launch data, where the page has room (Pad)
{
	WORD valid;                              // 1 if the record is there
	WORD length;                             // bytes of the first of the two texts, with its 0
	DWORD type;                              // of the launch data
	char text[1];                            // 0x8: the target of drive D:, then the path of the program
};
CHECK_SIZE(s_saved_d_drive, 0xc);

// Tells a debug monitor that the console restarts.
__forceinline void tell_monitor_restart()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(k_monitor_restart, 0);
}

// ---- the signed file of content (ContentMeta.xbx). The title's update has one as well
// A digest is the SHA-1 checksum of some data; a signature is a digest made with a key, so that only who has the key can make it.

#define k_digest_size 20                       // of SHA-1
#define k_key_size XBOX_KEY_LENGTH             // 16

struct s_content_section
{
	DWORD offset, size;                      // in the file, in bytes
	BYTE digest[k_digest_size];
};
CHECK_SIZE(s_content_section, 0x1c);

#define k_content_file_magic 0x46534358        // 'XCSF'
#define k_content_usable 1                     // whoever loads or lists content wants this flag; XInstallContentSignaturesEx sets or clears it
#define k_content_has_options 0x80000000

struct s_content_header                      // 0x88 bytes
{
	BYTE signature[k_digest_size];             // of all that follows, up to header_size
	DWORD magic;                             // 0x14: k_content_file_magic
	DWORD header_size;                       // 0x18: in the file; it may be shorter or longer than this record
	DWORD content_type;                      // 0x1c
	DWORD flags;                             // 0x20: k_content_ flags
	DWORD title_id;                          // 0x24
	DWORD offering_low, offering_high;       // 0x28: the number under which it is offered
	DWORD kind_bits;                         // 0x30: XFindFirstContent can look for some of them only
	s_content_section description;           // 0x34: of content a text with its name in several languages; of an update the versions it is for
	s_content_section files;                 // 0x50: the signatures of its files
	s_content_section options;               // 0x6c
};
CHECK_SIZE(s_content_header, 0x88);

struct s_content_options                     // 0x70 bytes
{
	WORD size;                               // of this record: 0x70
	WORD version;                            // 1
	BYTE unknown_04[0x6c];
};
CHECK_SIZE(s_content_options, 0x70);

struct s_loaded_content                      // the block that holds the signatures of a piece of content
{
	DWORD magic;                             // 0x0: k_loaded_content_magic
	BYTE *field_4;                           // both point to the place in `files` that its third number names; nothing here uses them
	BYTE *field_8;
	DWORD *files;                            // 0xc: files_data
	s_content_options *options;              // 0x10: options_data
	BYTE digest[k_digest_size];                // 0x14: of the file's head from the title id on, and the first 12 bytes of the options
	s_content_options options_data;          // 0x28
	BYTE files_data[1];                      // 0x98
};
CHECK_SIZE(s_loaded_content, 0x9c);

#define k_loaded_content_magic 0x66736378      // 'xcsf'

typedef BYTE sha_context[0x74];                // the state of a SHA-1 digest between two pieces of data

struct s_thread_notify                       // whoever wants to know when a thread begins or ends brings this record
{
	LIST_ENTRY entry;
	void (WINAPI *routine)(BOOL create);
};
CHECK_SIZE(s_thread_notify, 0xc);

extern "C"
{
	int WINAPI XLaunchNewImageA(const char *path, void *data);
	NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data);
	DWORD WINAPI XGetLaunchInfo(DWORD *type, void *data);
	DWORD WINAPI XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, DWORD type, DWORD title_id, void *data);
	void *WINAPI XMemAllocDefault(SIZE_T size, DWORD attributes);
	void WINAPI XMemFreeDefault(void *memory, DWORD attributes);
	BOOL WINAPI BuildUpdateFilePath(const char *name, char *path, DWORD *size);
	HRESULT WINAPI XapipUpdateMountDashPartition(void);
	HRESULT WINAPI XoUpdateLoadXBEInfo(const char *path, s_certificate *certificate);
	void WINAPI XoRebootToUpdaterWhilePreservingDDrive(const char *path, DWORD type, void *data);
	BOOL WINAPI XoUpdateGetSavedDataFromLaunchPage(char **d_drive, DWORD *type, void *data);
	void WINAPI XapipUpdateGetCurrentDDriveMapping(char *d_drive, DWORD size);
	void WINAPI XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path);
	HRESULT WINAPI XapipUpdateDetectAndVerify(const char *name, DWORD title_id, DWORD version, DWORD);
	void WINAPI XapipUpdateDashIfNecessary(void *data);
	DWORD WINAPI XapipLaunchNewImageInternal(const char *path, void *data, DWORD flags, DWORD type);
	int WINAPI XapipUpdateRebootIfNecessary(void);
	char *WINAPI lstrcpynA(char *to, const char *from, int size);
	int WINAPI lstrlenA(const char *text);

	HANDLE WINAPI HeapCreate(DWORD options, SIZE_T initial, SIZE_T maximum);
	BOOL WINAPI HeapDestroy(HANDLE heap);
	BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, void *memory);
	void *WINAPI LocalAlloc(UINT flags, SIZE_T size);
	void *WINAPI LocalFree(void *memory);
	void *WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect);
	void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect);
	void WINAPI XPhysicalProtect(void *address, SIZE_T size, DWORD protect);
	void WINAPI physical_memory_free(void *memory);

	NTSTATUS WINAPI XapiValidateDiskPartitionEx(OBJECT_STRING *name, ULONG cluster_size);
	NTSTATUS WINAPI XapiFormatFATVolume(OBJECT_STRING *name);
	NTSTATUS WINAPI XapiCopySectionToFile(HANDLE section, char *path, DWORD size, const char *name);
	NTSTATUS WINAPI XapiMapLetterToDirectory(OBJECT_STRING *letter, OBJECT_STRING *directory, const char *name, BOOL create, const WCHAR *title,
		BOOL touch);
	NTSTATUS WINAPI XapiSetupPerTitleDriveLetters(DWORD title_id, const WCHAR *title);
	void WINAPI XapiBootToDash(DWORD reason, DWORD parameter_1, DWORD parameter_2);
	void WINAPI XapiInitProcess(void);
	void WINAPI XapiInitAutoPowerDown(void);
	void WINAPI XapiApplyKernelPatches(void);
	void WINAPI XapiRestrictCodeSelectorLimit(void);
	DWORD WINAPI XGetParentalControlSetting(void);
	BOOL WINAPI XMountUtilityDrive(BOOL format);
	HANDLE WINAPI XGetSectionHandleA(const char *name);
	void *WINAPI XLoadSectionByHandle(HANDLE section);
	BOOL WINAPI XFreeSectionByHandle(HANDLE section);
	DWORD WINAPI XGetSectionSize(HANDLE section);

	DWORD WINAPI GetLastError(void);
	void WINAPI SetLastError(DWORD error);
	DWORD WINAPI XapiSetLastNTError(NTSTATUS status);
	BOOL WINAPI GetOverlappedResult(HANDLE file, OVERLAPPED *overlapped, DWORD *transferred, BOOL wait);
	DWORD WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds);
	BOOL WINAPI CloseHandle(HANDLE object);
	BOOL WINAPI DuplicateHandle(HANDLE, HANDLE source, HANDLE, HANDLE *target, DWORD access, BOOL inherit, DWORD options);
	void WINAPI XapiCallThreadNotifyRoutines(BOOL create);
	BOOL WINAPI SetThreadPriority(HANDLE thread, int priority);
	DWORD WINAPI ResumeThread(HANDLE thread);
	void WINAPI RaiseException(DWORD code, DWORD flags, DWORD count, const ULONG_PTR *arguments);
	BOOL WINAPI SwitchToThread(void);
	typedef LONG (WINAPI *exception_filter)(void *pointers);
	exception_filter WINAPI SetUnhandledExceptionFilter(exception_filter filter);
	LONG WINAPI UnhandledExceptionFilter(void *pointers);
	void WINAPI XRegisterThreadNotifyRoutine(s_thread_notify *notify, BOOL add);
	void WINAPI XapiThreadStartup(thread_start start, void *parameter);
	HANDLE WINAPI CreateThread(void *security, DWORD stack_size, thread_start start, void *parameter, DWORD flags, DWORD *id);
	DWORD WINAPI GetCurrentThreadId(void);

	BOOL WINAPI ReadFile(HANDLE file, void *buffer, DWORD size, DWORD *read, OVERLAPPED *overlapped);
	BOOL WINAPI WriteFile(HANDLE file, const void *buffer, DWORD size, DWORD *written, OVERLAPPED *overlapped);
	BOOL WINAPI SetEndOfFile(HANDLE file);
	DWORD WINAPI SetFilePointer(HANDLE file, LONG distance, LONG *distance_high, DWORD method);
	BOOL WINAPI SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER *position, DWORD method);
	BOOL WINAPI GetFileTime(HANDLE file, LARGE_INTEGER *creation, LARGE_INTEGER *access, LARGE_INTEGER *write);
	BOOL WINAPI FlushFileBuffers(HANDLE file);
	BOOL WINAPI GetFileSizeEx(HANDLE file, LARGE_INTEGER *size);
	DWORD WINAPI GetFileSize(HANDLE file, DWORD *size_high);
	HANDLE WINAPI CreateFileA(const char *path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE model);
	BOOL WINAPI DeleteFileA(const char *path);
	NTSTATUS WINAPI XapiNukeDirectory(const char *path, HANDLE root);

	s_loaded_content *WINAPI XLoadContentSignaturesWithFileName(DWORD title_id, const char *path);
	void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path);
	void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key);
	BOOL WINAPI XapiComputeContentHeaderSignature(HANDLE file, DWORD title_id, s_content_header *header, BYTE *digest);
	BOOL WINAPI XapiLoadContentMetadataHeader(HANDLE file, DWORD title_id, BOOL verify, s_content_header *header);
	void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, BYTE *context);
	void WINAPI XShaHmacComputeFinal(BYTE *context, const BYTE *key, DWORD key_size, BYTE *digest);
	void WINAPI sha_hmac_update(BYTE *context, const void *data, DWORD size);
	void WINAPI XcSHAFinal_2d6f84(BYTE *context, BYTE *digest);
	void WINAPI XcSHAUpdate_2d6f8a(BYTE *context, const void *data, DWORD size);
	void WINAPI XcSHAInit_2d6f90(BYTE *context);
	void WINAPI XcHMAC_2d6f96(const void *key, DWORD key_size, const void *data, DWORD size, const void *data_2, DWORD size_2, BYTE *digest);
}

// ---- what several files would else write out

// Turns a status of the kernel into the result of a Win32 function: TRUE for a success, else FALSE with the last error set.
__forceinline BOOL win32_result(NTSTATUS status)
{
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

extern "C" OBJECT_STRING g_drive_d;            // "\\??\\D:", where the title was started from

// Copies the target of drive D: to `d_drive`, which has room for `size` bytes, or the name of the disc drive if the target cannot be read.
__forceinline void copy_d_drive_target(char *d_drive, DWORD size)
{
	char target[k_launch_path_size];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	HANDLE handle;
	NTSTATUS status;

	d_drive[0] = 0;
	InitializeObjectAttributes(&attributes, &g_drive_d, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (NT_SUCCESS(status))
	{
		link.Length = 0;
		link.MaximumLength = sizeof(target);
		link.Buffer = target;
		status = NtQuerySymbolicLinkObject(handle, &link, 0);
		NtClose(handle);
	}
	if (NT_SUCCESS(status))
		lstrcpynA(d_drive, target, size < link.Length + 1 ? size : link.Length + 1);
	else
		lstrcpynA(d_drive, k_disc_drive, size);
}

// ---- signatures of saved games and content

struct s_signature_context                   // 0x7c bytes
{
	DWORD flags;                             // a k_signature_ number
	const BYTE *key;                         // 0x4: k_key_size bytes; 0 for content
	sha_context sha;                         // 0x8
};
CHECK_SIZE(s_signature_context, 0x7c);

#define k_signature_roamable 0                 // of a saved game; good on any console
#define k_signature_local 1                    // of a saved game; good on this console only
#define k_signature_content 2                  // a digest without a key
#define k_signature_content_4 4                // the same; what the difference is does not show
#define k_signature_online 8                   // the online library makes it (g_online_signature_begin_call and the two others)

// ---- the utility drives. A table in sector 4 of the disk says which title has which cache partition. The title that mounted one last
// stands first; entries that are only temporary stand at the end

struct s_cache_partition
{
	DWORD title_id;
	DWORD partition;                         // counted from 0; the first is partition 3 of the disk
	DWORD valid;                             // 0 if another title may take the partition
};
CHECK_SIZE(s_cache_partition, 0xc);

#define k_cache_table_magic 0x97315286
#define k_cache_table_end 0xaa550000
#define k_cache_table_version 2
#define k_cache_table_offset 0x800             // on the disk, in bytes
#define k_sector_size 512
#define k_cache_partitions 41
#define k_first_cache_partition 3              // its number on the disk

struct s_cache_table                         // 0x200 bytes
{
	DWORD magic;
	DWORD version;                           // k_cache_table_version
	s_cache_partition entries[k_cache_partitions];   // 0x8, one for each partition
	DWORD unknown_1f4;
	DWORD end;                               // 0x1f8
	DWORD unknown_1fc;
};
CHECK_SIZE(s_cache_table, 0x200);

struct s_file_time { DWORD low, high; };     // a time as two halves, 4-byte aligned
CHECK_SIZE(s_file_time, 0x8);

struct s_file_attribute_data                 // 0x24 bytes
{
	DWORD attributes;
	s_file_time creation, access, write;     // 0x4
	DWORD size_high, size_low;               // 0x1c
};
CHECK_SIZE(s_file_attribute_data, 0x24);

extern "C"
{
	NTSTATUS WINAPI XapiSelectCachePartition(BOOL temporary, DWORD *partition, BOOL *format);
	BOOL WINAPI XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size);
	DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	NTSTATUS WINAPI XapiNukeDirectoryFromHandle(HANDLE directory, FILE_DIRECTORY_INFORMATION *buffer);
	NTSTATUS WINAPI ExQueryNonVolatileSetting_2d6f9c(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	// the title's allocator, from which its libraries take their memory. Returns 0 if there is none; the attributes are k_memory_attributes here
	void *WINAPI title_allocate_012280(SIZE_T size, DWORD attributes);
	void WINAPI title_free_0122c0(void *memory, DWORD attributes);
	BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free);
	CCHAR __fastcall lowest_bit_number(DWORD bits);
}

// ---- finding files, content and saved games

// the first field of what a handle for XFindClose points to
#define k_find_content 0x434f4e54              // 'CONT': an s_find_content
#define k_find_save 0x53425645                 // 'SBVE': an s_find_save
#define k_find_nick 0x4e49434b                 // 'NICK': only memory, without a handle of the kernel; nothing in this library makes one
#define k_find_other 0xbe4bea00                // an s_find_other; nothing in this library makes one either

#define k_name_key L"Name"                     // the files with names are texts with lines "Name=value"
#define k_line_end L"\r\n"

struct s_system_time
{
	WORD year, month, day_of_week, day, hour, minute, second, milliseconds;
};
CHECK_SIZE(s_system_time, 0x10);

struct s_time_zone                           // 0xac bytes
{
	LONG bias;                               // minutes: what must be taken from the world's time to get the local time
	WCHAR standard_name[32];                 // 0x4
	s_system_time standard_date;             // 0x44: when winter time begins, see RtlpCutoverTimeToSystemTime
	LONG standard_bias;                      // 0x54: is added to `bias` in winter
	WCHAR daylight_name[32];                 // 0x58
	s_system_time daylight_date;             // 0x98: when summer time begins
	LONG daylight_bias;                      // 0xa8: is added to `bias` in summer
};
CHECK_SIZE(s_time_zone, 0xac);

struct s_find_data                           // 0x140 bytes
{
	DWORD attributes;
	s_file_time creation, access, write;     // 0x4
	DWORD size_high, size_low;               // 0x1c
	DWORD reserved[2];
	char name[k_path_size];                    // 0x2c
	char short_name[14];                     // 0x130
};
CHECK_SIZE(s_find_data, 0x140);

#define k_display_name_size 128                // characters, with the 0 at the end

struct s_find_content_data
{
	s_find_data file;
	DWORD offering_low, offering_high;       // 0x140
	DWORD kind_bits;                         // 0x148
	char directory[k_path_size];               // 0x14c: its path, without a backslash at the end
	WCHAR display_name[k_display_name_size];   // 0x250
};
CHECK_SIZE(s_find_content_data, 0x350);

struct s_find_save_data
{
	s_find_data file;
	char directory[k_path_size];               // 0x140: its path, with a backslash at the end
	WCHAR display_name[k_display_name_size];   // 0x244
};
CHECK_SIZE(s_find_save_data, 0x344);

extern "C"
{
	int WINAPI XGetLanguage(void);
	BOOL WINAPI XapiValidateAndSkipUnicodeSignature(HANDLE file, BOOL rewind);
	BOOL WINAPI CreateDirectoryA(const char *path, void *security);
	BOOL WINAPI RemoveDirectoryA(const char *path);
	HANDLE WINAPI FindFirstFileA(const char *path, s_find_data *data);
	BOOL WINAPI FindNextFileA(HANDLE find, s_find_data *data);
	DWORD WINAPI XapipQueryTimeZoneInformation(s_time_zone *zone, BOOL *daylight);
	BOOL WINAPI FileTimeToSystemTime(const s_file_time *file_time, s_system_time *system_time);
	BOOL WINAPI SystemTimeToFileTime(const s_system_time *system_time, s_file_time *file_time);
	BOOLEAN WINAPI RtlpCutoverTimeToSystemTime(const s_system_time *cutover, LARGE_INTEGER *result, const LARGE_INTEGER *now, BOOLEAN this_year);
	DWORD WINAPI video_cable_kind(void);     // src/dsound/video_cable.cpp
}
