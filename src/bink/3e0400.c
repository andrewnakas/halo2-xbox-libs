// The movie player: opening and closing a movie, stepping through its frames, keeping sound and picture together,
// feeding the sound tracks, and copying the picture to a surface.
// @flags /O2 /QIfist
#include "bink_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

typedef struct s_file_header       // 0x2c bytes
{
	u32 marker;                    // 0x0
	u32 size;                      // 0x4
	u32 frame_count;               // 0x8
	u32 largest_frame;             // 0xc
	u32 offset_count;              // 0x10
	u32 width;                     // 0x14
	u32 height;                    // 0x18
	u32 frame_rate;                // 0x1c
	u32 frame_rate_divisor;        // 0x20
	u32 flags;                     // 0x24
	u32 track_count;               // 0x28
} s_file_header;

void __stdcall function_36d220(void *pointer, u32 size);
u32 __stdcall function_36d300(void);
void *__stdcall function_36d310(u32 size);
void __stdcall function_36d390(void *allocate, void *release);
void *__stdcall function_3e4e00(u32 rate, u32 channels, s32 type);
void __stdcall function_3e5030(void *decoder, u8 **data, u32 *size, u8 *in, u8 **in_end);
void __stdcall function_3e5100(void *decoder);
void __stdcall function_3e6a40(void *tables, u32 width);
u32 __stdcall function_3e89b0(void *plane, void *old_plane, void *alpha, void *old_alpha, u8 *mask, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u8 *data, s32 key_frame, void *tables, u32 flags, u32 file_flags);
s32 __stdcall function_3e9190(s_movie_io *io, const char *name, u32 flags);
void __stdcall function_3e92a0(void);
void __stdcall function_3eab30(u32 surface);

typedef void (__stdcall *copy_picture)(u8 *to, u32 x, u32 y, s32 pitch, void *planes, u32 from_x, u32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, void *alpha, u32 flags);
typedef void (__stdcall *copy_blocks)(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
	u32 width, u32 height, u32 plane_width, u32 plane_height, void *alpha, u32 flags);

#define COPY_PICTURE(name) void __stdcall name(u8 *, u32, u32, s32, void *, u32, u32, u32, u32, u32, u32, void *, u32)
#define COPY_BLOCKS(name) void __stdcall name(u8 *, u32, u32, s32, u8 *, u32, void *, u32, u32, u32, u32, u32, u32, void *, u32)
COPY_PICTURE(function_3edb70);
COPY_PICTURE(function_3eef40);
COPY_PICTURE(function_3f0230);
COPY_PICTURE(function_3f1700);
COPY_PICTURE(function_3f2c20);
COPY_PICTURE(function_3f3d10);
COPY_BLOCKS(function_3edbc0);
COPY_BLOCKS(function_3eef90);
COPY_BLOCKS(function_3f0280);
COPY_BLOCKS(function_3f1750);
COPY_BLOCKS(function_3f2c70);
COPY_BLOCKS(function_3f3d90);

// the last error, and what the next movie is opened with (-1: nothing was set)
static u32 data_4848c8;            // frame rate: divisor
static char data_4848d0[256];
static sound_system data_56cfa0;
static sound_open data_56cfa4;
static s32 data_56cfa8;            // open sound tracks
static s_thread *data_56cfac;      // reads files
static s_thread *data_56cfb0;      // feeds the sound
static u32 data_56cfb4 = 0xffffffff;   // frame rate
static u32 data_56cfb8 = 0xffffffff;   // buffer size
static u32 data_56cfbc = 0xffffffff;   // simulated read rate
static u32 data_56cfc0 = 1;        // sound tracks
static u32 data_56cfc4[8];
static open_file data_56cfe4;

#define ALWAYS -1
#define OFFSET(movie, index) ((movie)->offsets[index] & ~1)
#define BUFFER_PERCENT(movie) (((movie)->io.used + 1) * 100 / ((movie)->io.capacity + 1))
#define TRACK_RATE(type) ((type) & 0xffff)
#define TRACK_BITS(type) (((((type) >> 30) & 1) + 1) << 3)
#define TRACK_CHANNELS(type) ((((type) >> 29) & 1) + 1)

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

// (a * b) >> bits
static __inline u32 scale_shift(u32 a, u32 b, u32 bits)
{
	__asm
	{
		mov eax, [a]
		mov ecx, [b]
		mul ecx
		mov ecx, [bits]
		shrd eax, edx, cl
	}
}

// one instruction, because the sound thread changes the same value
static __inline void add_to(u32 *value, u32 amount)
{
	__asm
	{
		mov eax, [value]
		mov edx, [amount]
		add [eax], edx
	}
}

static void *allocate_3e0400(s_movie *movie, u32 size)
{
	movie->memory += function_36d300() + size;
	return function_36d310(size);
}

void __stdcall function_3e0420(const char *text)
{
	char *to = data_4848d0;

	for (;;)
	{
		*to = *text;
		if (*text == 0)
			break;
		to++;
		text++;
	}
}

// chooses the sound system; fails while tracks of another one are open
__forceinline s32 __stdcall function_3e0450(sound_system system, void *parameter)
{
	sound_open open;

	if (system == 0)
		return 0;
	if (data_56cfa0 != 0)
	{
		if (data_56cfa0 != system)
		{
			if (data_56cfa8 != 0)
				return 0;
			data_56cfa0 = system;
		}
	}
	else
		data_56cfa0 = system;
	open = data_56cfa0(parameter);
	if (open != 0)
		data_56cfa4 = open;
	return data_56cfa4 != 0;
}

// fills the start of an empty ring with silence; returns its milliseconds
static u32 add_silence_3e04a0(s_sound *sound)
{
	u32 size, time, part;
	u8 *read;

	if (sound->filled < sound->first_size)
	{
		size = sound->first_size - sound->filled;
		time = size * 1000 / (sound->channels * sound->bits * sound->rate / 8);
		sound->read -= size;
		if (sound->read < sound->data)
		{
			part = sound->data - sound->read;
			sound->read = sound->read + sound->size;
			memset(sound->data, 0, size - part);
			memset(sound->read, 0, part);
		}
		else
			memset(sound->read, 0, size);
		sound->filled += size;
		return time;
	}
	return 0;
}

static __inline u8 *copy_as_8_bits(const u16 *from, u8 *to, u32 size)
{
	size >>= 1;
	while (size)
	{
		*to++ = (u8)((*from++ >> 8) + 128);
		size--;
	}
	return to;
}

// moves decoded sound into the sound system, as much as it takes
static void feed_sounds_3e0530(s_movie *movie)
{
	u32 i, size, end;
	u8 *to;

	if (movie->sounds[movie->sound_count - 1].ready == 0)
		return;
	if (!function_3e4180(data_56cfb0, &movie->sound_item))
		return;
	for (i = 0; i < movie->sound_count; i++)
	{
		while (movie->sounds[i].ready(&movie->sounds[i]))
		{
			if (movie->sounds[i].filled <= movie->sounds[i].best_size
				&& ((s32)movie->frame <= movie->sounds[i].first_frame || movie->sounds[i].filled == 0))
				break;
			if (!movie->sounds[i].lock(&movie->sounds[i], &to, &size))
				break;
			if (movie->sounds[i].to_8_bits)
				size *= 2;
			if (size > movie->sounds[i].filled)
				size = movie->sounds[i].filled;
			if ((s32)movie->frame <= movie->sounds[i].first_frame)
				size &= movie->sounds[i].size_mask << movie->sounds[i].to_8_bits;
			movie->sounds[i].filled -= size;
			end = movie->sounds[i].data_end - movie->sounds[i].read;
			if (end < size)
			{
				if (end != 0)
				{
					if (movie->sounds[i].to_8_bits)
						to = copy_as_8_bits((const u16 *)movie->sounds[i].read, to, end);
					else
					{
						memcpy(to, movie->sounds[i].read, end);
						to += end;
					}
				}
				if (movie->sounds[i].to_8_bits)
					copy_as_8_bits((const u16 *)movie->sounds[i].data, to, size - end);
				else
					memcpy(to, movie->sounds[i].data, size - end);
				movie->sounds[i].read = movie->sounds[i].data - end + size;
			}
			else
			{
				if (movie->sounds[i].to_8_bits)
					copy_as_8_bits((const u16 *)movie->sounds[i].read, to, size);
				else
					memcpy(to, movie->sounds[i].read, size);
				movie->sounds[i].read += size;
			}
			if (movie->sounds[i].to_8_bits)
				size >>= 1;
			movie->sounds[i].unlock(&movie->sounds[i], size);
		}
	}
	function_3e4240(data_56cfb0, &movie->sound_item);
}

static void start_sync_3e07f0(s_movie *movie)
{
	if (movie->sync_time == 0)
	{
		movie->sync_time = function_3e4560();
		movie->sync_frame = movie->played - 1;
	}
}

static __inline u32 frame_start(u32 offset)
{
	u32 key = offset & 1;

	return offset ^ key;
}

// gets the data of a frame (1 = the first)
static void go_to_frame_3e0820(s_movie *movie, u32 frame)
{
	u32 time;

	if (frame != 0)
		frame--;
	movie->skip = 0;
	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	movie->last_frame = movie->frame;
	if (frame == 0)
	{
		time = function_3e4560();
		if (movie->resync_time == 0)
			movie->resync_time = time;
		if (time - movie->resync_time > 300000)
		{
			movie->resync_time = time;
			movie->resync = 1;
		}
	}
	if (movie->preloaded != 0)
		movie->frame_data = OFFSET(movie, frame) - OFFSET(movie, 0) + movie->preloaded;
	else
		movie->io.read_frame(&movie->io, frame, OFFSET(movie, frame), movie->frame_data, OFFSET(movie, frame + 1) - frame_start(movie->offsets[frame]));
	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	movie->frame = frame + 1;
}

// the most bytes that a second of the movie needs, its first frame, and whether all frames are key frames
static u32 largest_second_3e0900(const u32 *offsets, s32 frames, s32 second, u32 *frame, s32 *all_keys)
{
	u32 most = 0;
	u32 at = 0;
	s32 keys = 1;
	s32 i;

	for (i = 0; i < frames - second; i++)
	{
		if (offsets[i + second] - offsets[i] > most)
		{
			most = offsets[i + second] - offsets[i];
			at = i;
		}
	}
	if (most == 0)
		most = scale(offsets[frames] - offsets[0], second, frames);
	for (i = 0; i < frames; i++)
	{
		if (!(offsets[i] & 1))
		{
			keys = 0;
			break;
		}
	}
	*all_keys = keys;
	*frame = at;
	return most;
}

#define MOVIE_OF_IO_ITEM(item) ((s_movie *)((u8 *)(item) - 0x20c))
#define MOVIE_OF_SOUND_ITEM(item) ((s_movie *)((u8 *)(item) - 0x354))

static u32 __stdcall reading_urgency_3e09b0(s_thread_item *item, u32 round)
{
	u32 percent = BUFFER_PERCENT(MOVIE_OF_IO_ITEM(item));

	if (percent < 50)
		return 0xffffffff - percent;
	if (MOVIE_OF_IO_ITEM(item)->io_round != round)
		return 0x80000000 - MOVIE_OF_IO_ITEM(item)->io_round;
	return 0;
}

static void __stdcall read_ahead_3e0a00(s_thread_item *item, u32 round)
{
	MOVIE_OF_IO_ITEM(item)->io.read_ahead(&MOVIE_OF_IO_ITEM(item)->io);
	MOVIE_OF_IO_ITEM(item)->io_round = round;
}

static void __stdcall lock_reading_3e0a20(s_movie_io *io)
{
	function_3e41b0(data_56cfac, &io->item);
}

static s32 __stdcall try_lock_reading_3e0a40(s_movie_io *io)
{
	return function_3e4180(data_56cfac, &io->item);
}

static void __stdcall unlock_reading_3e0a60(s_movie_io *io)
{
	function_3e4240(data_56cfac, &io->item);
}

static void __stdcall rest_3e0a80(s_movie_io *io)
{
	function_3e4300();
}

static u32 __stdcall sound_urgency_3e0a90(s_thread_item *item, u32 round)
{
	if (MOVIE_OF_SOUND_ITEM(item)->sound_round != round)
		return 0xffffffff - MOVIE_OF_SOUND_ITEM(item)->sound_round;
	return 0;
}

static void __stdcall feed_sounds_3e0ab0(s_thread_item *item, u32 round)
{
	s_movie *movie = MOVIE_OF_SOUND_ITEM(item);

	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	movie->sound_round = round;
}

s_movie *__stdcall function_3e0af0(const char *name, u32 flags)
{
	s_file_header header;
	s_movie local;
	s_movie *movie;
	open_file open = function_3e9190;
	u32 in_memory, i, j, count, rate, size, simulate, n;
	s32 all_keys;

	if (!(flags & 0x4000))
	{
		data_56cfc0 = 1;
		data_56cfc4[0] = 0;
	}
	memset(&local, 0, sizeof(local));
	local.open_time = function_3e4560();
	data_4848d0[0] = 0;
	in_memory = flags & 0x4000000;
	if (in_memory)
		header = *(const s_file_header *)name;
	else
	{
		if ((flags & 0x2000000) && data_56cfe4 != 0)
			open = data_56cfe4;
		data_56cfe4 = 0;
		if (!open(&local.io, name, flags))
		{
			if (data_4848d0[0] == 0)
				function_3e0420("Error opening file.");
			return 0;
		}
		local.io.read_header(&local.io, 0, &header, sizeof(header));
	}
	if (header.marker != 'fKIB' && header.marker != 'gKIB' && header.marker != 'hKIB' && header.marker != 'iKIB')
	{
		function_3e0420("Not a Bink file.");
		goto failed;
	}
	if (header.frame_count == 0)
	{
		function_3e0420("The file doesn't contain any compressed frames yet.");
		goto failed;
	}

	local.color_width = ((header.width + 1) / 2 + 7) & ~7;
	local.plane_width = ((header.width + 1) / 2 + 7 & ~7) * 2;
	local.width = header.width;
	local.color_height = ((header.height + 1) / 2 + 7) & ~7;
	local.height = header.height;
	local.picture_width = header.width;
	local.picture_height = header.height;
	local.file_flags = header.flags;
	local.mask_pitch = local.color_width * 2 / 16;
	local.plane_height = ((header.height + 1) / 2 + 7 & ~7) * 2;
	local.flags = ((header.flags & 0x20000) | flags) & 0x8fffffff;
	if (!(header.flags & 0x100000))
		local.flags &= ~0x100000;
	if ((flags & 0x70000000) != 0x70000000)
	{
		if ((flags & 0x70000000) != 0)
			local.flags |= flags & 0x70000000;
		else
			local.flags |= header.flags & 0x70000000;
		switch (local.flags & 0x70000000)
		{
		case 0x10000000:
		case 0x20000000:
			local.height = header.height * 2;
			break;
		case 0x30000000:
			local.width = header.width * 2;
			break;
		case 0x40000000:
		case 0x50000000:
			local.width = header.width * 2;
			local.height = header.height * 2;
			break;
		}
	}
	if (header.marker == 'fKIB' || header.marker == 'gKIB')
		local.flags |= 0x18000;
	else if (header.marker == 'hKIB')
		local.flags |= 0x8000;
	local.frame_count = header.frame_count;
	local.offset_count = header.offset_count;
	if ((flags & 0x1000) && data_56cfb4 != ALWAYS)
	{
		local.frame_rate = data_56cfb4;
		local.frame_rate_divisor = data_4848c8;
		data_56cfb4 = ALWAYS;
	}
	else
	{
		local.frame_rate = header.frame_rate;
		local.frame_rate_divisor = header.frame_rate_divisor;
	}
	local.file_size = header.size;
	local.track_count = header.track_count;
	local.largest_frame = header.largest_frame;
	local.file_rate = header.frame_rate;
	local.file_rate_divisor = header.frame_rate_divisor;
	local.mask_size = local.color_width * 2 / 16 * (local.color_height * 2) / 16;
	local.many_blocks = local.mask_pitch * local.plane_height / 64;
	local.history_count = (header.frame_rate + header.frame_rate_divisor / 2) / header.frame_rate_divisor;
	if (local.history_count == 0)
		local.history_count = 1;

	function_36d220(&local.mask, local.mask_size + 16);
	function_36d220(&local.frame_times, local.history_count * 4);
	function_36d220(&local.sound_times, local.history_count * 4);
	function_36d220(&local.video_times, local.history_count * 4);
	function_36d220(&local.blit_times, local.history_count * 4);
	function_36d220(&local.read_times, local.history_count * 4);
	function_36d220(&local.read_times_2, local.history_count * 4);
	function_36d220(&local.read_times_3, local.history_count * 4);
	function_36d220(&local.sounds, (data_56cfc0 ? data_56cfc0 : 1) * sizeof(s_sound));
	function_36d220(&local.track_indices, data_56cfc0 * 4);
	function_3e6a40(local.tables, local.plane_width);
	function_36d220(&local.tables[0], (u32)local.tables[0]);
	function_36d220(&local.tables[1], (u32)local.tables[1]);
	function_36d220(&local.tables[2], (u32)local.tables[2]);
	function_36d220(&local.tables[3], (u32)local.tables[3]);
	function_36d220(&local.tables[4], (u32)local.tables[4]);
	function_36d220(&local.tables[5], (u32)local.tables[5]);
	function_36d220(&local.tables[6], (u32)local.tables[6]);
	function_36d220(&local.tables[7], (u32)local.tables[7]);
	function_36d220(&local.tables[8], (u32)local.tables[8]);
	if (!in_memory)
	{
		function_36d220(&local.offsets, local.offset_count * 4 + 4);
		function_36d220(&local.track_sizes, local.track_count * 4);
		function_36d220(&local.track_types, local.track_count * 4);
		function_36d220(&local.track_ids, local.track_count * 4);
	}
	movie = (s_movie *)allocate_3e0400(&local, sizeof(s_movie));
	if (movie == 0)
	{
no_memory:
		function_3e0420("Out of memory.");
failed:
		if (!(flags & 0x4000000))
			local.io.close(&local.io);
		return 0;
	}

	*movie = local;
	movie->io.movie = movie;
	movie->sound_times[0] = 0;
	movie->video_times[0] = 0;
	movie->blit_times[0] = 0;
	movie->read_times[0] = 0;
	movie->read_times_2[0] = 0;
	movie->read_times_3[0] = 0;
	if (in_memory)
	{
		movie->track_sizes = (u32 *)(name + sizeof(s_file_header));
		movie->track_types = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 4);
		movie->track_ids = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 8);
		movie->offsets = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 12);
	}
	else
	{
		movie->io.read_header(&movie->io, -1, movie->track_sizes, movie->track_count * 4);
		movie->io.read_header(&movie->io, -1, movie->track_types, movie->track_count * 4);
		movie->io.read_header(&movie->io, -1, movie->track_ids, movie->track_count * 4);
		movie->io.read_header(&movie->io, -1, movie->offsets, movie->offset_count * 4 + 4);
	}
	movie->second_size = largest_second_3e0900(movie->offsets, movie->frame_count, movie->history_count, &movie->second_frame, &all_keys);
	if (movie->flags & 0x100000)
	{
		function_36d220(&movie->alpha_planes[0], movie->plane_height * movie->plane_width);
		if (!all_keys)
			function_36d220(&movie->alpha_planes[1], movie->plane_height * movie->plane_width);
	}
	if (!all_keys)
		function_36d220(&movie->planes[1], movie->plane_height * movie->plane_width + movie->color_height * movie->color_width * 2);
	movie->planes[0] = allocate_3e0400(movie, movie->plane_height * movie->plane_width + movie->color_height * movie->color_width * 2);
	if (movie->planes[0] == 0)
	{
		function_36d420(movie);
		goto no_memory;
	}
	if (all_keys)
	{
		movie->planes[1] = movie->planes[0];
		movie->alpha_planes[1] = movie->alpha_planes[0];
	}
	if ((flags & 0x1000000) && data_56cfb8 != ALWAYS)
	{
		movie->io_buffer_size = data_56cfb8;
		data_56cfb8 = ALWAYS;
	}
	else
		movie->io_buffer_size = movie->second_size;
	if ((flags & 0x400000) && data_56cfbc != ALWAYS)
	{
		simulate = data_56cfbc;
		data_56cfbc = ALWAYS;
	}
	else
		simulate = 0;
	if (in_memory)
		movie->preloaded = (u8 *)name + OFFSET(movie, 0);
	else
	{
		movie->io_buffer_size = movie->io.buffer_size(&movie->io, movie->io_buffer_size);
		if (movie->io_buffer_size >= movie->file_size * 9 / 10)
		{
			flags |= 0x2000;
			movie->flags |= 0x2000;
		}
		if (flags & 0x2000)
		{
			size = movie->file_size - OFFSET(movie, 0) + 8;
			movie->preloaded = (u8 *)allocate_3e0400(movie, size);
			if (movie->preloaded == 0)
			{
				function_36d420(local.planes[0]);
				function_36d420(movie);
				goto no_memory;
			}
			movie->io.set_buffer(&movie->io, 0, 0, movie->file_size + 8, simulate);
			movie->io.read_frame(&movie->io, 0, OFFSET(movie, 0), movie->preloaded, size);
			movie->io.close(&movie->io);
			movie->io.time_1 = 0;
		}
		else
		{
			function_36d220(&movie->frame_data, movie->largest_frame);
			movie->io_buffer = allocate_3e0400(movie, movie->io_buffer_size);
			if (movie->io_buffer == 0)
				movie->io_buffer_size = 0;
			movie->io.set_buffer(&movie->io, movie->io_buffer, movie->io_buffer_size, movie->file_size + 8, simulate);
		}
	}

	movie->mask[movie->mask_size] = 0;
	movie->frame = 0xffffffff;
	if (movie->frame_rate != 0)
		movie->two_frames = scale(2000, movie->frame_rate_divisor, movie->frame_rate);
	else
		movie->two_frames = 2000;
	movie->video_on = 1;
	go_to_frame_3e0820(movie, 1);
	movie->open_time = function_3e4560() - movie->open_time;
	movie->sounds[0].speed = 0x10000;
	movie->sound_count = 0;
	if (movie->track_count != 0 && data_56cfc0 != 0)
	{
		for (i = 0; i < data_56cfc0; i++)
		{
			for (j = 0; (s32)j < movie->track_count; j++)
			{
				if (movie->track_ids[j] == data_56cfc4[i])
				{
					movie->track_indices[movie->sound_count] = j;
					movie->sound_count++;
					break;
				}
			}
		}
	}
	data_56cfc4[0] = 0;
	data_56cfc0 = 1;
	for (n = 0; n < movie->sound_count;)
	{
		movie->sounds[n].data = 0;
		if (movie->track_types[movie->track_indices[n]] & 0x90000000)
		{
			if (data_56cfa4 == 0)
				function_3e0450(function_3e3c90, 0);
			if (data_56cfa4 != 0)
			{
				rate = TRACK_RATE(movie->track_types[movie->track_indices[n]]);
				if (local.frame_rate != 0 && local.frame_rate_divisor != 0)
					rate = (u32)((float)(s32)rate * (s32)local.file_rate_divisor * (s32)local.frame_rate
						/ ((float)(s32)local.file_rate * (s32)local.frame_rate_divisor));
				if (data_56cfa4(&movie->sounds[n], rate, TRACK_BITS(movie->track_types[movie->track_indices[n]]),
					TRACK_CHANNELS(movie->track_types[movie->track_indices[n]]), movie->flags, movie))
				{
					if (movie->sounds[n].size_mask == 0)
						movie->sounds[n].size_mask = 0xffffffff;
					movie->sounds[n].size = (movie->track_sizes[movie->track_indices[n]] + 255) & ~255;
					movie->sounds[n].data = (u8 *)allocate_3e0400(movie, movie->sounds[n].size);
					if (movie->sounds[n].data == 0)
						movie->sounds[n].close(&movie->sounds[n]);
					else
					{
						data_56cfa8++;
						movie->sounds[n].to_8_bits = TRACK_BITS(movie->track_types[movie->track_indices[n]]) == 8;
						movie->sounds[n].data_end = movie->sounds[n].data + movie->sounds[n].size;
						movie->sounds[n].write = movie->sounds[n].data;
						movie->sounds[n].read = movie->sounds[n].data;
						movie->sounds[n].first_size = scale(rate * TRACK_CHANNELS(movie->track_types[movie->track_indices[n]]) * 2,
							750 - movie->sounds[n].latency, 1000) & ~3;
						if (movie->sounds[n].first_size > movie->sounds[n].size)
							movie->sounds[n].first_size = movie->sounds[n].size;
						movie->sounds[n].decoder = function_3e4e00(TRACK_RATE(movie->track_types[movie->track_indices[n]]),
							TRACK_CHANNELS(movie->track_types[movie->track_indices[n]]),
							!(movie->track_types[movie->track_indices[n]] & 0x80000000) && (movie->track_types[movie->track_indices[n]] & 0x10000000));
						movie->sounds[n].first_frame = movie->frame_count - movie->file_rate * 3 / (movie->file_rate_divisor * 4);
						movie->sounds[n].filled = 0;
					}
				}
			}
		}
		if (movie->sounds[n].speed == 0)
			movie->sounds[n].speed = 0x10000;
		if (movie->sounds[n].data == 0)
		{
			movie->sound_count--;
			memcpy(&movie->track_indices[n], &movie->track_indices[n + 1], (movie->sound_count - n) * 4);
		}
		else
			n++;
	}
	if (movie->sound_count != 0)
	{
		movie->sound_on = 1;
		if (movie->sounds[0].no_thread == 0)
		{
			if (data_56cfb0 == 0)
			{
				data_56cfb0 = function_3e3ef0(-13);
				function_3e40d0(data_56cfb0);
			}
			function_3e3fa0(data_56cfb0, &movie->sound_item, sound_urgency_3e0a90, feed_sounds_3e0ab0);
		}
	}
	if (!(movie->flags & 0x8000000) && movie->preloaded == 0)
	{
		if (data_56cfac == 0)
		{
			data_56cfac = function_3e3ef0(5);
			function_3e40d0(data_56cfac);
		}
		function_3e3fa0(data_56cfac, &movie->io.item, reading_urgency_3e09b0, read_ahead_3e0a00);
	}
	movie->io.unlock = unlock_reading_3e0a60;
	movie->io.lock = lock_reading_3e0a20;
	movie->io.try_lock = try_lock_reading_3e0a40;
	movie->io.rest = rest_3e0a80;
	if (movie->preloaded == 0 && !(flags & 0x200000))
	{
		while (movie->io.read_ahead(&movie->io))
			;
	}
	return movie;
}

// reads some more of the file while there is time
static __forceinline void read_more(s_movie *movie)
{
	if (movie->preloaded == 0 && movie->io.reading == 0)
	{
		if (BUFFER_PERCENT(movie) < 75)
		{
			if (function_3e4180(data_56cfac, &movie->io.item))
			{
				movie->io.read_ahead(&movie->io);
				function_3e4240(data_56cfac, &movie->io.item);
			}
			else if (!(movie->flags & 0x8000000))
				function_3e4300();
		}
	}
}

#define PICTURE(copy) copy(to, x, y, pitch, movie->planes[movie->plane], from_x, from_y, width, height, \
	movie->plane_width, movie->plane_height, movie->alpha_planes[movie->plane], flags)
#define BLOCKS(copy) copy(to, x, y, pitch, movie->mask, movie->mask_pitch, movie->planes[movie->plane], from_x, from_y, width, height, \
	movie->plane_width, movie->plane_height, movie->alpha_planes[movie->plane], flags)

// copies a part of the picture; does nothing and returns 1 when the picture is too late
s32 __stdcall function_3e1a10(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 from_x, u32 from_y, u32 width, u32 height, u32 flags)
{
	s32 late = 0;
	s32 whole;
	u32 surface, now, due, time;

	if (movie == 0)
		return 0;
	if (to == 0)
		return 0;
	from_x = scale(from_x, movie->picture_width, movie->width);
	width = scale(width, movie->picture_width, movie->width);
	from_y = scale(from_y, movie->picture_height, movie->height);
	height = scale(height, movie->picture_height, movie->height);
	if (from_x >= movie->picture_width)
		from_x = movie->picture_width;
	if (from_y >= movie->picture_height)
		from_y = movie->picture_height;
	if (from_x + width > movie->picture_width)
		width = movie->picture_width - from_x;
	if (from_y + height > movie->picture_height)
		height = movie->picture_height - from_y;
	if (width == 0 || height == 0 || movie->skip)
		return movie->skip;
	flags |= movie->flags & 0x70030000;
	movie->io.player_works = 1;
	if (movie->alpha_planes[0] == 0)
		flags &= ~0x800;
	surface = flags & 15;
	function_3eab30(surface);
	if (pitch < 0)
	{
		to -= (to_height - y - 1) * pitch;
		y = 0;
	}
	if (movie->sound_count != 0 && movie->frame_rate != 0 && movie->paused == 0)
	{
		start_sync_3e07f0(movie);
		now = function_3e4560();
		due = scale((movie->played - movie->sync_frame) * 1000, movie->frame_rate_divisor, movie->frame_rate);
		due = scale_shift(due, movie->sounds[0].speed, 16);
		time = now - movie->delay - movie->sync_time;
		if (time >= due)
		{
			time -= due;
			if (time > movie->two_frames)
			{
				movie->late_count++;
				if (movie->late_count > 3)
					movie->late_count = 0;
				else if (!(flags & 0x80000) && !(movie->flags & 0x80000))
				{
					movie->skip = 1;
					movie->mask_kept = 1;
					movie->skip_count++;
					movie->io.player_works = 0;
					return 1;
				}
				else
					late = 1;
			}
			else
			{
				movie->late_count = 0;
				goto on_time;
			}
		}
		else
		{
on_time:
			movie->mask_kept = 0;
		}
	}
	read_more(movie);
	movie->blit_flags = flags;
	whole = (flags & 0x80000000) || movie->changed_blocks < movie->many_blocks;
	if (whole)
	{
		switch (surface)
		{
		case 5:
			if (movie->alpha_planes[0] != 0)
			{
				PICTURE(function_3eef40);
				break;
			}
		case 3:
			PICTURE(function_3edb70);
			break;
		case 8:
			if (movie->alpha_planes[0] != 0)
			{
				PICTURE(function_3f2c20);
				break;
			}
			goto picture_16;
		case 7:
			if (movie->alpha_planes[0] != 0)
			{
				PICTURE(function_3f1700);
				break;
			}
		case 9:
		case 10:
		case 11:
		case 12:
picture_16:
			PICTURE(function_3f0230);
			break;
		case 13:
			PICTURE(function_3f3d10);
			break;
		}
	}
	else
	{
		switch (surface)
		{
		case 5:
			if (movie->alpha_planes[0] != 0)
			{
				BLOCKS(function_3eef90);
				break;
			}
		case 3:
			BLOCKS(function_3edbc0);
			break;
		case 8:
			if (movie->alpha_planes[0] != 0)
			{
				BLOCKS(function_3f2c70);
				break;
			}
			goto blocks_16;
		case 7:
			if (movie->alpha_planes[0] != 0)
			{
				BLOCKS(function_3f1750);
				break;
			}
		case 9:
		case 10:
		case 11:
		case 12:
blocks_16:
			BLOCKS(function_3f0280);
			break;
		case 13:
			BLOCKS(function_3f3d90);
			break;
		}
	}
	movie->io.player_works = 0;
	return late;
}

// remembers the two slowest frames
static void end_frame_3e22d0(s_movie *movie, u32 time)
{
	if (movie->whole_time != 0)
	{
		time -= movie->whole_time;
		movie->whole_time = 0;
		if (time > movie->slowest)
		{
			movie->slowest_2 = movie->slowest;
			movie->slowest_2_frame = movie->slowest_frame;
			movie->slowest = time;
			movie->slowest_frame = movie->frame;
		}
		else if (time > movie->slowest_2)
		{
			movie->slowest_2 = time;
			movie->slowest_2_frame = movie->frame;
		}
	}
}

// returns 1 while it is too early for the next frame
s32 __stdcall function_3e2330(s_movie *movie)
{
	u32 sync, now;
	s32 due, time;

	if (movie == 0)
		return 0;
	if ((movie->played == 0 && movie->paused == 0) || movie->error)
		return 0;
	sync = movie->sync_time;
	if (sync == 0)
	{
		start_sync_3e07f0(movie);
		sync = movie->sync_time;
	}
	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	now = function_3e4560();
	if (movie->decoded_time != 0)
	{
		movie->blit_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	end_frame_3e22d0(movie, now);
	if (movie->paused == 0 && (movie->sound_count == 0 || movie->sound_on))
	{
		if (movie->frame_rate == 0)
			return 0;
		due = scale((movie->played - movie->sync_frame) * 1000, movie->frame_rate_divisor, movie->frame_rate);
		due = scale_shift(due, movie->sounds[0].speed, 16);
		time = now - movie->delay - sync;
		if (time >= due)
		{
			time -= due;
			if (time > (s32)movie->two_frames)
			{
				if (movie->sound_count == 0)
				{
					movie->sync_time = now;
					movie->sync_frame = movie->played - 1;
				}
				else
				{
					movie->delay = time;
					movie->delay_step = scale(movie->delay, movie->frame_rate_divisor, movie->frame_rate);
				}
			}
			if (movie->delay < movie->delay_step)
				movie->delay = 0;
			else
				movie->delay -= movie->delay_step;
			return 0;
		}
	}
	if (movie->preloaded == 0)
	{
		if (function_3e4180(data_56cfac, &movie->io.item))
		{
			movie->io.read_ahead(&movie->io);
			function_3e4240(data_56cfac, &movie->io.item);
		}
	}
	return 1;
}

s32 __stdcall function_3e2530(s_movie *movie, s32 pause)
{
	u32 now, i;

	if (movie == 0)
		return 0;
	now = function_3e4560();
	if (movie->decoded_time != 0)
	{
		movie->blit_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	end_frame_3e22d0(movie, now);
	if (pause == 0 && movie->paused != 0)
	{
		movie->sync_time = 0;
		movie->delay = 0;
	}
	movie->paused = pause;
	for (i = 0; i < movie->sound_count; i++)
		movie->sounds[i].pause(&movie->sounds[i], pause);
	if (movie->played != 0 && movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	return movie->paused;
}

static s32 find_sound_3e25f0(s_movie *movie, u32 id)
{
	s32 i;

	for (i = 0; i < (s32)movie->sound_count; i++)
		if (movie->track_ids[movie->track_indices[i]] == id)
			return i;
	return -1;
}

void __stdcall function_3e2630(s_movie *movie, u32 id, const u32 *bins, u32 count)
{
	s32 i;

	if (movie != 0 && movie->sound_count != 0)
	{
		i = find_sound_3e25f0(movie, id);
		if (i != -1 && movie->sounds[i].set_bins != 0)
			movie->sounds[i].set_bins(&movie->sounds[i], bins, count);
	}
}

void __stdcall function_3e2680(s_movie *movie, u32 id, const u32 *bins, const s32 *volumes, u32 count)
{
	s32 i;

	if (movie != 0 && movie->sound_count != 0)
	{
		i = find_sound_3e25f0(movie, id);
		if (i != -1 && movie->sounds[i].set_bin_volumes != 0)
			movie->sounds[i].set_bin_volumes(&movie->sounds[i], bins, volumes, count);
	}
}

// turns one track on or off; a track that does not start gets its ring emptied
static __forceinline s32 switch_sound(s_movie *movie, u32 i, s32 on, s32 *any)
{
	s32 plays = movie->sounds[i].turn_on(&movie->sounds[i], on != 0);

	if (plays)
		*any = 1;
	else if (movie->sound_on)
	{
		movie->sounds[i].write = movie->sounds[i].data;
		movie->sounds[i].read = movie->sounds[i].data;
		movie->sounds[i].filled = 0;
		if (movie->frame != 1 || movie->decoded_frame == 1)
			add_silence_3e04a0(&movie->sounds[i]);
		movie->sound_on = 0;
	}
	return plays;
}

// turns the sound on or off; returns 1 if a track plays
s32 __stdcall function_3e26e0(s_movie *movie, s32 on)
{
	s32 any = 0;

	if (movie != 0)
	{
		s32 locked = 0;
		u32 i;

		for (i = 0; i < movie->sound_count; i++)
		{
			if (movie->sounds[i].turn_on != 0)
			{
				if (!locked)
				{
					locked = 1;
					function_3e41b0(data_56cfb0, &movie->sound_item);
				}
				if (switch_sound(movie, i, on, &any) && movie->sound_on == 0)
				{
					movie->sound_on = 1;
					movie->sync_time = 0;
					movie->delay = 0;
				}
			}
		}
		if (locked)
			function_3e4240(data_56cfb0, &movie->sound_item);
	}
	return any;
}

void __stdcall function_3e2820(void *allocate, void *release)
{
	function_36d390(allocate, release);
}

s32 __stdcall function_3e2830(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 flags)
{
	return function_3e1a10(movie, to, pitch, to_height, x, y, 0, 0, movie->width, movie->height, flags);
}

static __inline s32 find_track(s_movie *movie, s32 track)
{
	s32 i;

	for (i = 0; i < (s32)movie->sound_count; i++)
		if (movie->track_indices[i] == track)
			return i;
	return -1;
}

// decodes the sound and the picture of the current frame; returns 1 when the picture was left out
s32 __stdcall function_3e2870(s_movie *movie)
{
	s32 locked = 0;
	s32 track, sound, previous;
	u8 *data;
	u32 size, sound_end, now;

	if (movie == 0)
		return 0;
	if (movie->decoded_frame == movie->frame)
		return 0;
	if (movie->resync)
	{
		movie->resync = 0;
		if (movie->sound_on)
		{
			function_3e26e0(movie, 0);
			function_3e26e0(movie, 1);
		}
		movie->sync_time = 0;
		movie->delay = 0;
	}
	movie->skip = 0;
	movie->io.player_works = 1;
	movie->start_time = function_3e4560();
	previous = movie->history;
	movie->history--;
	if (movie->history < 0)
		movie->history = movie->history_count - 1;
	movie->frame_times[movie->history] = movie->start_time;
	movie->video_times[movie->history] = movie->video_time;
	movie->sound_times[movie->history] = movie->sound_time;
	movie->blit_times[movie->history] = movie->blit_time;
	movie->read_times[movie->history] = movie->io.time_1;
	movie->read_times_2[movie->history] = movie->io.time_2;
	movie->read_times_3[movie->history] = movie->io.time_3;
	if (movie->first_time == 0)
	{
		movie->frame_times[previous] = movie->start_time - scale(1000, movie->file_rate_divisor, movie->file_rate);
		movie->first_time = movie->start_time;
		movie->io.time_3 = 0;
		movie->io.time_2 = 0;
	}
	else if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	movie->whole_time = movie->start_time;
	data = movie->frame_data;
	if (movie->io.error)
		movie->error = 1;
	if (movie->error)
		return 1;
	for (track = 0; track < movie->track_count; track++)
	{
		size = *(u32 *)data;
		data += 4;
		sound = find_track(movie, track);
		if (sound != -1 && size != 0)
		{
			u8 *in = data;
			u32 left = *(u32 *)in;

			in += 4;
			if (!locked)
			{
				locked = 1;
				function_3e41b0(data_56cfb0, &movie->sound_item);
			}
			while (left != 0)
			{
				u8 *out;
				u32 out_size, space, over, part;

				space = movie->sounds[sound].size - movie->sounds[sound].filled;
				function_3e5030(movie->sounds[sound].decoder, &out, &out_size, in, &in);
				if (out_size > left)
					out_size = left;
				left -= out_size;
				if (out_size > space)
				{
					over = out_size - space;
					movie->sounds[sound].read += over;
					add_to(&movie->sounds[sound].filled, -(s32)over);
					if (movie->sounds[sound].read > movie->sounds[sound].data_end)
						movie->sounds[sound].read -= movie->sounds[sound].size;
				}
				add_to(&movie->sounds[sound].filled, out_size);
				part = movie->sounds[sound].data_end - movie->sounds[sound].write;
				if (part < out_size)
				{
					if (part != 0)
					{
						memcpy(movie->sounds[sound].write, out, part);
						out_size -= part;
						out += part;
					}
					memcpy(movie->sounds[sound].data, out, out_size);
					movie->sounds[sound].write = movie->sounds[sound].data + out_size;
				}
				else
				{
					memcpy(movie->sounds[sound].write, out, out_size);
					movie->sounds[sound].write += out_size;
				}
			}
		}
		data += size;
	}
	if (locked)
		function_3e4240(data_56cfb0, &movie->sound_item);
	sound_end = function_3e4560();
	if (movie->video_on)
	{
		if (movie->mask_kept == 0)
			memset(movie->mask, 0, (movie->plane_height / 16) * (movie->plane_width / 16));
		read_more(movie);
		movie->changed_blocks = function_3e89b0(movie->planes[movie->plane ^ 1], movie->planes[movie->plane],
			movie->alpha_planes[movie->plane ^ 1], movie->alpha_planes[movie->plane], movie->mask, movie->picture_width, movie->picture_height,
			movie->plane_width, movie->plane_height, data, movie->offsets[movie->frame - 1] & 1, movie->tables, movie->flags, movie->file_flags);
		movie->plane ^= 1;
	}
	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	movie->field_b4 = -1;
	movie->played++;
	start_sync_3e07f0(movie);
	now = function_3e4560();
	movie->decoded_time = now;
	movie->sound_time += sound_end - movie->start_time;
	movie->video_time += now - sound_end;
	movie->io.player_works = 0;
	movie->decoded_frame = movie->frame;
	movie->last_frame = movie->frame;
	return 0;
}

void __stdcall function_3e2e50(s_movie *movie)
{
	s32 restarted = 0;
	u32 i, now;

	if (movie == 0)
		return;
	movie->io.player_works = 1;
	movie->skip = 0;
	movie->io.player_works = 0;
	for (i = 0; i < movie->sound_count; i++)
	{
		if (movie->sounds[i].restarted)
		{
			movie->sounds[i].restarted = 0;
			if (movie->frame > 1 && (s32)movie->frame <= movie->sounds[i].first_frame)
				restarted = 1;
		}
	}
	if (restarted)
	{
		movie->sound_skips++;
		function_3e41e0(data_56cfb0, &movie->sound_item, data_56cfac, &movie->io.item);
		function_3e26e0(movie, 0);
		while (BUFFER_PERCENT(movie) < 90)
		{
			if (!movie->io.read_ahead(&movie->io))
				break;
		}
		movie->sync_time = 0;
		movie->delay = 0;
		function_3e26e0(movie, 1);
		function_3e4240(data_56cfb0, &movie->sound_item);
		function_3e4240(data_56cfac, &movie->io.item);
	}
	movie->io.player_works = 1;
	if (movie->sound_count != 0)
		feed_sounds_3e0530(movie);
	now = function_3e4560();
	if (movie->decoded_time != 0)
	{
		movie->blit_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	go_to_frame_3e0820(movie, movie->frame >= movie->frame_count ? 1 : movie->frame + 1);
	movie->io.player_works = 0;
}

void __stdcall function_3e2ff0(s_movie *movie)
{
	u32 i;
	s_thread *reader, *feeder;

	if (movie == 0)
		return;
	function_3e2530(movie, 1);
	reader = !(movie->flags & 0x8000000) && movie->preloaded == 0 ? data_56cfac : 0;
	feeder = movie->sound_count != 0 ? data_56cfb0 : 0;
	switch (function_3e4380(reader, &movie->io.item, feeder, &movie->sound_item, 1))
	{
	case 1:
		data_56cfac = 0;
		break;
	case 2:
		data_56cfb0 = 0;
		break;
	case 3:
		data_56cfb0 = 0;
		data_56cfac = 0;
		break;
	}
	for (i = 0; i < movie->sound_count; i++)
	{
		movie->sounds[i].close(&movie->sounds[i]);
		function_3e5100(movie->sounds[i].decoder);
		if (movie->sounds[i].data != 0)
			function_36d420(movie->sounds[i].data);
	}
	function_3e92a0();
	if (movie->preloaded != 0)
	{
		if (!(movie->flags & 0x4000000))
			function_36d420(movie->preloaded);
	}
	else
	{
		movie->io.close(&movie->io);
		function_36d420(movie->io_buffer);
	}
	if (movie->planes[0] != 0)
		function_36d420(movie->planes[0]);
	memset(movie, 0, sizeof(*movie));
	function_36d420(movie);
}
