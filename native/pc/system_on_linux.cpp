// What the kernel asks of Linux: system.h says what each function has to do. The calls for sockets go to Linux directly (syscall), because the network library
// has functions of its own with the names socket, bind and connect, and the linker would take those.
#include "system.h"
#pragma push_macro("long")        // the headers of Linux need that of the compiler: see native/port.h
#undef long
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>
#pragma pop_macro("long")

const int64 k_second = 10000000;
const int64 k_linux_begins = 116444736000000000LL;      // the first of January 1970, from which Linux counts, as a time since 1601

// ---- time

static int64 clock_time(clockid_t clock)
{
	timespec now;
	clock_gettime(clock, &now);
	return now.tv_sec * k_second + now.tv_nsec / 100;
}

static timespec linux_time(int64 time)
{
	timespec result = { (time_t)(time / k_second), (long)(time % k_second * 100) };
	return result;
}

extern "C" int64 system_time() { return clock_time(CLOCK_MONOTONIC); }
extern "C" int64 system_date() { return clock_time(CLOCK_REALTIME) + k_linux_begins; }

extern "C" void system_sleep(int64 time)
{
	timespec pause = linux_time(time);
	nanosleep(&pause, 0);
}

static void *call_each_millisecond(void *function)
{
	for (;;)
	{
		usleep(1000);
		((void (*)())function)();
	}
}

extern "C" void system_call_each_millisecond(void (*function)())
{
	pthread_t thread;
	if (pthread_create(&thread, 0, call_each_millisecond, (void *)function) == 0)
		pthread_detach(thread);
}

// ---- threads

struct s_signal { sem_t semaphore; };

s_signal *system_signal_make()
{
	s_signal *signal = (s_signal *)malloc(sizeof(*signal));
	sem_init(&signal->semaphore, 0, 0);
	return signal;
}

void system_signal_free(s_signal *signal)
{
	sem_destroy(&signal->semaphore);
	free(signal);
}

void system_signal_send(s_signal *signal) { sem_post(&signal->semaphore); }

void system_signal_wait(s_signal *signal)
{
	while (sem_wait(&signal->semaphore) != 0 && errno == EINTR)
		;
}

struct s_system_thread
{
	pthread_t thread;
	void (*function)(void *);
	void *parameter;
};

static void *begin_thread(void *begun)
{
	s_system_thread *thread = (s_system_thread *)begun;
	thread->function(thread->parameter);
	return 0;
}

s_system_thread *system_thread_start(void (*function)(void *), void *parameter, dword stack_size)
{
	s_system_thread *thread = (s_system_thread *)malloc(sizeof(*thread));
	pthread_attr_t attributes;

	thread->function = function;
	thread->parameter = parameter;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, stack_size);
	bool good = pthread_create(&thread->thread, &attributes, begin_thread, thread) == 0;
	pthread_attr_destroy(&attributes);
	if (good)
		return thread;
	free(thread);
	return 0;
}

void system_thread_join(s_system_thread *thread)
{
	pthread_join(thread->thread, 0);
	free(thread);
}

// ---- memory

const int k_new_pages = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;

void *system_memory_reserve(dword size)
{
	const size_t k_unit = 0x10000;                      // Linux gives multiples of 4 KB: so this takes a little more
	void *room = mmap(0, size + k_unit, PROT_NONE, k_new_pages, -1, 0);
	return room != MAP_FAILED ? (void *)(((size_t)room + k_unit - 1) & ~(k_unit - 1)) : 0;
}

bool system_memory_use(void *address, dword size) { return mprotect(address, size, PROT_READ | PROT_WRITE) == 0; }
void system_memory_drop(void *address, dword size) { mmap(address, size, PROT_NONE, k_new_pages | MAP_FIXED, -1, 0); }

// ---- files and folders

static e_answer answer_of(bool good)
{
	if (good)
		return _answer_good;
	switch (errno)
	{
	case ENOENT:
	case ENOTDIR:
		return _answer_missing;
	case EACCES:
	case EPERM:
	case EROFS:
		return _answer_forbidden;
	case ENOSPC:
	case EDQUOT:
		return _answer_disk_full;
	case ENOTEMPTY:
		return _answer_not_empty;
	}
	return _answer_failed;
}

void system_whole_path(const char *path, char *whole, dword size) { snprintf(whole, size, "%s", path); }

struct s_system_file { int number; };

e_answer system_file_make(const char *path)
{
	int number = open(path, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0666);
	if (number >= 0)
		close(number);
	return answer_of(number >= 0);
}

e_answer system_file_open(const char *path, bool to_write, s_system_file **file)
{
	int number = open(path, (to_write ? O_RDWR : O_RDONLY) | O_CLOEXEC);
	if (number >= 0)
	{
		*file = (s_system_file *)malloc(sizeof(**file));
		(*file)->number = number;
	}
	return answer_of(number >= 0);
}

void system_file_close(s_system_file *file)
{
	close(file->number);
	free(file);
}

e_answer system_file_read(s_system_file *file, int64 place, void *data, dword size, dword *moved)
{
	ssize_t count = 0;
	for (*moved = 0; *moved < size; *moved += count)
	{
		count = pread(file->number, (byte *)data + *moved, size - *moved, place + *moved);
		if (count <= 0)
			break;
	}
	return answer_of(count >= 0);
}

e_answer system_file_write(s_system_file *file, int64 place, const void *data, dword size)
{
	for (dword moved = 0; moved < size;)
	{
		ssize_t count = pwrite(file->number, (const byte *)data + moved, size - moved, place + moved);
		if (count <= 0)
			return count < 0 ? answer_of(false) : _answer_disk_full;
		moved += count;
	}
	return _answer_good;
}

int64 system_file_size(s_system_file *file) { return lseek(file->number, 0, SEEK_END); }          // nobody else uses this position

e_answer system_file_set_size(s_system_file *file, int64 size)
{
	const int64 old_size = system_file_size(file);
	const bool grows = size > old_size;

	if (grows && fallocate(file->number, 0, old_size, size - old_size) == 0)
		return _answer_good;
	const e_answer answer = answer_of(false);
	if (grows && answer == _answer_disk_full)
	{
		(void)!ftruncate(file->number, old_size);      // there may have been room for some of it
		return answer;
	}
	return answer_of(ftruncate(file->number, size) == 0);         // it gets shorter, or this disk cannot keep room for a file
}
e_answer system_file_flush(s_system_file *file) { return answer_of(fsync(file->number) == 0); }
e_answer system_folder_make(const char *path) { return answer_of(mkdir(path, 0777) == 0); }
e_answer system_delete(const char *path, bool is_folder) { return answer_of((is_folder ? rmdir(path) : unlink(path)) == 0); }

// Linux has no hidden files and no archive bit. Wine and Samba keep these attributes beside a file, under this name and as a text such as 0x22, and so does
// this. A disk that cannot keep it leaves it out. Whether a file can only be read is among its rights.
const char k_attributes_beside[] = "user.DOSATTRIB";
const dword k_read_only = 1, k_folder = 0x10, k_ordinary = 0x80;

bool system_look(const char *path, s_entry *entry)
{
	struct statx found;
	char beside[16] = "";

	if (statx(AT_FDCWD, path, 0, STATX_BASIC_STATS | STATX_BTIME, &found) != 0)
		return false;
	getxattr(path, k_attributes_beside, beside, sizeof(beside) - 1);
	entry->attributes = strtoul(beside, 0, 16) & ~(k_read_only | k_folder | k_ordinary);
	if (S_ISDIR(found.stx_mode))
		entry->attributes |= k_folder;
	else if (!(found.stx_mode & S_IWUSR))
		entry->attributes |= k_read_only;
	if (entry->attributes == 0)
		entry->attributes = k_ordinary;
	entry->size = S_ISDIR(found.stx_mode) ? 0 : (int64)found.stx_size;
	entry->used = found.stx_atime.tv_sec * k_second + found.stx_atime.tv_nsec / 100 + k_linux_begins;
	entry->written = found.stx_mtime.tv_sec * k_second + found.stx_mtime.tv_nsec / 100 + k_linux_begins;
	entry->created = found.stx_btime.tv_sec * k_second + found.stx_btime.tv_nsec / 100 + k_linux_begins;
	if (!(found.stx_mask & STATX_BTIME))                // this disk does not know when a file was made
		entry->created = entry->written;
	return true;
}

void system_set_attributes(const char *path, dword attributes)
{
	char beside[16];
	struct stat found;

	if (stat(path, &found) != 0)
		return;
	snprintf(beside, sizeof(beside), "0x%x", (unsigned int)(attributes & ~(k_folder | k_ordinary)));
	chmod(path, found.st_mode | S_IWUSR);               // else nothing could be put beside it
	setxattr(path, k_attributes_beside, beside, strlen(beside), 0);
	if (attributes & k_read_only && !(attributes & k_folder))
		chmod(path, found.st_mode & ~(S_IWUSR | S_IWGRP | S_IWOTH));
}

void system_set_times(const char *path, const s_entry *entry)
{
	timespec times[2] = { linux_time(entry->used - k_linux_begins), linux_time(entry->written - k_linux_begins) };
	utimensat(AT_FDCWD, path, times, 0);
}

void system_folder_list(const char *path, void (*tell)(void *context, const char *name), void *context)
{
	DIR *folder = opendir(path);
	if (folder == 0)
		return;
	while (dirent *entry = readdir(folder))
		if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
			tell(context, entry->d_name);
	closedir(folder);
}

static void take_if_alike(void *name, const char *other)
{
	if (strcasecmp((char *)name, other) == 0)
		strcpy((char *)name, other);                    // which is as long
}

void system_find_name(const char *folder, char *name)
{
	int number = open(folder, O_PATH | O_DIRECTORY | O_CLOEXEC);
	if (number >= 0 && faccessat(number, name, F_OK, 0) != 0)
		system_folder_list(folder, take_if_alike, name);
	if (number >= 0)
		close(number);
}

void system_room(const char *path, int64 *total, int64 *left)
{
	struct statvfs room;
	*total = *left = 0;
	if (statvfs(path, &room) == 0)
	{
		*total = (int64)room.f_blocks * room.f_frsize;
		*left = (int64)room.f_bavail * room.f_frsize;
	}
}

// ---- the network cable

static int g_cable = -1;

static sockaddr_in place_on_this_pc(word port)
{
	sockaddr_in place = {};
	place.sin_family = AF_INET;
	place.sin_port = __builtin_bswap16(port);
	place.sin_addr.s_addr = __builtin_bswap32(INADDR_LOOPBACK);          // 127.0.0.1
	return place;
}

bool system_cable_open(word own_port, word other_port)
{
	sockaddr_in own = place_on_this_pc(own_port), other = place_on_this_pc(other_port);

	g_cable = syscall(SYS_socket, AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	// with `connect` only datagrams from the other port come in
	return g_cable >= 0 && syscall(SYS_bind, g_cable, &own, sizeof(own)) == 0 && syscall(SYS_connect, g_cable, &other, sizeof(other)) == 0;
}

void system_cable_send(const void *data, dword size)
{
	if (write(g_cable, data, size) < 0)
		return;                                         // the other program does not run (yet): lost
}

dword system_cable_take(void *data, dword room)
{
	ssize_t size = read(g_cable, data, room);
	return size > 0 ? size : 0;
}

void system_noise(void *to, dword size)
{
	if (getrandom(to, size, 0) != (ssize_t)size)
		abort();                                        // better none than bytes that somebody can guess
}
