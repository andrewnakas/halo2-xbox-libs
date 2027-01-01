// The movie player's own file system. The movie is read through a ring: the reader fills it ahead (movie_file_read_ahead), the
// player empties it (movie_file_read_frame). Begin with movie_file_open, at the end: it fills in the functions of s_movie_io.
// Once lock functions are installed the player locks the file to seek or read from disk. For sequential reads it takes bytes
// from the ring without the lock. If it needs more it takes the lock and checks the ring again. Before movie_open starts the
// helpers there are no lock functions and no other thread to keep away.
// @flags /O2
#include "bink_lib.h"
#include "win32_functions.h"
#include "layout_checks.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

#define k_part_size 0x4000         // bytes that are read ahead at once

// The file system's own part of s_movie_io, its field `system`; the offsets below are those in s_movie_io. Positions count from
// the start of the movie.
typedef struct s_file
{
	void *volatile handle;         // 0x4c
	volatile u32 file_position;    // 0x50: where the file will be read next
	volatile u32 player_position;  // 0x54: what the player gets next; what lies between the two is in the ring
	u8 *volatile read;             // 0x58: where the player reads in the ring
	volatile u32 free;             // 0x5c: free bytes in the ring
	u32 unused_60;
	u8 *volatile start;            // 0x64: the ring
	u8 *volatile end;              // 0x68
	u8 *volatile write;            // 0x6c: where the next part goes
	volatile s32 is_foreign;       // 0x70: the caller has opened the file, and closes it
	volatile u32 first;            // 0x74: where the movie starts in the file
	volatile u32 size;             // 0x78: bytes of the movie
	volatile u32 rate;             // 0x7c: bytes per second of a slower drive that is imitated; 0 = none
	volatile s32 wait;             // 0x80: milliseconds that it still has to wait for that; less than 0 = it is late already, by that much
} s_file;
CHECK_SIZE(s_file, 0x38);

#define FILE(io) ((s_file *)(io)->system)

// Reads `size` bytes at `offset` of the movie straight into `data`; with k_where_it_is, where the last reading ended. This is for
// the header and its tables, before the ring is in use. Returns the number of bytes that were read. If they are fewer than
// wanted, `error` is not set.
// @retail 0x3e8b40
static u32 __stdcall movie_file_read_header(s_movie_io *io, s32 offset, void *data, u32 size)
{
	u32 got, rest;

	if (io->lock != 0)
		io->lock(io);
	if (offset != k_where_it_is && FILE(io)->file_position != offset)
	{
		SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, FILE_BEGIN);
		FILE(io)->file_position = offset;
	}
	ReadFile(FILE(io)->handle, data, size, &got, 0);
	FILE(io)->file_position += got;
	FILE(io)->player_position = FILE(io)->file_position;
	rest = FILE(io)->size - FILE(io)->player_position;
	io->capacity = rest < io->ring_size ? rest : io->ring_size;
	if (io->unlock != 0)
		io->unlock(io);
	return got;
}

// Imitates a slower drive: waits until reading `size` bytes, which began at the time `start`, has taken as long as it would at
// `rate` bytes a second. If it waits too long, or the reading itself took too long, it waits that much less the next time.
// @retail 0x3e8bd0
static void movie_file_slow_down(s_movie_io *io, u32 size, u32 start)
{
	u32 now, before, wanted_time;

	wanted_time = multiply_divide(size, 1000, FILE(io)->rate);
	before = movie_get_time();
	FILE(io)->wait += wanted_time - before + start;
	while (FILE(io)->wait > 0)
	{
		do
			now = movie_get_time();
		while ((s32)(now - before) < FILE(io)->wait);
		FILE(io)->wait = before - now + FILE(io)->wait;
		before = now;
	}
}

// Gives the player `size` bytes at `offset` of the movie; with k_where_it_is, the next ones. As many as possible come out of the
// ring, the rest is read straight from the file. If `offset` is not where the player is, and not in the ring either, the ring is
// emptied. Returns the number of bytes; if they are fewer than wanted, `error` is set. If it was set before, reads nothing and
// returns 0. `frame` is not used.
// @retail 0x3e8c60
static u32 __stdcall movie_file_read_frame(s_movie_io *io, u32 frame, u32 offset, u8 *data, u32 size)
{
	u32 bytes;          // that are skipped, then those that the file gives, then those left of the movie: docs/STEERED.md
	u32 part, to_end, start, time, now;
	s32 locked = 0;
	u32 total = 0;

	if (io->error)
		return 0;
	start = movie_get_time();
	if (offset != k_where_it_is && FILE(io)->player_position != offset)
	{
		locked = 1;
		if (io->lock != 0)
			io->lock(io);
		// the frame does not follow the last one: move on inside the ring, or empty it
		if (offset > FILE(io)->player_position && offset <= FILE(io)->file_position)
		{
			bytes = offset - FILE(io)->player_position;
			FILE(io)->player_position = offset;
			FILE(io)->free += bytes;
			io->used -= bytes;
			FILE(io)->read += bytes;
			if (FILE(io)->read > FILE(io)->end)
				FILE(io)->read -= io->ring_size;
		}
		else
		{
			SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, FILE_BEGIN);
			FILE(io)->file_position = offset;
			FILE(io)->player_position = offset;
			FILE(io)->free = io->ring_size;
			io->used = 0;
			FILE(io)->read = FILE(io)->start;
			FILE(io)->write = FILE(io)->start;
		}
	}
again:      // Check the ring on entry and again after taking the lock.
	// what is in the ring, in two pieces where it ends
	part = io->used;
	if (part != 0)
	{
		if (part > size)
			part = size;
		size -= part;
		total += part;
		FILE(io)->player_position += part;
		to_end = FILE(io)->end - FILE(io)->read;
		if (to_end <= part)
		{
			memcpy(data, FILE(io)->read, to_end);
			data += to_end;
			FILE(io)->read = FILE(io)->start;
			part -= to_end;
			add_to(&io->used, -(s32)to_end);
			add_to(&FILE(io)->free, to_end);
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
	// A copy ending at the ring boundary skips the second piece and checks for bytes still needed.
	if (size != 0)
	{
		if (!locked)
		{
			locked = 1;
			if (io->lock != 0)
				io->lock(io);
			goto again;          // the reader may have brought more in the meantime
		}
		// the rest from the file
		time = movie_get_time();
		ReadFile(FILE(io)->handle, data, size, &bytes, 0);
		if (bytes < size)
			io->error = 1;
		FILE(io)->file_position += bytes;
		FILE(io)->player_position += bytes;
		io->bytes_read += bytes;
		total += bytes;
		if (FILE(io)->rate != 0)
			movie_file_slow_down(io, bytes, time);
		now = movie_get_time();
		io->drive_time += now - time;
		io->frame_time += now - start;
	}
	else
		io->frame_time += movie_get_time() - start;
	// Limit future read-ahead to the bytes left in the movie.
	bytes = FILE(io)->size - FILE(io)->player_position;
	io->capacity = bytes < io->ring_size ? bytes : io->ring_size;
	// no room or no data for another whole part: the ring does not get fuller than it is
	if (io->used + k_part_size > io->capacity)
		io->capacity = io->used;
	if (locked && io->unlock != 0)
		io->unlock(io);
	return total;
}

// Rounds a size for the ring up to whole parts of k_part_size bytes. Returns the result.
// @retail 0x3e8f40
static u32 __stdcall movie_file_round_ring_size(s_movie_io *io, u32 size)
{
	return (size + k_part_size - 1) / k_part_size * k_part_size;
}

// Sets the memory of the ring, which stays the caller's, and its `size` in bytes, which is cut to whole parts; the size of the
// movie in bytes; and the bytes per second of a slower drive that is to be imitated, 0 for none.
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

// Closes the file, unless the caller of movie_file_open had opened it.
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

// Reads the next part of the file (k_part_size bytes) into the ring and returns the number of bytes that were read; if they are
// fewer than a part has, `error` is set. Reads nothing and returns 0 if the ring has no room for a part, if less than a part is left
// in the file (movie_file_read_frame reads that last piece), or if `error` was set before. Returns -1 if somebody else works with the
// file, or if `io` has no try_lock yet.
// @retail 0x3e9000
static u32 __stdcall movie_file_read_ahead(s_movie_io *io)
{
	u32 rest, start, time;
	u32 got = 0;
	s32 player_works = io->player_works;

	if (io->error)
		return 0;
	if (io->try_lock != 0 && io->try_lock(io))
	{
		rest = FILE(io)->size - FILE(io)->file_position;
		if (FILE(io)->free >= k_part_size && rest >= k_part_size)
		{
			start = movie_get_time();
			io->reads_ahead = 1;
			ReadFile(FILE(io)->handle, FILE(io)->write, k_part_size, &got, 0);
			io->reads_ahead = 0;
			if (got < k_part_size)
				io->error = 1;
			io->bytes_read += got;
			FILE(io)->file_position += got;
			FILE(io)->write += got;
			if (FILE(io)->write >= FILE(io)->end)
				FILE(io)->write = FILE(io)->start;
			add_to(&FILE(io)->free, -(s32)got);
			add_to(&io->used, got);
			if (io->used > io->most_used)
				io->most_used = io->used;
			if (FILE(io)->rate != 0)
				movie_file_slow_down(io, got, start);
			time = movie_get_time() - start;
			io->drive_time += time;
			// whether the player worked at the start or works now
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

// Opens the file of a movie and fills in the functions of the file system in `io`. `name` is the file's name; with
// k_movie_name_is_handle it is an open file, in which the movie begins at the current position, and which stays the
// caller's to close. Returns 1, or 0 if the file cannot be opened.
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
			// retry after any open failure, this time allowing other writers
			FILE(io)->handle = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
				FILE_FLAG_SEQUENTIAL_SCAN | FILE_ATTRIBUTE_NORMAL, 0);
			if (FILE(io)->handle == INVALID_HANDLE_VALUE)
				return 0;
		}
	}
	io->read_header = movie_file_read_header;
	io->read_frame = movie_file_read_frame;
	io->round_ring_size = movie_file_round_ring_size;
	io->set_ring = movie_file_set_ring;
	io->read_ahead = movie_file_read_ahead;
	io->close = movie_file_close;
	return 1;
}
