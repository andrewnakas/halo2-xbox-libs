// The console's kernel on a PC: what its files need of each other. Each function of the kernel does what docs/NATIVE_SYSTEM.md says of it, under its public
// name; include/xboxkrnl/xboxkrnl.h declares it.
//
//   main.cpp              the PC's main function
//   start.cpp             switches the console on, and ends a program
//   program_start.cpp     what a program has when it begins: its drives and its heap
//   log.cpp               the log
//   clock.cpp             the time, and what happens while it goes on. Begin with kernel_idle
//   threads.cpp           threads, whose turn it is, and waiting. Begin with give_turn
//   objects.cpp           handles, and what they stand for: events, semaphores, mutexes
//   paths.cpp             which path of the PC a path of the console stands for, and drive letters. Begin with find_place
//   files.cpp             files and folders
//   partitions.cpp        the parts of the disk: how large they are, and how one is emptied
//   memory.cpp            memory in pages, and for the chips
//   game_memory.cpp       the two functions of a game from which all libraries take their memory
//   settings.cpp          what the console knows of its owner, of itself and of the running program
//   title_header.cpp      number and name of a program that does not say them itself
//   texts.cpp             texts, dates and errors
//   not_here.cpp          calls that make no sense on a PC: each says so in the log
//   devices.cpp           the memory of the console, and the network cable
//   short_addresses.cpp   with 64 bits: the numbers of 32 bits for addresses that a chip or a library has to keep in so many
//   system.h, system_on_linux.cpp, system_on_windows.cpp      what the PC's own system has to give
//   texts_on_linux.cpp    two functions that only the C library of Windows has
//
// And four that the made-up console of native/console has as well: deferred_calls.cpp, with the timers, interrupts.cpp, memory.cpp, and kernel.h, which
// declares what is in them. native/build.py names the others that belong to the library libpc.a.
//
// The console has one processor, and the libraries count on that. So each thread of the console is a thread of the PC, but only one of them runs at a time: the
// one that has the turn. It gives the turn away in a wait, and wherever a more important thread can go on. Nothing in this folder needs a lock therefore,
// and none of it may be called from a thread that the PC has started for something else.
#pragma once
#include "kernel.h"
#include "short_addresses.h"
#include "pc.h"
#include "system.h"

// Status numbers of Windows NT that include/xboxkrnl does not have, by their public names
#define STATUS_NO_SUCH_FILE ((DWORD)0xc000000f)
#define STATUS_CONFLICTING_ADDRESSES ((DWORD)0xc0000018)
#define STATUS_DISK_FULL ((DWORD)0xc000007f)
#define STATUS_MEMORY_NOT_ALLOCATED ((DWORD)0xc00000a0)
#define STATUS_DIRECTORY_NOT_EMPTY ((DWORD)0xc0000101)
#define STATUS_NOT_A_DIRECTORY ((DWORD)0xc0000103)
#define STATUS_CANNOT_DELETE ((DWORD)0xc0000121)
#define STATUS_UNRECOGNIZED_VOLUME ((DWORD)0xc000014f)

const int64 k_100ns_per_second = 1000 * k_100ns_per_millisecond;
const int64 k_cluster = 0x4000;   // bytes: in such pieces the disk of the console gives room to files

// ---- clock.cpp

void clock_start();
void clock_tick();                                      // brings KeTickCount up to date
void kernel_idle();                                     // no thread can go on: sleeps until something is due, and does that
void do_due_work();                                     // chips, interrupts and timers do what is due. Called wherever a program may wait without telling the
                                                        // kernel
void do_due_work_now_and_then();                        // the same, but only once in a millisecond: for calls that come very often
extern bool g_does_due_work;                            // do_due_work runs, so no other thread can have the turn

// ---- threads.cpp

const dword k_most_waited_for = 64;                    // objects that one thread can wait for, as many as Windows NT allows
struct s_thread;
void more_important_first();                            // if a more important thread can go on, that one has the turn now
NTSTATUS wait_for(dword count, void *const *objects, bool all, const LARGE_INTEGER *limit);       // until these objects are signaled. limit: 0 = none
dword threads_count();
extern "C" { extern ETHREAD *g_running_thread; }        // the one that has the turn. The libraries read it, too

// ---- objects.cpp

enum e_kind { _kind_event, _kind_semaphore, _kind_mutex, _kind_thread, _kind_file, _kind_link };

struct s_mutex                    // KMUTANT, as far as it is needed here
{
	DISPATCHER_HEADER header;     // SignalState: 1 = free, less = how often the owner has it
	s_thread *owner;
	bool abandoned;               // the owner has ended without giving it back
};

// Makes an object of so many bytes, all 0, that begins with a DISPATCHER_HEADER. Somebody holds it from the start. `end` frees what it has besides, or is 0
void *object_make(e_kind kind, byte type, long state, dword size, void (*end)(void *object) = 0);
void object_hold(void *object);                         // one holder more
void object_release(void *object);                      // one less; without any the object ends
NTSTATUS give_handle(void *object, HANDLE *handle);     // makes a handle, to which the caller hands over its hold. Without a free one it fails and releases the
                                                        // object
void *object_behind(HANDLE handle, e_kind kind);        // returns 0 if the handle stands for nothing, or for something of another kind
void mutexes_abandon(s_thread *owner);                  // the owner ends
void objects_count(dword *handles, dword *objects);

// ---- paths.cpp

const dword k_path_size = 260;    // bytes, of a path of the console and of one of the PC, with the 0 at its end

struct s_place                    // what a path of the console stands for
{
	char console_path[k_path_size];                     // without drive letters
	char path[k_path_size];                             // on the PC
	bool is_partition;                                  // not a file, but the bytes of a whole partition; `path` is a file that has them
	bool is_disc;                                       // it can only be read
};

bool drives_start(const char *folder);                  // returns false if the folders of the drives cannot be made
NTSTATUS find_place(const OBJECT_ATTRIBUTES *attributes, s_place *place);
const s_place *place_behind(HANDLE handle);             // files.cpp: of an open file, folder or partition. Returns 0 if the handle stands for none
bool partition_folder(const char *partition, char *path);         // the folder of a partition such as `\Device\Harddisk0\partition3`. False if it is none
bool partition_file(const char *partition, char *path); // the file with its bytes
NTSTATUS finish_call(IO_STATUS_BLOCK *io, NTSTATUS status, dword information);      // files.cpp: puts both into the record of a call, and returns the status

// ---- memory.cpp

const dword k_console_pages = 64 * 0x100000 / PAGE_SIZE;
extern dword g_most_pages;                              // so many the program may use, k_console_pages at the start. A port may give more
dword pages_left();
bool pages_are_left(dword count);                       // whether there are so many
dword ranges_count();
s_stretch memory_of_ranges();                           // all addresses that ranges can have: with 64 bits each has a short address, see short_addresses.cpp
extern dword g_game_blocks;                             // game_memory.cpp: blocks of XMemAlloc that are in use

// ---- settings.cpp

void settings_start();
void launch_data_start();                               // the page that the program before has left for this one
void launch_data_keep();

// ---- devices.cpp

void devices_start();                                   // the memory of the console is memory_with_numbers of kernel.h
