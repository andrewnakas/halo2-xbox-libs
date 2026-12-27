// Shared declarations of the Win32-like base library (src/xapilib): the executable's own header, the per-processor
// block, the content metadata file, and the library's functions.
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

struct s_certificate                         // 0x1ec bytes
{
	DWORD size;
	DWORD time;
	DWORD title_id;                          // 0x8
	WCHAR title_name[40];                    // 0xc
	DWORD alternate_title_ids[16];           // 0x5c
	DWORD allowed_media;                     // 0x9c
	DWORD region;                            // 0xa0
	DWORD rating;                            // 0xa4
	DWORD disk_number;                       // 0xa8
	DWORD version;                           // 0xac
	BYTE keys[0x1ec - 0xb0];
};

struct s_tls_directory
{
	BYTE *data_start;
	BYTE *data_end;
	DWORD *index;
	void **callbacks;
	DWORD zero_size;                         // 0x10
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
	DWORD flags;                             // 0x124
	void *entry;                             // 0x128
	s_tls_directory *tls;                    // 0x12c
	DWORD stack_size;                        // 0x130
	DWORD heap_reserve;                      // 0x134
	DWORD heap_commit;                       // 0x138
	BYTE unknown_13c[0x184 - 0x13c];
};
#define EXECUTABLE ((s_executable *)0x10000)

// ---- the processor block behind fs

struct s_debug_monitor
{
	BYTE unknown_00[0x14];
	int (__stdcall *notify)(DWORD code, void *data);   // 0x14
	BYTE unknown_18[0x24 - 0x18];
	struct s_monitor_startup { BOOLEAN valid; DWORD tls_offset; } *startup;   // 0x24
};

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

typedef struct _OVERLAPPED
{
	ULONG_PTR Internal, InternalHigh;
	DWORD Offset, OffsetHigh;
	HANDLE hEvent;
} OVERLAPPED;

typedef DWORD (WINAPI *thread_start)(void *);

// ---- the metadata file that signs downloaded content

struct s_content_section
{
	DWORD offset, size;
	BYTE digest[20];
};

struct s_content_header                      // 0x88 bytes
{
	BYTE signature[20];
	DWORD magic;                             // 0x14: 'XCSF'
	DWORD header_size;                       // 0x18
	DWORD content_type;                      // 0x1c
	DWORD flags;                             // 0x20
	DWORD title_id;                          // 0x24
	DWORD offering[3];                       // 0x28
	s_content_section locations;             // 0x34
	s_content_section files;                 // 0x50
	s_content_section options;               // 0x6c
};

struct s_content_options                     // 0x70 bytes
{
	WORD size;
	WORD version;
	BYTE unknown_04[0x6c];
};

struct s_loaded_content                      // the block that holds the signatures of a piece of content
{
	DWORD magic;                             // 0x0
	BYTE *field_4;
	BYTE *field_8;
	DWORD *files;                            // 0xc
	s_content_options *options;              // 0x10
	BYTE digest[20];                         // 0x14
	s_content_options options_data;          // 0x28
	BYTE files_data[1];                      // 0x98
};

typedef BYTE sha_context[0x74];

struct s_thread_notify
{
	LIST_ENTRY entry;
	void (WINAPI *routine)(BOOL create);
};

// ---- the heap: blocks of 16-byte units in up to 64 segments; free blocks hang in lists by size

struct s_heap;

struct s_heap_parameters                     // 0x30 bytes
{
	DWORD length;
	SIZE_T segment_reserve;                  // 0x4
	SIZE_T segment_commit;                   // 0x8
	SIZE_T decommit_block_threshold;         // 0xc
	SIZE_T decommit_total_threshold;         // 0x10
	SIZE_T maximum_size;                     // 0x14
	SIZE_T direct_threshold;                 // 0x18
	SIZE_T initial_commit;                   // 0x1c
	SIZE_T initial_reserve;                  // 0x20
	NTSTATUS (__stdcall *commit)(s_heap *heap, void **address, SIZE_T *size);   // 0x24
	DWORD unknown_28[2];
};

#define BLOCK_BUSY 1
#define BLOCK_EXTRA 2                        // the last unit holds more facts
#define BLOCK_FILLED 4
#define BLOCK_DIRECT 8                       // memory straight from the kernel
#define BLOCK_LAST 0x10                      // last block of committed memory

struct s_heap_block                          // one unit
{
	WORD size;                               // in units, with this header
	WORD previous_size;
	BYTE segment;
	BYTE flags;
	BYTE unused_bytes;
	BYTE tag;
	LIST_ENTRY free;                         // 0x8
};

struct s_heap_extra                          // what the last unit of a block with BLOCK_EXTRA says, 16 bytes
{
	WORD unknown_0;
	WORD tag;
	DWORD carried_value;                     // 0x4: goes along when the block moves
	DWORD unknown_8[2];
};

struct s_heap_direct                         // in front of memory straight from the kernel, 0x30 bytes
{
	LIST_ENTRY entry;
	s_heap_extra extra;                      // 0x8
	SIZE_T committed;                        // 0x18
	SIZE_T reserved;                         // 0x1c
	s_heap_block block;                      // 0x20; its size counts the unused bytes
};

struct s_heap_notify { void *memory; SIZE_T size; DWORD unknown_8; };   // what the debug monitor learns: 10 allocated, 11 freed

struct s_heap_range                          // reserved memory that is not committed
{
	s_heap_range *next;
	ULONG_PTR address;
	SIZE_T size;
	DWORD unknown_c;
};

struct s_heap_range_page                     // storage for ranges
{
	s_heap_range_page *next;
	SIZE_T reserved;
	SIZE_T committed;
	DWORD unknown_c;
};

struct s_heap_segment                        // 0x48 bytes
{
	s_heap_block entry;
	DWORD signature;                         // 0x10
	DWORD flags;                             // 0x14
	s_heap *heap;                            // 0x18
	SIZE_T largest_range;                    // 0x1c
	void *base;                              // 0x20
	DWORD page_count;                        // 0x24
	s_heap_block *first;                     // 0x28
	s_heap_block *end;                       // 0x2c
	DWORD uncommitted_pages;                 // 0x30
	DWORD range_count;                       // 0x34
	s_heap_range *ranges;                    // 0x38
	DWORD unknown_3c;
	s_heap_block *last;                      // 0x40
	DWORD unknown_44;
};

struct s_heap                                // 0x590 bytes
{
	s_heap_block entry;
	DWORD signature;                         // 0x10
	DWORD flags;                             // 0x14
	DWORD forced_flags;                      // 0x18
	DWORD direct_threshold;                  // 0x1c, in units
	SIZE_T segment_reserve;                  // 0x20
	SIZE_T segment_commit;                   // 0x24
	DWORD decommit_block_threshold;          // 0x28, in units
	DWORD decommit_total_threshold;          // 0x2c, in units
	DWORD total_free;                        // 0x30, in units
	SIZE_T maximum_size;                     // 0x34
	WORD field_38;
	WORD header_size;                        // 0x3a
	void *field_3c;
	DWORD unknown_40[2];
	s_heap_range_page *range_pages;          // 0x48
	s_heap_range *unused_ranges;             // 0x4c
	DWORD alignment_round;                   // 0x50
	DWORD alignment_mask;                    // 0x54
	LIST_ENTRY direct_blocks;                // 0x58
	s_heap_segment *segments[64];            // 0x60
	BYTE free_bits[16];                      // 0x160: which free lists have blocks
	WORD field_170;
	WORD unknown_172[5];
	void *field_17c;
	LIST_ENTRY free_lists[128];              // 0x180: by size; the first holds the large blocks in order
	RTL_CRITICAL_SECTION *lock;              // 0x580
	NTSTATUS (__stdcall *commit)(s_heap *heap, void **address, SIZE_T *size);   // 0x584
	DWORD unknown_588[2];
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
	HANDLE WINAPI RtlCreateHeap(ULONG flags, void *base, SIZE_T reserve, SIZE_T commit, void *lock, s_heap_parameters *parameters);
	HANDLE WINAPI RtlDestroyHeap(HANDLE heap);
	SIZE_T WINAPI RtlSizeHeap(HANDLE heap, ULONG flags, void *memory);
	s_heap_range *WINAPI RtlpCreateUnCommittedRange(s_heap_segment *segment);
	void WINAPI RtlpDestroyUnCommittedRange(s_heap_segment *segment, s_heap_range *range);
	void WINAPI RtlpInsertUnCommittedPages(s_heap_segment *segment, ULONG_PTR address, SIZE_T size);
	s_heap_block *WINAPI RtlpFindAndCommitPages(s_heap *heap, s_heap_segment *segment, SIZE_T *size, void *address);
	NTSTATUS WINAPI RtlpDestroyHeapSegment(s_heap_segment *segment);
	s_heap_block *WINAPI RtlpCoalesceFreeBlocks(s_heap *heap, s_heap_block *block, SIZE_T *size, BOOLEAN listed);
	void WINAPI RtlpInsertFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T size);
	void *WINAPI RtlpGetExtraStuffPointer(s_heap_block *block);
	BOOLEAN WINAPI RtlpGrowBlockInPlace(s_heap *heap, ULONG flags, s_heap_block *block, SIZE_T bytes, SIZE_T units);
	BOOLEAN WINAPI RtlpInitializeHeapSegment(s_heap *heap, s_heap_segment *segment, UCHAR index, ULONG flags, void *base, void *uncommitted, void *end);
	s_heap_block *WINAPI RtlpExtendHeap(s_heap *heap, SIZE_T size);
	void WINAPI RtlpDeCommitFreeBlock(s_heap *heap, s_heap_block *block, SIZE_T units);
	void *WINAPI RtlAllocateHeap(HANDLE heap, ULONG flags, SIZE_T size);
	BOOLEAN WINAPI RtlFreeHeap(HANDLE heap, ULONG flags, void *memory);
	void *WINAPI RtlReAllocateHeap(HANDLE heap, ULONG flags, void *memory, SIZE_T size);
	void *WINAPI LocalAlloc(UINT flags, SIZE_T size);
	void *WINAPI LocalFree(void *memory);
	void *WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR address, ULONG_PTR alignment, DWORD protect);
	void *WINAPI XPhysicalAllocEx(SIZE_T size, ULONG_PTR lowest, ULONG_PTR highest, ULONG_PTR alignment, DWORD protect);
	void WINAPI XPhysicalProtect(void *address, SIZE_T size, DWORD protect);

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
	DWORD WINAPI SuspendThread(HANDLE thread);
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
	void WINAPI function_2d64bb(BYTE *context, const void *data, DWORD size);
	void WINAPI function_2d6f84(BYTE *context, BYTE *digest);
	void WINAPI function_2d6f8a(BYTE *context, const void *data, DWORD size);
	void WINAPI function_2d6f90(BYTE *context);
	void WINAPI function_2d6f96(const void *key, DWORD key_size, const void *data, DWORD size, const void *data_2, DWORD size_2, BYTE *digest);
}

// ---- signatures of saved games and content

struct s_signature_context                   // 0x7c bytes
{
	DWORD flags;                             // 1: only for this machine, 2 and 4: content, 8: another library
	const BYTE *key;                         // 0x4
	BYTE sha[0x74];                          // 0x8
};

// ---- the utility drives: sector 4 of the disk says which title owns which cache partition, newest first

struct s_cache_partition
{
	DWORD title_id;
	DWORD partition;                         // counted from 0; the first is partition 3 of the disk
	DWORD valid;
};

#define CACHE_TABLE_MAGIC 0x97315286
#define CACHE_TABLE_END 0xaa550000
#define CACHE_PARTITIONS 41
#define FIRST_CACHE_PARTITION 3

struct s_cache_table                         // 0x200 bytes
{
	DWORD magic;
	DWORD version;                           // 2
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
	NTSTATUS WINAPI XapiSelectCachePartition(BOOL secondary, DWORD *partition, BOOL *format);
	BOOL WINAPI XapiFormatFATVolumeEx(OBJECT_STRING *name, ULONG cluster_size);
	DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	NTSTATUS WINAPI XapiNukeDirectoryFromHandle(HANDLE directory, FILE_DIRECTORY_INFORMATION *buffer);
	NTSTATUS WINAPI function_2d6f9c(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length);
	void *WINAPI function_012280(SIZE_T size, DWORD attributes);
	void WINAPI function_0122c0(void *memory, DWORD attributes);
	BOOL WINAPI GetDiskFreeSpaceExA(const char *path, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free);
	CCHAR __fastcall function_2d6c00(DWORD bits);
}

// ---- finding files, content and saved games

struct s_system_time
{
	WORD year, month, day_of_week, day, hour, minute, second, milliseconds;
};

struct s_time_zone                           // 0xac bytes
{
	LONG bias;                               // minutes
	WCHAR standard_name[32];                 // 0x4
	s_system_time standard_date;             // 0x44
	LONG standard_bias;                      // 0x54
	WCHAR daylight_name[32];                 // 0x58
	s_system_time daylight_date;             // 0x98
	LONG daylight_bias;                      // 0xa8
};

struct s_find_data                           // 0x140 bytes
{
	DWORD attributes;
	s_file_time creation, access, write;     // 0x4
	DWORD size_high, size_low;               // 0x1c
	DWORD reserved[2];
	char name[260];                          // 0x2c
	char short_name[14];                     // 0x130
};

struct s_find_content_data
{
	s_find_data file;
	DWORD offering[3];                       // 0x140
	char directory[260];                     // 0x14c
	WCHAR display_name[128];                 // 0x250
};

struct s_find_save_data
{
	s_find_data file;
	char directory[260];                     // 0x140
	WCHAR display_name[128];                 // 0x244
};

extern "C"
{
	int WINAPI XGetLanguage(void);
	BOOL WINAPI CreateDirectoryA(const char *path, void *security);
	BOOL WINAPI RemoveDirectoryA(const char *path);
	HANDLE WINAPI FindFirstFileA(const char *path, s_find_data *data);
	BOOL WINAPI FindNextFileA(HANDLE find, s_find_data *data);
	DWORD WINAPI XapipQueryTimeZoneInformation(s_time_zone *zone, BOOL *daylight);
	BOOL WINAPI FileTimeToSystemTime(const s_file_time *time, s_system_time *fields);
	BOOL WINAPI SystemTimeToFileTime(const s_system_time *fields, s_file_time *time);
	BOOLEAN WINAPI RtlpCutoverTimeToSystemTime(const s_system_time *cutover, LARGE_INTEGER *result, const LARGE_INTEGER *now, BOOLEAN this_year);
	DWORD WINAPI video_cable_kind(void);      // the kind of video cable
}
