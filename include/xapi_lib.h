// The base library: what the title and its libraries call instead of Windows. Most functions have the names of Win32 and do what its
// public documentation says; the comments tell what is different here. A title starts in startup.cpp (mainCRTStartup), and most of the
// rest is a thin layer over the kernel: begin with CreateFileA and ReadFile in file_io.cpp for the usual form.
// This header has what all parts need: the records of files, content and time, and the functions. The executable's header and the
// processor's block are in console_records.h, error numbers in win32_values.h. The heap has its own header, xapi_heap.h.
//
// Words that all comments use:
//   the title         the game
//   the owner         whoever has set up the console: the settings that can be chosen in the dashboard are the owner's
//   a status          a kernel result (NTSTATUS). Warnings and errors are negative. XapiSetLastNTError turns it into an error code
//   an error code     a Win32 number. Even a successful call can set one, for instance ERROR_ALREADY_EXISTS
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
#include "win32_values.h"
#include "win32_functions.h"
#include "overlapped.h"
#include "kernel_functions.h"
#include "title_memory.h"
#include "layout_checks.h"
#include "short_addresses.h"
#pragma warning(disable: 4035)   // inline functions that leave their result in eax
#include "console_records.h"
#include "signatures.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	unsigned int __cdecl strlen(const char *);
	char *__cdecl strcpy(char *, const char *);
	char *__cdecl strncpy(char *, const char *, size_t);
	int __cdecl _strnicmp(const char *, const char *, size_t);
	int __cdecl sprintf(char *, const char *, ...);
	int __cdecl _snprintf(char *, size_t, const char *, ...);
	int __cdecl _snwprintf(WCHAR *, size_t, const WCHAR *, ...);
}

// @symbol __tls_array 0x4
// @symbol __tls_index 0x480100

#define k_dashboard_title_id 0xfffe0000

// The thread that runs. The interrupt level, current_irql, is in console_records.h
__forceinline ETHREAD *current_thread() { __asm mov eax, fs:[0x28] }

// ---- Win32

#define WINAPI __stdcall
#define INVALID_FILE_SIZE 0xffffffff
#define k_any_address 0xffffffff               // for XPhysicalAlloc: the memory may be anywhere
#define k_unicode_mark 0xfeff                  // is in front of a text in UTF-16

#define ERROR_CANNOT_MAKE 82
#define ERROR_NO_MATCH 1169

// statuses that the kernel's public header leaves out
#define STATUS_NO_SUCH_FILE ((DWORD)0xc000000f)
#define STATUS_DISK_FULL ((DWORD)0xc000007f)
#define STATUS_INTERNAL_DB_CORRUPTION ((DWORD)0xc00000e4)
#define STATUS_NOT_A_DIRECTORY ((DWORD)0xc0000103)

// how the kernel is asked to open a file or folder: who else may use it (k_share_), what is wanted (k_read_), and the options (k_open_)
#define k_share_read_write (FILE_SHARE_READ | FILE_SHARE_WRITE)
#define k_share_all (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)
#define k_read_directory (SYNCHRONIZE | FILE_LIST_DIRECTORY)
#define k_open_directory (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_BACKUP_INTENT)
#define k_open_for_sizes (FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_FREE_SPACE_QUERY)
#define k_open_write_through (FILE_SYNCHRONOUS_IO_NONALERT | FILE_WRITE_THROUGH)

// bits of the setting XC_MISC, besides XC_MISC_FLAG_DISABLE_DST
#define k_misc_power_down 1                    // the console switches itself off
#define k_misc_no_auto_logon 4

// attributes of XMemAllocDefault and of the title's allocator, besides those in title_memory.h
#define k_alignment_page PAGE_SHIFT
#define k_alignment_low_memory 1               // not an alignment: whole pages in the first 16 megabytes
#define k_low_memory_last 0xffffff             // the last byte of these

typedef DWORD (WINAPI *thread_start)(void *);

// ---- starting another title. The kernel's public header has the launch data page and the LDT_ numbers

#define k_ldt_for_any_title 3                  // a type of launch data: whatever title comes next may take it, as with LDT_FROM_DASHBOARD
#define k_launch_path_size sizeof((*LaunchDataPage)->Header.szLaunchPath)   // 520 bytes
#define k_disc_drive "\\Device\\Cdrom0"

#define k_dashboard_error_disk 2               // the disk cannot be used
#define k_dashboard_error_rating 4             // the owner does not allow this rating, which is the second parameter

struct s_saved_d_drive                       // is after the header of the launch data, where the page has room (Pad)
{
	WORD valid;                              // bit 0 marks a saved mapping
	WORD length;                             // bytes of the first of the two texts, with its 0
	DWORD type;                              // original launch type, even when the page says LDT_TITLE in place of LDT_NONE
	char text[1];                            // 0x8: the target of drive D:, then the path of the program
};
CHECK_SIZE(s_saved_d_drive, 0xc);

// ---- the signed file of content (ContentMeta.xbx). The title's update has one as well
// A digest is the SHA-1 checksum of some data; a signature is a digest made with a key, so that only who has the key can make it (that of
// the online service has a certificate in front of the digest). For the files of content themselves a plain digest does (k_signature_content).

struct s_content_section
{
	DWORD offset, size;                      // in the file, in bytes
	BYTE digest[k_digest_size];
};
CHECK_SIZE(s_content_section, 0x1c);

#define k_content_file_magic 0x46534358        // 'XCSF'
#define k_content_usable 1                     // whoever loads or lists content wants this flag; XInstallContentSignaturesEx sets or clears it

struct s_content_header                      // 0x88 bytes
{
	BYTE signature[k_digest_size];           // of all that follows, up to header_size
	DWORD magic;                             // 0x14: k_content_file_magic
	DWORD header_size;                       // 0x18: in the file; it may be shorter or longer than this record
	DWORD content_type;                      // 0x1c: 1 in the files that the libraries write; none of them reads it
	DWORD flags;                             // 0x20: k_content_ flags
	DWORD title_id;                          // 0x24
	DWORD offering_low, offering_high;       // 0x28: the number under which it is offered
	DWORD kind_bits;                         // 0x30: XFindFirstContent can look for some of them only
	s_content_section description;           // 0x34: of content a text with its name in several languages; of an update the versions it is for
	s_content_section files;                 // 0x50: the signatures of its files
	s_content_section options;               // 0x6c
};
CHECK_SIZE(s_content_header, 0x88);

#define k_content_options_version 1

struct s_content_options                     // 0x70 bytes
{
	WORD size;                               // of this record: 0x70
	WORD version;                            // k_content_options_version
	DWORD field_4;                           // src/xonlines/signature_file.cpp writes 0 into these two; only the signature covers them
	DWORD field_8;
	BYTE signature[k_online_signature_size]; // 0xc: of the head from the title id on and the 12 bytes in front, with the key of the logon
};
CHECK_SIZE(s_content_options, 0x70);

struct s_content_files                       // the section s_content_header.files; src/xonlines/signature_file.cpp writes it and has the records in it
{
	DWORD hash_count;
	DWORD given_count;                       // 0x4: how many s_given_signature there are, also for numbers that no signature has
	DWORD tree_offset;                       // 0x8: from the start of this record to the tree, a multiple of 4
	BYTE data[1];                            // 0xc: the hashes, k_digest_size bytes each; an s_given_signature for each given one; their values; the tree
};
CHECK_SIZE(s_content_files, 0x10);

struct s_loaded_content                      // the block that holds the signatures of a piece of content
{
	DWORD magic;                             // 0x0: k_loaded_content_magic
	BYTE *tree;                              // 0x4: the tree of the files, `tree_offset` bytes from the start of `files`
	BYTE *tree_again;                        // 0x8: the same address; no library reads either of the two
	s_content_files *files;                  // 0xc: files_data
	s_content_options *options;              // 0x10: options_data, also if the file has no options; `size` in them is 0 then
	BYTE digest[k_digest_size];              // 0x14: of the file's head from the title id on, and the first 12 bytes of the options.
	                                         // Without options only its first four bytes have a value, 0
	s_content_options options_data;          // 0x28
	BYTE files_data[1];                      // 0x98
};
CHECK_SIZE(s_loaded_content, 0x9c);

#define k_loaded_content_magic 0x66736378      // 'xcsf'

typedef BYTE sha_context[0x74];                // the state of a SHA-1 digest between two pieces of data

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

struct s_thread_notify                       // whoever wants to know when a thread begins or ends brings this record
{
	LIST_ENTRY entry;
	void (WINAPI *routine)(BOOL create);     // called under the list lock with TRUE at thread start and FALSE at exit
};
CHECK_SIZE(s_thread_notify, 0xc);

extern "C"
{
	int WINAPI XLaunchNewImageA(const char *path, void *data);
	NTSTATUS WINAPI XWriteTitleInfoNoReboot(const char *path, const char *d_drive, BOOL with_d_drive, DWORD type, DWORD title_id, void *data);
	DWORD WINAPI XGetLaunchInfo(DWORD *type, void *data);
	DWORD WINAPI XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, DWORD type, DWORD title_id, void *data);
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
	void *WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect);
	void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect);
	void WINAPI XPhysicalProtect(void *address, SIZE_T size, DWORD protect);
	void WINAPI physical_memory_free(void *memory);

	NTSTATUS WINAPI XapiValidateDiskPartitionEx(OBJECT_STRING *name, ULONG cluster_size);
	NTSTATUS WINAPI XapiFormatFATVolume(OBJECT_STRING *name);       // only checks a volume
	NTSTATUS WINAPI XapiCopySectionToFile(HANDLE section, char *path, DWORD size, const char *name);
	NTSTATUS WINAPI XapiMapLetterToDirectory(OBJECT_STRING *letter, OBJECT_STRING *directory, const char *name, BOOL create, const WCHAR *title,
		BOOL touch);
	NTSTATUS WINAPI XapiSetupPerTitleDriveLetters(DWORD title_id, const WCHAR *title);
	void WINAPI XapiBootToDash(DWORD reason, DWORD parameter_1, DWORD parameter_2);
	void WINAPI XapiInitProcess(void);
	void WINAPI XapiInitAutoPowerDown(void);
	void WINAPI XapiApplyKernelPatches(void);
	void WINAPI XapiRestrictCodeSelectorLimit(void);
	qword WINAPI XapiChangeCodeSelectorLimit(s_segment_descriptor descriptor);   // code_selector.asm; returns the old one
	DWORD WINAPI XGetParentalControlSetting(void);
	BOOL WINAPI XMountUtilityDrive(BOOL format);
	HANDLE WINAPI XGetSectionHandleA(const char *name);
	void *WINAPI XLoadSectionByHandle(HANDLE section);
	BOOL WINAPI XFreeSectionByHandle(HANDLE section);
	DWORD WINAPI XGetSectionSize(HANDLE section);

	DWORD WINAPI XapiSetLastNTError(NTSTATUS status);
	BOOL WINAPI DuplicateHandle(HANDLE, HANDLE source, HANDLE, HANDLE *target, DWORD access, BOOL inherit, DWORD options);
	void WINAPI XapiCallThreadNotifyRoutines(BOOL create);
	BOOL WINAPI SetThreadPriority(HANDLE thread, int priority);
	DWORD WINAPI ResumeThread(HANDLE thread);
	typedef LONG (WINAPI *exception_filter)(void *pointers);
	exception_filter WINAPI SetUnhandledExceptionFilter(exception_filter filter);
	LONG WINAPI UnhandledExceptionFilter(void *pointers);
	void WINAPI XRegisterThreadNotifyRoutine(s_thread_notify *notify, BOOL add);
	void WINAPI XapiThreadStartup(thread_start start, void *parameter);
	HANDLE WINAPI CreateThread(void *security, DWORD stack_size, thread_start start, void *parameter, DWORD flags, DWORD *id);

	BOOL WINAPI SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER *position, DWORD method);
	BOOL WINAPI GetFileTime(HANDLE file, LARGE_INTEGER *creation, LARGE_INTEGER *access, LARGE_INTEGER *write);
	BOOL WINAPI GetFileSizeEx(HANDLE file, LARGE_INTEGER *size);
	NTSTATUS WINAPI XapiNukeDirectory(const char *path, HANDLE root);

	s_loaded_content *WINAPI XLoadContentSignaturesWithFileName(DWORD title_id, const char *path);
	void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path);
	void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key);
	BOOL WINAPI XapiComputeContentHeaderSignature(HANDLE file, DWORD title_id, s_content_header *header, BYTE *digest);
	BOOL WINAPI XapiLoadContentMetadataHeader(HANDLE file, DWORD title_id, BOOL verify, s_content_header *header);
	void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, BYTE *context);
	void WINAPI XShaHmacComputeFinal(BYTE *context, const BYTE *key, DWORD key_size, BYTE *digest);
	void WINAPI sha_hmac_update(BYTE *context, const void *data, DWORD size);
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

// Prepares `path` for a call of the kernel: `name` gets the text, and `attributes` say that it counts from the folder `root` (0 for a full
// path of the kernel) and that upper and lower case are the same.
__forceinline void set_path(OBJECT_ATTRIBUTES *attributes, OBJECT_STRING *name, const char *path, HANDLE root)
{
	RtlInitAnsiString(name, path);
	InitializeObjectAttributes(attributes, name, OBJ_CASE_INSENSITIVE, root, 0);
}

// Makes the two names of a partition: `root` with the backslash at the end of `path`, `volume` without it.
__forceinline void set_partition_names(OBJECT_STRING *root, OBJECT_STRING *volume, const char *path)
{
	RtlInitAnsiString(root, path);
	RtlInitAnsiString(volume, path);
	volume->Length--;
}

extern "C" OBJECT_STRING g_drive_d;            // "\\??\\D:", where the title was started from; for an update, where the title itself is

// Copies the target of drive D: to `d_drive`, which has room for `size` bytes, one at least, or the name of the disc drive if the target cannot be read.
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
	DWORD kind;                              // a k_signature_ number
	const BYTE *key;                         // 0x4: k_key_size bytes, 20 for k_signature_online; 0 for content
	sha_context sha;                         // 0x8
};
CHECK_SIZE(s_signature_context, 0x7c);

// the kinds of signature, k_signature_ numbers, are in signatures.h

// ---- the utility drives. A table in sector 4 of the disk says which title has which cache partition. The title that mounted drive Z: last
// is first, so that the entry at the end is the oldest. An entry that is only temporary is not valid, so that the next title may take its
// partition: a temporary one for drive Z: goes to the end, and one for drive N: to the end too, or next to it if drive Z: is there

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
#define k_most_cache_partitions 41             // for which the table has room; a disk can have fewer
#define k_first_cache_partition 3              // its number on the disk

struct s_cache_table                         // 0x200 bytes
{
	DWORD magic;                             // k_cache_table_magic
	DWORD version;                           // k_cache_table_version
	s_cache_partition entries[k_most_cache_partitions];   // 0x8, one for each partition
	DWORD unknown_1f4;                       // nothing here uses it
	DWORD end;                               // 0x1f8: k_cache_table_end
	DWORD unknown_1fc;                       // nothing here uses it
};
CHECK_SIZE(s_cache_table, 0x200);

struct s_time { DWORD low, high; };          // FILETIME in 100 ns units since 1601. Two halves allow 4-byte alignment
CHECK_SIZE(s_time, 0x8);

struct s_file_attributes                     // 0x24 bytes: what GetFileAttributesEx tells of a file (WIN32_FILE_ATTRIBUTE_DATA)
{
	DWORD attributes;
	s_time created, accessed, written;       // 0x4
	DWORD size_high, size;                   // 0x1c: file length in bytes, high half first
};
CHECK_SIZE(s_file_attributes, 0x24);

extern "C"
{
	NTSTATUS WINAPI XapiSelectCachePartition(BOOL temporary, DWORD *result, BOOL *format);
	BOOL WINAPI XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size);
	DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	NTSTATUS WINAPI XapiNukeDirectoryFromHandle(HANDLE directory, FILE_DIRECTORY_INFORMATION *buffer);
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

struct s_system_time                         // the parts of a time (SYSTEMTIME)
{
	WORD year, month, day_of_week, day, hour, minute, second, milliseconds;   // if year is 0, day picks the nth weekday (1 to 4, 5 for last)
};
CHECK_SIZE(s_system_time, 0x10);

struct s_time_zone                           // 0xac bytes
{
	LONG bias;                               // minutes: what must be taken from the world's time to get the local time
	WCHAR standard_name[32];                 // 0x4
	s_system_time standard_date;             // 0x44: when winter time begins, see RtlpCutoverTimeToSystemTime
	LONG standard_bias;                      // 0x54: is added to `bias` in winter
	WCHAR daylight_name[32];                 // 0x58
	s_system_time daylight_date;             // 0x98: when summer time begins, in local standard time. A zero month in either date disables both changes
	LONG daylight_bias;                      // 0xa8: is added to `bias` in summer
};
CHECK_SIZE(s_time_zone, 0xac);

struct s_find_data                           // 0x140 bytes: a file that was found in a folder (WIN32_FIND_DATA)
{
	DWORD attributes;
	s_time created, accessed, written;       // 0x4
	DWORD size_high, size;                   // 0x1c: file length in bytes, high half first
	DWORD reserved[2];
	char name[MAX_PATH];                     // 0x2c
	char short_name[14];                     // 0x130: the search returns an empty string
};
CHECK_SIZE(s_find_data, 0x140);

#define k_display_name_size 128                // characters, with the 0 at the end

struct s_find_content_data
{
	s_find_data file;
	DWORD offering_low, offering_high;       // 0x140
	DWORD kind_bits;                         // 0x148: all kinds from the file. One bit in common with the search mask suffices
	char directory[MAX_PATH];               // 0x14c: its path, without a backslash at the end
	WCHAR display_name[k_display_name_size];   // 0x250
};
CHECK_SIZE(s_find_content_data, 0x350);

struct s_find_save_data
{
	s_find_data file;
	char directory[MAX_PATH];               // 0x140: its path, with a backslash at the end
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
	BOOL WINAPI FileTimeToSystemTime(const s_time *file_time, s_system_time *system_time);
	BOOL WINAPI SystemTimeToFileTime(const s_system_time *system_time, s_time *file_time);
	BOOLEAN WINAPI RtlpCutoverTimeToSystemTime(const s_system_time *cutover, LARGE_INTEGER *result, const LARGE_INTEGER *now, BOOLEAN this_year);
	DWORD WINAPI video_cable_kind(void);     // src/dsound/video_cable.cpp

	extern HANDLE g_process_heap;                             // the heap that LocalAlloc uses; start-up makes it
	extern DWORD g_thread_storage_size;                       // bytes for the variables of a thread, and for the pointer in front
	extern qword g_original_code_descriptor;                  // that of the kernel's code segment before its limit was lowered; 0 if it was not
	extern const s_tls_directory g_tls_directory;             // the variables that each thread has for itself
	extern char g_dashboard_partition[];                      // "\\Device\\Harddisk0\\Partition2\\": the partition of the dashboard
}
