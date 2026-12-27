// The base library: what the title and its libraries call instead of Windows. Most functions have the names of Win32 and do what its
// public documentation says; the comments tell what is different here. A title starts in startup.cpp (mainCRTStartup), and most of the
// rest is a thin layer over the kernel: begin with CreateFileA and ReadFile in file_io.cpp for the usual form.
// This header has what all parts need: the executable's header, the processor's block, error numbers, the records of files, content and
// time, and the functions. The heap has its own header, xapi_heap.h.
//
// Words that all comments use:
//   the title         the game
//   a status          a result of the kernel (NTSTATUS), 0 or positive if all is well. XapiSetLastNTError turns it into an error code
//   an error code     a number of Win32, 0 if all is well. GetLastError returns the last one of the thread
//   the dashboard     the console's own program, which runs when no title does
//   content           what was added to a title later. It has a signed file, whose head is an s_content_header
//   the title's update   newer programs of the title, in the folder T:\$U of the disk
//   a utility drive   a partition of the disk for temporary files, which titles share (see s_cache_table)
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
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

#define ALTERNATE_TITLES 16

struct s_certificate                         // 0x1ec bytes
{
	DWORD size;                              // in bytes
	DWORD time;                              // in seconds since 1970
	DWORD title_id;                          // 0x8
	WCHAR title_name[40];                    // 0xc
	DWORD alternate_title_ids[ALTERNATE_TITLES];   // 0x5c: other titles whose data this one may use; the list ends with 0
	DWORD allowed_media;                     // 0x9c
	DWORD region;                            // 0xa0
	DWORD rating;                            // 0xa4
	DWORD disk_number;                       // 0xa8
	DWORD version;                           // 0xac
	BYTE keys[0x1ec - 0xb0];
};

struct s_tls_directory
{
	BYTE *data_start;                        // the first values of a thread's variables
	BYTE *data_end;
	DWORD *index;                            // where the start-up code notes how to find a thread's variables
	void **callbacks;
	DWORD zero_size;                         // 0x10: bytes that follow and are only cleared
	DWORD characteristics;
};

struct s_executable
{
	DWORD magic;
	BYTE signature[0x100];
	DWORD base;                              // 0x104
	DWORD headers_size;                      // 0x108
	DWORD image_size;                        // 0x10c
	DWORD image_header_size;                 // 0x110
	DWORD time;                              // 0x114
	s_certificate *certificate;              // 0x118
	DWORD section_count;                     // 0x11c
	XBE_SECTION_HEADER *sections;            // 0x120
	DWORD flags;                             // 0x124: EXECUTABLE_ flags
	void *entry;                             // 0x128
	s_tls_directory *tls;                    // 0x12c
	DWORD stack_size;                        // 0x130
	DWORD heap_reserve;                      // 0x134
	DWORD heap_commit;                       // 0x138
	BYTE unknown_13c[0x184 - 0x13c];         // not used in this library
};

#define EXECUTABLE_BASE 0x10000
#define EXECUTABLE ((s_executable *)EXECUTABLE_BASE)

#define EXECUTABLE_UTILITY_DRIVE 1           // the title wants drive Z: at its start
#define EXECUTABLE_FORMAT_UTILITY_DRIVE 2    // formatted
#define EXECUTABLE_NO_DISK 8                 // the title does without the disk
#define EXECUTABLE_NO_TITLE_DRIVES 0x10      // no drives T: and U:
#define EXECUTABLE_CLUSTER_SHIFT 30          // the upper two bits: a cluster of a utility drive has 16,384 bytes, shifted by them

#define DASHBOARD_TITLE_ID 0xfffe0000

// ---- the processor block behind fs

struct s_debug_monitor                       // only on consoles for developers
{
	BYTE unknown_00[0x14];
	int (__stdcall *notify)(DWORD code, void *data);   // 0x14: a MONITOR_ code
	BYTE unknown_18[0x24 - 0x18];
	struct s_monitor_startup { BOOLEAN valid; DWORD tls_offset; } *startup;   // 0x24: where in a thread's variables its last error is
};

#define MONITOR_RESTART 2                    // the console is about to restart
#define MONITOR_ALLOCATED 10                 // with an s_heap_notify
#define MONITOR_FREED 11                     // the same
#define MONITOR_EXCEPTION 12                 // an exception that nobody handles; TRUE if the monitor has dealt with it

struct s_processor
{
	KTHREAD *thread;
	BYTE unknown_04[0x250 - 4];
	s_debug_monitor *monitor;                // 0x250
};

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }
__forceinline KIRQL current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
__forceinline ETHREAD *current_thread() { __asm mov eax, fs:[0x28] }

// ---- Win32

#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define WINAPI __stdcall
#define INFINITE 0xffffffff
#define WAIT_FAILED 0xffffffff
#define INVALID_SET_FILE_POINTER 0xffffffff
#define INVALID_FILE_SIZE 0xffffffff
#define ANY_ADDRESS 0xffffffff               // XPhysicalAlloc may choose the address
#define CREATE_NEW 1                         // what CreateFileA does if the file is there or missing
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_CONTINUE_EXECUTION -1
#define LMEM_ZEROINIT 0x40
#define PATH_SIZE 260                        // characters of a path, with the 0 at the end
#define UNICODE_MARK 0xfeff                  // stands in front of a text in UTF-16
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

// how the kernel is asked to open a file or folder: who else may use it, what is wanted (READ_), and the options (OPEN_)
#define SHARE_READ_WRITE (FILE_SHARE_READ | FILE_SHARE_WRITE)
#define SHARE_ALL (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)
#define READ_DIRECTORY (SYNCHRONIZE | FILE_LIST_DIRECTORY)
#define OPEN_DIRECTORY (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_BACKUP_INTENT)
#define OPEN_FOR_SIZES (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_FREE_SPACE_QUERY)
#define OPEN_NEW_FILE (FILE_SYNCHRONOUS_IO_NONALERT | FILE_WRITE_THROUGH)

// bits of the setting XC_MISC, besides XC_MISC_FLAG_DISABLE_DST
#define MISC_POWER_DOWN 1                    // the console switches itself off
#define MISC_NO_AUTO_LOGON 4

// attributes of XMemAllocDefault and of the title's allocator
#define ATTRIBUTE_PHYSICAL 0x80000000        // memory that is contiguous in physical memory too
#define ATTRIBUTE_ZERO 0x40000000            // cleared
#define ATTRIBUTE_PROTECTION_SHIFT 28        // two bits: the index in g_physical_protections
#define ATTRIBUTE_ALIGNMENT_SHIFT 24         // four bits: the power of 2 to which physical memory is aligned; 0 stands for a page
#define ALIGNMENT_PAGE 12
#define ALIGNMENT_LOW_MEMORY 1               // not an alignment: a page in the first 16 megabytes
#define MEMORY_ATTRIBUTES 0x24830000         // of all memory that this library takes from the title: from its heap, not cleared

typedef struct _OVERLAPPED
{
	ULONG_PTR Internal, InternalHigh;
	DWORD Offset, OffsetHigh;
	HANDLE hEvent;
} OVERLAPPED;

typedef DWORD (WINAPI *thread_start)(void *);

// ---- starting another title. The kernel's public header has the launch data page and the LDT_ numbers

#define LAUNCH_UPDATE_DASHBOARD 1            // flags of XapipLaunchNewImageInternal and of a launch hook: a hook may update the dashboard first
#define LAUNCH_DRIVE_Y 2                     // the path may be on drive Y:

#define LDT_FOR_ANY_TITLE 3                  // type of launch data that whatever title comes next may take, as with LDT_FROM_DASHBOARD
#define LAUNCH_PATH_SIZE sizeof((*LaunchDataPage)->Header.szLaunchPath)   // 520
#define DISC_DRIVE "\\Device\\Cdrom0"

#define DASHBOARD_ERROR_GENERAL 1            // first parameter of XapiBootToDash with LDT_LAUNCH_DASHBOARD_REASON_ERROR
#define DASHBOARD_ERROR_DISK 2               // the disk cannot be used
#define DASHBOARD_ERROR_RATING 4             // the owner does not allow this rating, which is the second parameter

struct s_saved_d_drive                       // stands behind the header of the launch data, where the page has room (Pad)
{
	WORD valid;                              // 1 if it is there
	WORD length;                             // of the first of the two texts, with its 0
	DWORD type;                              // of the launch data
	char text[1];                            // 0x8: the target of drive D:, then the path of the program
};

// Tells a debug monitor that the console restarts.
__forceinline void tell_monitor_restart()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(MONITOR_RESTART, 0);
}

// ---- the signed file of content (ContentMeta.xbx). The title's update has one as well

#define DIGEST_SIZE 20                       // of SHA-1
#define KEY_SIZE XBOX_KEY_LENGTH             // 16

struct s_content_section
{
	DWORD offset, size;                      // in the file, in bytes
	BYTE digest[DIGEST_SIZE];
};

#define CONTENT_FILE_MAGIC 0x46534358        // 'XCSF'
#define CONTENT_USABLE 1                     // whoever loads or lists content wants this flag; XInstallContentSignaturesEx sets or clears it
#define CONTENT_HAS_OPTIONS 0x80000000

struct s_content_header                      // 0x88 bytes
{
	BYTE signature[DIGEST_SIZE];             // of all that follows, up to header_size
	DWORD magic;                             // 0x14: CONTENT_FILE_MAGIC
	DWORD header_size;                       // 0x18: in the file; it may be shorter or longer than this record
	DWORD content_type;                      // 0x1c
	DWORD flags;                             // 0x20: CONTENT_ flags
	DWORD title_id;                          // 0x24
	DWORD offering_low, offering_high;       // 0x28: the number under which it is offered
	DWORD kind_bits;                         // 0x30: XFindFirstContent can look for some of them only
	s_content_section description;           // 0x34: of content a text with its name in several languages; of an update the versions it is for
	s_content_section files;                 // 0x50: the signatures of its files
	s_content_section options;               // 0x6c
};

struct s_content_options                     // 0x70 bytes
{
	WORD size;                               // 0x70
	WORD version;                            // 1
	BYTE unknown_04[0x6c];
};

struct s_loaded_content                      // the block that holds the signatures of a piece of content
{
	DWORD magic;                             // 0x0: LOADED_CONTENT_MAGIC
	BYTE *field_4;                           // both point to the place in `files` that its third number names; nothing here uses them
	BYTE *field_8;
	DWORD *files;                            // 0xc: files_data
	s_content_options *options;              // 0x10: options_data
	BYTE digest[DIGEST_SIZE];                // 0x14: of the file's head from the title id on, and the first 12 bytes of the options
	s_content_options options_data;          // 0x28
	BYTE files_data[1];                      // 0x98
};

#define LOADED_CONTENT_MAGIC 0x66736378      // 'xcsf'

typedef BYTE sha_context[0x74];

struct s_thread_notify                       // whoever wants to know when a thread begins or ends brings this record
{
	LIST_ENTRY entry;
	void (WINAPI *routine)(BOOL create);
};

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
	NTSTATUS WINAPI XapiMapLetterToDirectory(OBJECT_STRING *letter, OBJECT_STRING *directory, const char *name, BOOL create, const WCHAR *title, BOOL touch);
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

// ---- signatures of saved games and content

struct s_signature_context                   // 0x7c bytes
{
	DWORD flags;                             // a SIGNATURE_ number
	const BYTE *key;                         // 0x4: KEY_SIZE bytes; 0 for content
	BYTE sha[0x74];                          // 0x8
};

#define SIGNATURE_ROAMABLE 0                 // of a saved game; good on any console
#define SIGNATURE_LOCAL 1                    // of a saved game; good on this console only
#define SIGNATURE_CONTENT 2                  // a digest without a key
#define SIGNATURE_CONTENT_4 4                // the same; what the difference is does not show
#define SIGNATURE_ONLINE 8                   // XOnline makes it (g_online_signature_begin_call and the two others)

// ---- the utility drives: sector 4 of the disk says which title owns which cache partition, the one mounted last first

struct s_cache_partition
{
	DWORD title_id;
	DWORD partition;                         // counted from 0; the first is partition 3 of the disk
	DWORD valid;                             // 0: the partition may be taken
};

#define CACHE_TABLE_MAGIC 0x97315286
#define CACHE_TABLE_END 0xaa550000
#define CACHE_TABLE_VERSION 2
#define CACHE_TABLE_OFFSET 0x800             // on the disk, in bytes
#define SECTOR_SIZE 512
#define CACHE_PARTITIONS 41
#define FIRST_CACHE_PARTITION 3

struct s_cache_table                         // 0x200 bytes
{
	DWORD magic;
	DWORD version;                           // CACHE_TABLE_VERSION
	s_cache_partition entries[CACHE_PARTITIONS];   // 0x8, one for each partition
	DWORD unknown_1f4;
	DWORD end;                               // 0x1f8
	DWORD unknown_1fc;
};

struct s_file_time { DWORD low, high; };     // the 64-bit time as two halves, 4-byte aligned

struct s_file_attribute_data                 // 0x24 bytes
{
	DWORD attributes;
	s_file_time creation, access, write;     // 0x4
	DWORD size_high, size_low;               // 0x1c
};

extern "C"
{
	NTSTATUS WINAPI XapiSelectCachePartition(BOOL temporary, DWORD *partition, BOOL *format);
	BOOL WINAPI XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size);
	DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	NTSTATUS WINAPI XapiNukeDirectoryFromHandle(HANDLE directory, FILE_DIRECTORY_INFORMATION *buffer);
	NTSTATUS WINAPI ExQueryNonVolatileSetting_2d6f9c(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	// the title's allocator, from which its libraries take all memory; 0 if there is none
	void *WINAPI title_allocate_012280(SIZE_T size, DWORD attributes);
	void WINAPI title_free_0122c0(void *memory, DWORD attributes);
	BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free);
	CCHAR __fastcall lowest_bit_number(DWORD bits);
}

// ---- finding files, content and saved games

#define FIND_CONTENT 0x434f4e54              // 'CONT': what a handle for XFindClose begins with
#define FIND_SAVE 0x53425645                 // 'SBVE'
#define FIND_NICK 0x4e49434b                 // 'NICK': has no handle of the kernel, only memory; nothing in this library makes one
#define FIND_OTHER 0xbe4bea00                // the same, but with a handle

#define NAME_KEY L"Name"                     // the files with names are texts with lines "Name=value"
#define LINE_END L"\r\n"

struct s_system_time
{
	WORD year, month, day_of_week, day, hour, minute, second, milliseconds;
};

struct s_time_zone                           // 0xac bytes
{
	LONG bias;                               // minutes: the world's time less the local time
	WCHAR standard_name[32];                 // 0x4
	s_system_time standard_date;             // 0x44
	LONG standard_bias;                      // 0x54: added to it in winter
	WCHAR daylight_name[32];                 // 0x58
	s_system_time daylight_date;             // 0x98
	LONG daylight_bias;                      // 0xa8: added to it in summer
};

struct s_find_data                           // 0x140 bytes
{
	DWORD attributes;
	s_file_time creation, access, write;     // 0x4
	DWORD size_high, size_low;               // 0x1c
	DWORD reserved[2];
	char name[PATH_SIZE];                    // 0x2c
	char short_name[14];                     // 0x130
};

#define DISPLAY_NAME_SIZE 128                // characters, with the 0 at the end

struct s_find_content_data
{
	s_find_data file;
	DWORD offering_low, offering_high;       // 0x140
	DWORD kind_bits;                         // 0x148
	char directory[PATH_SIZE];               // 0x14c: its path, without a backslash at the end
	WCHAR display_name[DISPLAY_NAME_SIZE];   // 0x250
};

struct s_find_save_data
{
	s_find_data file;
	char directory[PATH_SIZE];               // 0x140: its path, with a backslash at the end
	WCHAR display_name[DISPLAY_NAME_SIZE];   // 0x244
};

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
