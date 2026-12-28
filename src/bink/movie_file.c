// The movie player's own file system: reads the movie through a ring that the reader fills ahead (movie_file_read_ahead) and
// the player empties (movie_file_read_frame). movie_file_open, at the end, begins and fills in the functions of s_movie_io.
// Who has the lock of `io` works with the file itself and may move the ring; taking bytes out of the ring needs no lock.
// @flags /O2
#include "bink_lib.h"
#include "layout_checks.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

void *__stdcall CreateFileA(const char *name, u32 access, u32 share, void *security, u32 disposition, u32 flags, void *template_file);
s32 __stdcall ReadFile(void *file, void *data, u32 size, u32 *read, void *overlapped);
u32 __stdcall SetFilePointer(void *file, s32 distance, s32 *high, u32 method);
s32 __stdcall CloseHandle(void *handle);

#define GENERIC_READ 0x80000000
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_FLAG_SEQUENTIAL_SCAN 0x8000000
#define FILE_BEGIN 0
#define FILE_CURRENT 1

#define k_part_size 0x4000         // what is read ahead at once, in bytes

typedef struct s_file              // the file system's own part of s_movie_io, `system`
{
	void *volatile handle;         // 0x4c
	volatile u32 position;         // 0x50: where the file will be read next, counted from the start of the movie
	volatile u32 read_position;    // 0x54: the same for the player, who comes behind by the bytes in the ring
	u8 *volatile read;             // 0x58: where the player reads in the ring
	volatile u32 free;             // 0x5c: free bytes in the ring
	u32 unknown_60;
	u8 *volatile start;            // 0x64: the ring
	u8 *volatile end;              // 0x68
	u8 *volatile write;            // 0x6c: where the next part goes
	volatile s32 is_foreign;       // 0x70: the caller opened the file
	volatile u32 first;            // 0x74: where the movie starts in the file
	volatile u32 size;             // 0x78: bytes of the movie
	volatile u32 rate;             // 0x7c: bytes per second of a slower drive that is imitated; 0 = none
	volatile s32 wait;             // 0x80: milliseconds that it still has to wait for that; less than 0 = waited too long
} s_file;
CHECK_SIZE(s_file, 0x38);

#define FILE(io) ((s_file *)(io)->system)

// Reads `size` bytes at `offset` of the movie straight into `data`, or where the last reading ended if it is k_where_it_is. For
// the header and its tables, before the ring is in use. Returns the number of bytes that were read; `error` is not set if they
// are fewer.
// @retail 0x3e8b40
static u32 __stdcall movie_file_read_header(s_movie_io *io, s32 offset, void *data, u32 size)
{
	u32 got, rest;

	if (io->lock != 0)
		io->lock(io);
	if (offset != k_where_it_is && FILE(io)->position != offset)
	{
		SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, FILE_BEGIN);
		FILE(io)->position = offset;
	}
	ReadFile(FILE(io)->handle, data, size, &got, 0);
	FILE(io)->position += got;
	FILE(io)->read_position = FILE(io)->position;
	rest = FILE(io)->size - FILE(io)->read_position;
	io->capacity = rest < io->ring_size ? rest : io->ring_size;
	if (io->unlock != 0)
		io->unlock(io);
	return got;
}

// Waits until reading `size` bytes, which began at the time `start`, has taken as long as it would at `rate` bytes a second.
// What it waits too long is taken off the next time.
// @retail 0x3e8bd0
static void movie_file_slow_down(s_movie_io *io, u32 size, u32 start)
{
	u32 now, before;

	size = multiply_divide(size, 1000, FILE(io)->rate);
	before = movie_get_time();
	FILE(io)->wait += size - before + start;
	while (FILE(io)->wait > 0)
	{
		do
			now = movie_get_time();
		while ((s32)(now - before) < FILE(io)->wait);
		FILE(io)->wait = before - now + FILE(io)->wait;
		before = now;
	}
}

// Gives the player `size` bytes at `offset`: out of the ring as far as they are there, the rest straight from the file.
// Another place than the next one empties the ring, unless it is in it already. Returns the number of bytes; if they are
// fewer than wanted, `error` is set. Reads nothing and returns 0 if it was set before. `frame` is not used.
// @retail 0x3e8c60
static u32 __stdcall movie_file_read_frame(s_movie_io *io, u32 frame, u32 offset, u8 *data, u32 size)
{
	u32 got, part, end, start, time, now;
	s32 locked = 0;
	u32 total = 0;

	if (io->error)
		return 0;
	start = movie_get_time();
	if (offset != k_where_it_is && FILE(io)->read_position != offset)
	{
		locked = 1;
		if (io->lock != 0)
			io->lock(io);
		// the frame does not follow the last one: move on inside the ring, or empty it
		if (offset > FILE(io)->read_position && offset <= FILE(io)->position)
		{
			got = offset - FILE(io)->read_position;
			FILE(io)->read_position = offset;
			FILE(io)->free += got;
			io->used -= got;
			FILE(io)->read += got;
			if (FILE(io)->read > FILE(io)->end)
				FILE(io)->read -= io->ring_size;
		}
		else
		{
			SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, FILE_BEGIN);
			FILE(io)->position = offset;
			FILE(io)->read_position = offset;
			FILE(io)->free = io->ring_size;
			io->used = 0;
			FILE(io)->read = FILE(io)->start;
			FILE(io)->write = FILE(io)->start;
		}
	}
again:
	// what is in the ring, in two pieces where it ends
	part = io->used;
	if (part != 0)
	{
		if (part > size)
			part = size;
		size -= part;
		total += part;
		FILE(io)->read_position += part;
		end = FILE(io)->end - FILE(io)->read;
		if (end <= part)
		{
			memcpy(data, FILE(io)->read, end);
			data += end;
			FILE(io)->read = FILE(io)->start;
			part -= end;
			add_to(&io->used, -(s32)end);
			add_to(&FILE(io)->free, end);
			if (part == 0)
				goto copied;
		}
		memcpy(data, FILE(io)->read, part);
		data += part;
		FILE(io)->read += part;
		add_to(&io->used, -(s32)part);
		add_to(&FILE(io)->free, part);
	}
copied:
	if (size != 0)
	{
		if (!locked)
		{
			locked = 1;
			if (io->lock != 0)
				io->lock(io);
			goto again;          // the reader may have brought more in the meantime
		}
		time = movie_get_time();
		ReadFile(FILE(io)->handle, data, size, &got, 0);
		if (got < size)
			io->error = 1;
		FILE(io)->position += got;
		FILE(io)->read_position += got;
		io->bytes_read += got;
		total += got;
		if (FILE(io)->rate != 0)
			movie_file_slow_down(io, got, time);
		now = movie_get_time();
		io->drive_time += now - time;
		io->frame_time += now - start;
	}
	else
		io->frame_time += movie_get_time() - start;
	got = FILE(io)->size - FILE(io)->read_position;
	io->capacity = got < io->ring_size ? got : io->ring_size;
	// no room or no data for another whole part: the ring does not get fuller than it is
	if (io->used + k_part_size > io->capacity)
		io->capacity = io->used;
	if (locked && io->unlock != 0)
		io->unlock(io);
	return total;
}

// Rounds the size of the ring up to whole parts of 16,384 bytes.
// @retail 0x3e8f40
static u32 __stdcall movie_file_round_ring_size(s_movie_io *io, u32 size)
{
	return (size + k_part_size - 1) / k_part_size * k_part_size;
}

// Sets the memory of the ring, the size of the file in bytes, and the rate in bytes per second that a slower drive is imitated
// with, 0 for none. The size of the ring is cut to whole parts; the memory stays the caller's.
// @retail 0x3e8f60
static void __stdcall movie_file_set_ring(s_movie_io *io, u8 *ring, u32 size, u32 file_size, u32 rate)
{
	if (io->lock != 0)
		io->lock(io);
	size = size / k_part_size * k_part_size;
	FILE(io)->start = ring;
	FILE(io)->read = ring;
	FILE(io)->write = ring;
	FILE(io)->end = ring + size;
	io->ring_size = size;
	FILE(io)->free = size;
	io->used = 0;
	FILE(io)->size = file_size;
	FILE(io)->rate = rate;
	if (io->unlock != 0)
		io->unlock(io);
}

// Closes the file, but not one that the game had opened itself.
// @retail 0x3e8fc0
static void __stdcall movie_file_close(s_movie_io *io)
{
	if (io->lock != 0)
		io->lock(io);
	if (!FILE(io)->is_foreign)
		CloseHandle(FILE(io)->handle);
	if (io->unlock != 0)
		io->unlock(io);
}

// Reads the next part of the file into the ring if there is room for it and as much left in the file. Returns the number of
// bytes, 0 if nothing was read or after an error, -1 if somebody else works with the file or if `io` has no try_lock yet. If
// fewer bytes come than a part has, `error` is set.
// @retail 0x3e9000
static u32 __stdcall movie_file_read_ahead(s_movie_io *io)
{
	u32 rest, time;
	u32 got = 0;
	s32 player_works = io->player_works;

	if (io->error)
		return 0;
	if (io->try_lock != 0 && io->try_lock(io))
	{
		rest = FILE(io)->size - FILE(io)->position;
		if (FILE(io)->free >= k_part_size && rest >= k_part_size)
		{
			time = movie_get_time();
			io->reads_ahead = 1;
			ReadFile(FILE(io)->handle, FILE(io)->write, k_part_size, &got, 0);
			io->reads_ahead = 0;
			if (got < k_part_size)
				io->error = 1;
			io->bytes_read += got;
			FILE(io)->position += got;
			FILE(io)->write += got;
			if (FILE(io)->write >= FILE(io)->end)
				FILE(io)->write = FILE(io)->start;
			add_to(&FILE(io)->free, -(s32)got);
			add_to(&io->used, got);
			if (io->used > io->most_used)
				io->most_used = io->used;
			if (FILE(io)->rate != 0)
				movie_file_slow_down(io, got, time);
			time = movie_get_time() - time;
			io->drive_time += time;
			if (!player_works && !io->player_works)
				io->idle_time += time;
			else
				io->busy_time += time;
		}
		else
			io->capacity = io->used;
		if (io->unlock != 0)
			io->unlock(io);
	}
	else
	{
		if (io->yield != 0)
			io->yield(io);
		got = (u32)-1;
	}
	return got;
}

// Opens the file of a movie by its name, or takes an open one (k_movie_name_is_handle) and begins where that stands. Fills in
// the functions of `io`; its `close` closes the file. Returns 0 if the file cannot be opened, else 1.
// @retail 0x3e9190
s32 __stdcall movie_file_open(s_movie_io *io, const char *name, u32 flags)
{
	memset(io, 0, sizeof(*io));
	if (flags & k_movie_name_is_handle)
	{
		FILE(io)->handle = (void *)name;
		FILE(io)->is_foreign = 1;
		FILE(io)->first = SetFilePointer((void *)name, 0, 0, FILE_CURRENT);
	}
	else
	{
		FILE(io)->handle = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
			FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_NORMAL, 0);
		if (FILE(io)->handle == INVALID_HANDLE_VALUE)
		{
			FILE(io)->handle = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
				FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_NORMAL, 0);
			if (FILE(io)->handle == INVALID_HANDLE_VALUE)
				return 0;
		}
	}
	io->read_header = movie_file_read_header;
	io->read_frame = (u32 (__stdcall *)(s_movie_io *, u32, u32, void *, u32))movie_file_read_frame;
	io->round_ring_size = movie_file_round_ring_size;
	io->set_ring = (void (__stdcall *)(s_movie_io *, void *, u32, u32, u32))movie_file_set_ring;
	io->read_ahead = movie_file_read_ahead;
	io->close = movie_file_close;
	return 1;
}
