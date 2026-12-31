// Values of the public interfaces of Windows, of its sockets and of NT that more than one library uses, under their public names, with a few
// more of the same groups. These are plain macros without types: C and C++ sources can include them, and they declare nothing that could
// change the code. Include this after xboxkrnl.h, which has some of them itself.
#pragma once

#define MAX_PATH 260                            // characters of a path, with the 0 at the end

// ---- results of functions (HRESULT)
#define E_NOTIMPL 0x80004001
#define E_ABORT 0x80004004
#define E_FAIL 0x80004005
#define E_PENDING 0x8000000a
#define E_UNEXPECTED 0x8000ffff
#define E_OUTOFMEMORY 0x8007000e
#define E_INVALIDARG 0x80070057

// ---- errors (GetLastError)
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_INVALID_DATA 13
#define ERROR_NO_MORE_FILES 18
#define ERROR_NOT_SUPPORTED 50
#define ERROR_FILE_EXISTS 80
#define ERROR_INVALID_PARAMETER 87
#define ERROR_DISK_FULL 112
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_NEGATIVE_SEEK 131
#define ERROR_ALREADY_EXISTS 183
#define ERROR_IO_INCOMPLETE 996                 // the transfer still runs
#define ERROR_IO_PENDING 997                    // the transfer was started and will end later
#define ERROR_NOT_FOUND 1168

// ---- files: CreateFileA and its relatives
#ifndef GENERIC_READ
#define GENERIC_READ 0x80000000L
#define GENERIC_WRITE 0x40000000L
#endif
#ifndef FILE_SHARE_READ
#define FILE_SHARE_READ 0x00000001              // others may read the file meanwhile
#define FILE_SHARE_WRITE 0x00000002
#define FILE_SHARE_DELETE 0x00000004
#endif
#define CREATE_NEW 1                            // the file must be missing
#define CREATE_ALWAYS 2                         // makes it, or empties the one that is there
#define OPEN_EXISTING 3                         // it must be there
#define OPEN_ALWAYS 4                           // opens it, or makes it if it is missing
#define TRUNCATE_EXISTING 5                     // it must be there and is emptied
#ifndef FILE_ATTRIBUTE_NORMAL
#define FILE_ATTRIBUTE_NORMAL 0x00000080
#endif
#define FILE_FLAG_WRITE_THROUGH 0x80000000
#define FILE_FLAG_OVERLAPPED 0x40000000         // reading and writing can return before the transfer has ended
#define FILE_FLAG_NO_BUFFERING 0x20000000       // no cache in between: only whole sectors of k_sector_size
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_SEQUENTIAL_SCAN 0x8000000
#define FILE_FLAG_DELETE_ON_CLOSE 0x4000000
#define FILE_FLAG_BACKUP_SEMANTICS 0x2000000    // needed for the handle of a folder
#define k_sector_size 512                       // bytes in a sector of the hard disk; this name is ours
#define FILE_BEGIN 0                            // SetFilePointer: the distance starts at the beginning of the file
#define FILE_CURRENT 1                          // at the present position
#define FILE_END 2                              // at the end
#define INVALID_HANDLE_VALUE ((void *)-1)       // what CreateFileA and FindFirstFileA return on failure
#define INVALID_SET_FILE_POINTER 0xffffffff     // from SetFilePointer: a failure, but only if GetLastError is not 0

// ---- exceptions: what the filter of __except returns
#define EXCEPTION_EXECUTE_HANDLER 1             // this handler deals with the exception
#define EXCEPTION_CONTINUE_SEARCH 0             // another one may
#define EXCEPTION_CONTINUE_EXECUTION -1         // the program goes on where the exception happened

// ---- threads, waiting and memory
#define INFINITE 0xffffffff                     // a time in milliseconds: no limit
#define WAIT_OBJECT_0 0
#define WAIT_FAILED 0xffffffff
#define CREATE_SUSPENDED 4                      // the new thread waits for ResumeThread
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define LMEM_ZEROINIT 0x40                      // LocalAlloc: fills the memory with zeros
#define HEAP_ZERO_MEMORY 8                      // the same for RtlAllocateHeap
#define PAGE_SHIFT 12                           // a page of memory has 1 << 12 bytes

// ---- text
#define CP_UTF7 65000
#define CP_UTF8 65001

// ---- sockets
#define AF_INET 2
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOL_SOCKET 0xffff
#define SOCKET_ERROR (-1)
#define INVALID_SOCKET 0xffffffff
#define SD_RECEIVE 0                            // shutdown: which direction ends
#define SD_SEND 1
#define SD_BOTH 2
#define FIONBIO ((long)0x8004667e)              // ioctlsocket: with a value that is not 0 the calls do not wait anymore
#define WSAEWOULDBLOCK 10035
#define WSAEINPROGRESS 10036
#define WSAEADDRNOTAVAIL 10049
#define WSAECONNRESET 10054                     // the connection was broken off
#define WSAENOBUFS 10055                        // no memory for it, or too many sockets
#define WSAETIMEDOUT 10060

// ---- sound
#define WAVE_FORMAT_PCM 1                       // the tag of a format: samples as plain numbers

// ---- statuses of the kernel that nxdk's ntstatus.h leaves out
#define STATUS_UNRECOGNIZED_VOLUME 0xc000014f
