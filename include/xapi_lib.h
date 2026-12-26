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

struct s_sha_context { BYTE state[0x74]; };

struct s_thread_notify
{
	LIST_ENTRY entry;
	void (WINAPI *routine)(BOOL create);
};

struct s_heap_parameters { DWORD length; DWORD fields[11]; };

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
	void *WINAPI RtlAllocateHeap(HANDLE heap, ULONG flags, SIZE_T size);
	BOOLEAN WINAPI RtlFreeHeap(HANDLE heap, ULONG flags, void *memory);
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
	qword WINAPI XapiChangeCodeSelectorLimit(ULONG low, ULONG high);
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

	void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path);
	void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key);
	BOOL WINAPI XapiComputeContentHeaderSignature(HANDLE file, DWORD title_id, s_content_header *header, BYTE *digest);
	BOOL WINAPI XapiLoadContentMetadataHeader(HANDLE file, DWORD title_id, BOOL verify, s_content_header *header);
	void WINAPI XShaHmacInitialize(const BYTE *key, DWORD key_size, s_sha_context *context);
	void WINAPI XShaHmacComputeFinal(s_sha_context *context, const BYTE *key, DWORD key_size, BYTE *digest);
	void WINAPI function_2d64bb(s_sha_context *context, const void *data, DWORD size);
	void WINAPI function_2d6f84(s_sha_context *context, BYTE *digest);
	void WINAPI function_2d6f8a(s_sha_context *context, const void *data, DWORD size);
	void WINAPI function_2d6f90(s_sha_context *context);
	void WINAPI function_2d6f96(const void *key, DWORD key_size, const void *data, DWORD size, const void *data_2, DWORD size_2, BYTE *digest);
}
