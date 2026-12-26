// The movie player's own file system: reads the movie through a ring buffer that a helper thread fills ahead.
// @flags /O2
#include "bink_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

void *__stdcall CreateFileA(const char *name, u32 access, u32 share, void *security, u32 disposition, u32 flags, void *template_file);
s32 __stdcall ReadFile(void *file, void *data, u32 size, u32 *read, void *overlapped);
u32 __stdcall SetFilePointer(void *file, s32 distance, s32 *high, u32 method);
s32 __stdcall CloseHandle(void *handle);

#define PART 0x4000                // what the helper thread reads at once

typedef struct s_file              // the file system's own part of s_movie_io
{
	void *volatile handle;         // 0x4c
	volatile u32 position;         // 0x50: of the file
	volatile u32 read_position;    // 0x54: of the player
	u8 *volatile read;             // 0x58
	volatile u32 free;             // 0x5c: bytes of the ring
	u32 unknown_60;
	u8 *volatile start;            // 0x64: the ring
	u8 *volatile end;              // 0x68
	u8 *volatile write;            // 0x6c
	volatile s32 foreign;          // 0x70: the caller opened the file
	volatile u32 first;            // 0x74: where the movie starts in the file
	volatile u32 size;             // 0x78
	volatile u32 rate;             // 0x7c: bytes per second of a slower drive, 0 = as fast as possible
	volatile s32 wait;             // 0x80: milliseconds it still has to wait
} s_file;

#define FILE(io) ((s_file *)(io)->unknown_4c)

// a * b / c with 64 bits between
static __inline u32 scale(u32 a, u32 b, u32 c)
{
	__asm
	{
		mov eax, [a]
		mov ecx, [b]
		mul ecx
		mov ecx, [c]
		div ecx
	}
}

// one instruction, because two threads change the same value
static __inline void add_to(volatile u32 *value, u32 amount)
{
	__asm
	{
		mov eax, [value]
		mov edx, [amount]
		add [eax], edx
	}
}

static u32 __stdcall read_header_3e8b40(s_movie_io *io, s32 offset, void *data, u32 size)
{
	u32 got, rest;

	if (io->lock != 0)
		io->lock(io);
	if (offset != -1 && FILE(io)->position != offset)
	{
		SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, 0);
		FILE(io)->position = offset;
	}
	ReadFile(FILE(io)->handle, data, size, &got, 0);
	FILE(io)->position += got;
	FILE(io)->read_position = FILE(io)->position;
	rest = FILE(io)->size - FILE(io)->read_position;
	io->capacity = rest < io->field_3c ? rest : io->field_3c;
	if (io->unlock != 0)
		io->unlock(io);
	return got;
}

// makes a fast drive as slow as the wanted one
static void wait_3e8bd0(s_movie_io *io, u32 size, u32 start)
{
	u32 now, before;

	size = scale(size, 1000, FILE(io)->rate);
	before = function_3e4560();
	FILE(io)->wait += size - before + start;
	while (FILE(io)->wait > 0)
	{
		do
			now = function_3e4560();
		while ((s32)(now - before) < FILE(io)->wait);
		FILE(io)->wait = before - now + FILE(io)->wait;
		before = now;
	}
}

static u32 __stdcall read_frame_3e8c60(s_movie_io *io, u32 frame, u32 offset, u8 *data, u32 size)
{
	u32 got, part, end, start, time, now;
	s32 locked = 0;
	u32 total = 0;

	if (io->error)
		return 0;
	start = function_3e4560();
	if (offset != -1 && FILE(io)->read_position != offset)
	{
		locked = 1;
		if (io->lock != 0)
			io->lock(io);
		if (offset > FILE(io)->read_position && offset <= FILE(io)->position)
		{
			got = offset - FILE(io)->read_position;
			FILE(io)->read_position = offset;
			FILE(io)->free += got;
			io->used -= got;
			FILE(io)->read += got;
			if (FILE(io)->read > FILE(io)->end)
				FILE(io)->read -= io->field_3c;
		}
		else
		{
			SetFilePointer(FILE(io)->handle, FILE(io)->first + offset, 0, 0);
			FILE(io)->position = offset;
			FILE(io)->read_position = offset;
			FILE(io)->free = io->field_3c;
			io->used = 0;
			FILE(io)->read = FILE(io)->start;
			FILE(io)->write = FILE(io)->start;
		}
	}
again:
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
			goto again;
		}
		time = function_3e4560();
		ReadFile(FILE(io)->handle, data, size, &got, 0);
		if (got < size)
			io->error = 1;
		FILE(io)->position += got;
		FILE(io)->read_position += got;
		io->field_24 += got;
		total += got;
		if (FILE(io)->rate != 0)
			wait_3e8bd0(io, got, time);
		now = function_3e4560();
		io->field_2c += now - time;
		io->time_1 += now - start;
	}
	else
		io->time_1 += function_3e4560() - start;
	got = FILE(io)->size - FILE(io)->read_position;
	io->capacity = got < io->field_3c ? got : io->field_3c;
	if (io->used + PART > io->capacity)
		io->capacity = io->used;
	if (locked && io->unlock != 0)
		io->unlock(io);
	return total;
}

static u32 __stdcall buffer_size_3e8f40(s_movie_io *io, u32 size)
{
	return (size + PART - 1) / PART * PART;
}

static void __stdcall set_buffer_3e8f60(s_movie_io *io, u8 *buffer, u32 size, u32 file_size, u32 rate)
{
	if (io->lock != 0)
		io->lock(io);
	size = size / PART * PART;
	FILE(io)->start = buffer;
	FILE(io)->read = buffer;
	FILE(io)->write = buffer;
	FILE(io)->end = buffer + size;
	io->field_3c = size;
	FILE(io)->free = size;
	io->used = 0;
	FILE(io)->size = file_size;
	FILE(io)->rate = rate;
	if (io->unlock != 0)
		io->unlock(io);
}

static void __stdcall close_3e8fc0(s_movie_io *io)
{
	if (io->lock != 0)
		io->lock(io);
	if (!FILE(io)->foreign)
		CloseHandle(FILE(io)->handle);
	if (io->unlock != 0)
		io->unlock(io);
}

// reads the next part into the ring, if there is room; -1: the player reads itself
static u32 __stdcall read_ahead_3e9000(s_movie_io *io)
{
	u32 rest, time;
	u32 got = 0;
	s32 player_works = io->player_works;

	if (io->error)
		return 0;
	if (io->try_lock != 0 && io->try_lock(io))
	{
		rest = FILE(io)->size - FILE(io)->position;
		if (FILE(io)->free >= PART && rest >= PART)
		{
			time = function_3e4560();
			io->reading = 1;
			ReadFile(FILE(io)->handle, FILE(io)->write, PART, &got, 0);
			io->reading = 0;
			if (got < PART)
				io->error = 1;
			io->field_24 += got;
			FILE(io)->position += got;
			FILE(io)->write += got;
			if (FILE(io)->write >= FILE(io)->end)
				FILE(io)->write = FILE(io)->start;
			add_to(&FILE(io)->free, -(s32)got);
			add_to(&io->used, got);
			if (io->used > io->field_40)
				io->field_40 = io->used;
			if (FILE(io)->rate != 0)
				wait_3e8bd0(io, got, time);
			time = function_3e4560() - time;
			io->field_2c += time;
			if (!player_works && !io->player_works)
				io->time_2 += time;
			else
				io->time_3 += time;
		}
		else
			io->capacity = io->used;
		if (io->unlock != 0)
			io->unlock(io);
	}
	else
	{
		if (io->rest != 0)
			io->rest(io);
		got = (u32)-1;
	}
	return got;
}

s32 __stdcall function_3e9190(s_movie_io *io, const char *name, u32 flags)
{
	memset(io, 0, sizeof(*io));
	if (flags & 0x800000)
	{
		FILE(io)->handle = (void *)name;
		FILE(io)->foreign = 1;
		FILE(io)->first = SetFilePointer((void *)name, 0, 0, 1);
	}
	else
	{
		FILE(io)->handle = CreateFileA(name, 0x80000000, 1, 0, 3, 0x8000080, 0);
		if (FILE(io)->handle == (void *)-1)
		{
			FILE(io)->handle = CreateFileA(name, 0x80000000, 3, 0, 3, 0x8000080, 0);
			if (FILE(io)->handle == (void *)-1)
				return 0;
		}
	}
	io->read_header = read_header_3e8b40;
	io->read_frame = (u32 (__stdcall *)(s_movie_io *, u32, u32, void *, u32))read_frame_3e8c60;
	io->buffer_size = buffer_size_3e8f40;
	io->set_buffer = (void (__stdcall *)(s_movie_io *, void *, u32, u32, u32))set_buffer_3e8f60;
	io->read_ahead = read_ahead_3e9000;
	io->close = close_3e8fc0;
	return 1;
}
