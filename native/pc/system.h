// What the kernel in this folder asks of the PC's own system. system_on_linux.cpp and system_on_windows.cpp have these functions, each for one system; for
// a third one such a file is written anew, and nothing else in this folder changes.
//
// A time is in units of 100 ns. A path is one of the PC, with / between its parts. No name here is one of the console, because Windows has many of
// those itself, with other parameters.
#pragma once
#include "xl.h"

extern "C"                        // so that a test can put a clock of its own in place of these four: native/pc/tests/clock_of_a_test.cpp
{
	int64 system_time();                                // a clock that only goes forward. Where it began does not matter
	int64 system_date();                                // the date, since 1601, by the time of Greenwich
	void system_sleep(int64 time);                      // the thread that calls this rests for so long, or a little longer. `time` is above 0
	void system_call_each_millisecond(void (*function)());         // from now on, on a thread that only does this
}

// ---- threads. A signal wakes the one thread that waits for it, also if it comes first

struct s_signal;
s_signal *system_signal_make();
void system_signal_free(s_signal *signal);
void system_signal_send(s_signal *signal);
void system_signal_wait(s_signal *signal);

struct s_system_thread;
s_system_thread *system_thread_start(void (*function)(void *), void *parameter, dword stack_size);         // returns 0 if there can be no other thread
void system_thread_join(s_system_thread *thread);        // waits until its function has come back, and forgets the thread

// ---- memory in pages. All sizes are multiples of a page, 4 KB

void *system_memory_reserve(dword size);                // addresses from a multiple of 64 KB on that nobody else gets, and that nobody may use yet. 0 = none
bool system_memory_use(void *address, dword size);      // these pages of them may be used now, and are full of zeros. Returns false if there is no memory
void system_memory_drop(void *address, dword size);     // and now they may not be used anymore

// ---- files and folders

enum e_answer { _answer_good, _answer_missing, _answer_forbidden, _answer_disk_full, _answer_not_empty, _answer_failed };

struct s_entry                    // what is known of a file or a folder
{
	dword attributes;             // the bits of Win32, FILE_ATTRIBUTE_
	int64 size;
	int64 created, used, written; // since 1601
};

void system_whole_path(const char *path, char *whole, dword size);       // the path from the root of the PC's files on, if the system needs that
struct s_system_file;
e_answer system_file_make(const char *path);            // an empty file, where none is
e_answer system_file_open(const char *path, bool to_write, s_system_file **file);
void system_file_close(s_system_file *file);
e_answer system_file_read(s_system_file *file, int64 place, void *data, dword size, dword *moved);         // `moved` is less than `size` only at the end
e_answer system_file_write(s_system_file *file, int64 place, const void *data, dword size);
int64 system_file_size(s_system_file *file);
// Cuts a file off, or puts zeros behind its end. The disk keeps the room for these if it can.
e_answer system_file_set_size(s_system_file *file, int64 size);
e_answer system_file_flush(s_system_file *file);
e_answer system_folder_make(const char *path);
e_answer system_delete(const char *path, bool is_folder);                // a folder has to be empty
bool system_look(const char *path, s_entry *entry);     // returns false if nothing is there
void system_set_attributes(const char *path, dword attributes);         // what the PC cannot keep is left out
void system_set_times(const char *path, const s_entry *entry);          // when it was used and written, and created if the PC can keep that
void system_folder_list(const char *path, void (*tell)(void *context, const char *name), void *context);       // tells each name, in any order
void system_find_name(const char *folder, char *name);  // if the folder has the name only with other capital letters, `name` becomes that one
void system_room(const char *path, int64 *total, int64 *left);           // bytes of the disk on which the path lies

// ---- the network cable: datagrams between two programs on this PC, at 127.0.0.1 and nowhere else

extern "C"                        // for a test, too: native/pc/tests/runs/cable.cpp
{
	bool system_cable_open(word own_port, word other_port);        // returns false if somebody has the port
	void system_cable_send(const void *data, dword size);          // it is lost if nobody listens, as on a cable
	dword system_cable_take(void *data, dword room);    // the next datagram that has come. Returns its size, 0 = there is none
}

void system_noise(void *to, dword size);                // bytes that nobody can guess
