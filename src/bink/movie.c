// The movie player: opening and closing a movie, stepping through its frames, keeping sound and picture together, feeding
// the sound tracks, and copying the picture to a surface. Begin with movie_open, then movie_decode_frame, movie_copy_part,
// movie_next_frame and movie_wait: the game calls them in this order for each frame. All of it is one file, because these
// functions share static functions and variables. "Track" with a number i means a playing track, movie->tracks[i].
// @flags /O2 /QIfist
#include "bink_lib.h"
#include "layout_checks.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

// The start of a file. Behind it follow, for each track, its size (movie->track_sizes), then for each its type, then for
// each its id, and then the offsets of all frames and one more, the end of the last one.
typedef struct s_file_header       // 0x2c bytes
{
	u32 marker;                    // 0x0: "BIK" and a letter for the version
	u32 size;                      // 0x4: bytes behind this field
	u32 frame_count;               // 0x8
	u32 largest_frame;             // 0xc: bytes
	u32 offset_count;              // 0x10: number of offsets, without the last one
	u32 width;                     // 0x14
	u32 height;                    // 0x18
	u32 frame_rate;                // 0x1c: divided by the next one: frames per second
	u32 frame_rate_divisor;        // 0x20
	u32 flags;                     // 0x24: k_movie_alpha, k_movie_gray, k_movie_size
	u32 track_count;               // 0x28
} s_file_header;
CHECK_SIZE(s_file_header, 0x2c);

#define k_file_f 'fKIB'                      // the versions of the format: "BIKf" ... "BIKi"
#define k_file_g 'gKIB'
#define k_file_h 'hKIB'
#define k_file_i 'iKIB'

#define k_not_set 0xffffffff
#define k_normal_speed 0x10000               // of s_track::speed
#define k_silence_time 750                   // ms of silence and decoded sound that are ready when a track starts
#define k_most_late_count 3                  // so many late pictures in a row are not copied
#define k_sound_restart_time (5 * 60 * 1000) // ms after which a movie that begins anew starts its sound anew too

static char g_movie_error[256];            // text of the last error

// what movie_set_sound_system has chosen
static sound_system g_sound_system;
static open_track g_sound_open;            // opens a track
static s32 g_open_track_count;             // opened tracks of all movies; as in the original it is never counted down

// the helper threads; they exist while a movie needs them
static s_worker *g_reader;
static s_worker *g_feeder;

// what the next movie is opened with, if its flags say so. In this executable no function is left that sets any of it
static u32 g_next_frame_rate = k_not_set;    // k_movie_frame_rate
static u32 g_next_frame_rate_divisor;
static u32 g_next_ring_size = k_not_set;     // k_movie_ring_size: bytes
static u32 g_next_read_rate = k_not_set;     // k_movie_read_rate: bytes per second
static u32 g_next_track_count = 1;         // k_movie_chosen_tracks
static u32 g_next_track_ids[8];
static open_file g_next_open_file;         // k_movie_own_files

#define OFFSET(movie, index) ((movie)->offsets[index] & ~1)      // where a frame begins in the file; 0 = the first frame
#define RING_PERCENT(movie) (((movie)->io.used + 1) * 100 / ((movie)->io.capacity + 1))

// (a * b) >> bits, with 64 bits between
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

// Allocates a block with all reserved ones behind it, and counts the bytes in movie->allocated_size. Returns 0 if there is
// no memory.
// @retail 0x3e0400
static void *movie_allocate(s_movie *movie, u32 size)
{
	movie->allocated_size += movie_memory_reserved_size() + size;
	return movie_memory_allocate_reserved(size);
}

// Keeps the text of the last error. As in the original its length is not checked, and there is room for 256 characters.
// @retail 0x3e0420
void __stdcall movie_set_error(const char *text)
{
	char *to = g_movie_error;

	for (;;)
	{
		*to = *text;
		if (*text == 0)
			break;
		to++;
		text++;
	}
}

// Chooses the sound system for the movies that are opened from now on. Returns 1 if it can open tracks. Returns 0 for null,
// and if tracks of another system were opened. If it has no function to open tracks, the one of the last system stays, and
// the result is 1 if there is one.
// @retail 0x3e0450
__forceinline s32 __stdcall movie_set_sound_system(sound_system system, void *parameter)
{
	open_track open;

	if (system == 0)
		return 0;
	if (g_sound_system != 0)
	{
		if (g_sound_system != system)
		{
			if (g_open_track_count != 0)
				return 0;
			g_sound_system = system;
		}
	}
	else
		g_sound_system = system;
	open = g_sound_system(parameter);
	if (open != 0)
		g_sound_open = open;
	return g_sound_open != 0;
}

// Puts silence in front of the decoded sound, so that at least silence_size bytes are there. Returns how long the silence is
// in milliseconds, 0 if none was needed; for a track that plays 8 bits twice as much, because the ring holds 16. Nobody uses it.
// @retail 0x3e04a0
static u32 sound_add_silence(s_track *track)
{
	u32 size, time, part;
	u8 *read;

	if (track->filled < track->silence_size)
	{
		size = track->silence_size - track->filled;
		time = size * 1000 / (track->channels * track->bits * track->rate / 8);
		track->read -= size;
		if (track->read < track->data)
		{
			part = track->data - track->read;
			track->read = track->read + track->size;
			memset(track->data, 0, size - part);
			memset(track->read, 0, part);
		}
		else
			memset(track->read, 0, size);
		track->filled += size;
		return time;
	}
	return 0;
}

// Copies `size` bytes of 16-bit samples as unsigned 8-bit ones. Returns the place behind them.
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

// Moves decoded sound of all tracks into the sound system, as much as it takes. It waits for a whole chunk, but not in the
// last 3/4 second of the movie. Does nothing if the feeder is at work with this movie.
// @retail 0x3e0530
static void movie_feed_sounds(s_movie *movie)
{
	u32 i, size, end;
	u8 *to;

	if (movie->tracks[movie->playing_count - 1].ready == 0)
		return;
	if (!job_try_lock(g_feeder, &movie->feed_job))
		return;
	for (i = 0; i < movie->playing_count; i++)
	{
		while (movie->tracks[i].ready(&movie->tracks[i]))
		{
			if (movie->tracks[i].filled <= movie->tracks[i].wanted_size
				&& ((s32)movie->frame <= movie->tracks[i].ending_frame || movie->tracks[i].filled == 0))
				break;
			if (!movie->tracks[i].lock(&movie->tracks[i], &to, &size))
				break;
			if (movie->tracks[i].to_8_bits)
				size *= 2;
			if (size > movie->tracks[i].filled)
				size = movie->tracks[i].filled;
			if ((s32)movie->frame <= movie->tracks[i].ending_frame)
				size &= movie->tracks[i].size_mask << movie->tracks[i].to_8_bits;
			movie->tracks[i].filled -= size;
			end = movie->tracks[i].data_end - movie->tracks[i].read;
			if (end < size)
			{
				if (end != 0)
				{
					if (movie->tracks[i].to_8_bits)
						to = copy_as_8_bits((const u16 *)movie->tracks[i].read, to, end);
					else
					{
						memcpy(to, movie->tracks[i].read, end);
						to += end;
					}
				}
				if (movie->tracks[i].to_8_bits)
					copy_as_8_bits((const u16 *)movie->tracks[i].data, to, size - end);
				else
					memcpy(to, movie->tracks[i].data, size - end);
				movie->tracks[i].read = movie->tracks[i].data - end + size;
			}
			else
			{
				if (movie->tracks[i].to_8_bits)
					copy_as_8_bits((const u16 *)movie->tracks[i].read, to, size);
				else
					memcpy(to, movie->tracks[i].read, size);
				movie->tracks[i].read += size;
			}
			if (movie->tracks[i].to_8_bits)
				size >>= 1;
			movie->tracks[i].unlock(&movie->tracks[i], size);
		}
	}
	job_unlock(g_feeder, &movie->feed_job);
}

// Starts the clock that says when each frame is due, if it does not run: the last decoded frame counts as shown now.
// @retail 0x3e07f0
static void movie_start_clock(s_movie *movie)
{
	if (movie->sync_time == 0)
	{
		movie->sync_time = movie_get_time();
		movie->sync_frame = movie->decoded_count - 1;
	}
}

// The same as OFFSET. Worded this way only for the compiler, which else works out both only once.
static __inline u32 frame_start(u32 offset)
{
	u32 key = offset & 1;

	return offset ^ key;
}

// Gets the packed data of a frame; 1 is the first, and 0 means the same. When the movie begins anew more than 5 minutes
// after the last such time, the next decoding starts the sound anew too. An error in reading is only noticed by
// movie_decode_frame.
// @retail 0x3e0820
static void movie_read_frame(s_movie *movie, u32 frame)
{
	u32 time;

	if (frame != 0)
		frame--;
	movie->left_out = 0;
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->last_frame = movie->frame;
	if (frame == 0)
	{
		time = movie_get_time();
		if (movie->begin_time == 0)
			movie->begin_time = time;
		if (time - movie->begin_time > k_sound_restart_time)
		{
			movie->begin_time = time;
			movie->restart_sound = 1;
		}
	}
	if (movie->preloaded != 0)
		movie->frame_data = OFFSET(movie, frame) - OFFSET(movie, 0) + movie->preloaded;
	else
		movie->io.read_frame(&movie->io, frame, OFFSET(movie, frame), movie->frame_data, OFFSET(movie, frame + 1) - frame_start(movie->offsets[frame]));
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->frame = frame + 1;
}

// Finds the `second` frames in a row that take the most bytes. Returns that number of bytes, `frame` gets the first of them
// (0 is the first of the movie), `all_keys` whether all frames are key frames. For a movie shorter than a second the average
// is taken.
// @retail 0x3e0900
static u32 find_largest_second(const u32 *offsets, s32 frames, s32 second, u32 *frame, s32 *all_keys)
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
		most = multiply_divide(offsets[frames] - offsets[0], second, frames);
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

// the movie that a job belongs to
#define MOVIE_OF_READ_JOB(j) ((s_movie *)((u8 *)(j) - 0x20c))       // from s_movie::io.job
#define MOVIE_OF_FEED_JOB(j) ((s_movie *)((u8 *)(j) - 0x354))       // from s_movie::feed_job

// How urgently the reader should read for this movie: most of all while less than half of the ring is filled, else once a
// round. 0 = not at all.
// @retail 0x3e09b0
static u32 __stdcall reader_get_urgency(s_job *job, u32 round)
{
	u32 percent = RING_PERCENT(MOVIE_OF_READ_JOB(job));

	if (percent < 50)
		return 0xffffffff - percent;
	if (MOVIE_OF_READ_JOB(job)->read_round != round)
		return 0x80000000 - MOVIE_OF_READ_JOB(job)->read_round;
	return 0;
}

// The reader's work for a movie: reads one part of the file ahead.
// @retail 0x3e0a00
static void __stdcall reader_run(s_job *job, u32 round)
{
	MOVIE_OF_READ_JOB(job)->io.read_ahead(&MOVIE_OF_READ_JOB(job)->io);
	MOVIE_OF_READ_JOB(job)->read_round = round;
}

// Waits until nobody else works with the file of this movie, and takes it.
// @retail 0x3e0a20
static void __stdcall reader_lock(s_movie_io *io)
{
	job_lock(g_reader, &io->job);
}

// Takes the file of this movie if nobody else works with it. Returns 1 if that went well, else 0.
// @retail 0x3e0a40
static s32 __stdcall reader_try_lock(s_movie_io *io)
{
	return job_try_lock(g_reader, &io->job);
}

// Gives the file of this movie back.
// @retail 0x3e0a60
static void __stdcall reader_unlock(s_movie_io *io)
{
	job_unlock(g_reader, &io->job);
}

// Lets other threads run.
// @retail 0x3e0a80
static void __stdcall reader_yield(s_movie_io *io)
{
	worker_yield();
}

// How urgently the feeder should feed the tracks of this movie: once a round, 0 = not at all.
// @retail 0x3e0a90
static u32 __stdcall feeder_get_urgency(s_job *job, u32 round)
{
	if (MOVIE_OF_FEED_JOB(job)->feed_round != round)
		return 0xffffffff - MOVIE_OF_FEED_JOB(job)->feed_round;
	return 0;
}

// The feeder's work for a movie: moves its decoded sound into the sound system.
// @retail 0x3e0ab0
static void __stdcall feeder_run(s_job *job, u32 round)
{
	s_movie *movie = MOVIE_OF_FEED_JOB(job);

	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->feed_round = round;
}

// Opens a movie and gets the data of its first frame. `name` is the file's name, or with a flag an open file or the movie
// itself in memory, which must stay until movie_close. Returns 0 on failure and keeps a text that says why; a file that the game
// had opened stays open then. A track that cannot be played is left out, and is no failure. As in the original some things are
// not checked: a frame rate divisor of 0 in the file is a division by zero, and a track is kept without memory for its decoder.
// @retail 0x3e0af0
s_movie *__stdcall movie_open(const char *name, u32 flags)
{
	s_file_header header;
	s_movie local;
	s_movie *movie;
	open_file open = movie_file_open;
	u32 in_memory, i, j, count, rate, size, slow_rate, n, plane_height;
	s32 all_keys;

	if (!(flags & k_movie_chosen_tracks))
	{
		g_next_track_count = 1;
		g_next_track_ids[0] = 0;
	}
	memset(&local, 0, sizeof(local));
	local.open_time = movie_get_time();
	g_movie_error[0] = 0;
	in_memory = flags & k_movie_in_memory;
	if (in_memory)
		header = *(const s_file_header *)name;
	else
	{
		if ((flags & k_movie_own_files) && g_next_open_file != 0)
			open = g_next_open_file;
		g_next_open_file = 0;
		if (!open(&local.io, name, flags))
		{
			if (g_movie_error[0] == 0)
				movie_set_error("Error opening file.");
			return 0;
		}
		local.io.read_header(&local.io, 0, &header, sizeof(header));
	}
	if (header.marker != k_file_f && header.marker != k_file_g && header.marker != k_file_h && header.marker != k_file_i)
	{
		movie_set_error("Not a Bink file.");
		goto failed;
	}
	if (header.frame_count == 0)
	{
		movie_set_error("The file doesn't contain any compressed frames yet.");
		goto failed;
	}

	// what the header says
	local.width = header.width;
	local.height = header.height;
	local.picture_width = header.width;
	local.picture_height = header.height;
	local.file_flags = header.flags;
	local.color_width = ((header.width + 1) / 2 + 7) & ~7;
	local.color_height = ((header.height + 1) / 2 + 7) & ~7;
	local.plane_width = local.color_width * 2;
	plane_height = local.color_height * 2;
	local.plane_height = plane_height;
	local.mask_pitch = local.plane_width / 16;
	local.flags = ((header.flags & k_movie_gray) | flags) & ~k_movie_size;
	if (!(header.flags & k_movie_alpha))
		local.flags &= ~k_movie_alpha;
	if ((flags & k_movie_size) != k_size_as_it_is)
	{
		if (flags & k_movie_size)
			local.flags |= flags & k_movie_size;
		else
			local.flags |= header.flags & k_movie_size;
		switch (local.flags & k_movie_size)
		{
		case k_size_high:
		case k_size_high_gaps:
			local.height = header.height * 2;
			break;
		case k_size_wide:
			local.width = header.width * 2;
			break;
		case k_size_both:
		case k_size_wide_gaps:
			local.width = header.width * 2;
			local.height = header.height * 2;
			break;
		}
	}
	if (header.marker == k_file_f || header.marker == k_file_g)
		local.flags |= k_movie_old | k_movie_swap_red_blue;
	else if (header.marker == k_file_h)
		local.flags |= k_movie_old;
	local.frame_count = header.frame_count;
	local.offset_count = header.offset_count;
	if ((flags & k_movie_frame_rate) && g_next_frame_rate != k_not_set)
	{
		local.frame_rate = g_next_frame_rate;
		local.frame_rate_divisor = g_next_frame_rate_divisor;
		g_next_frame_rate = k_not_set;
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
	local.mask_size = local.plane_width / 16 * plane_height / 16;
	local.many_unchanged = local.mask_size / 4;
	local.history_size = (header.frame_rate + header.frame_rate_divisor / 2) / header.frame_rate_divisor;
	if (local.history_size == 0)
		local.history_size = 1;

	// one block for the movie and all its small tables
	movie_memory_reserve(&local.mask, local.mask_size + 16);
	movie_memory_reserve(&local.frame_times, local.history_size * 4);
	movie_memory_reserve(&local.sound_times, local.history_size * 4);
	movie_memory_reserve(&local.video_times, local.history_size * 4);
	movie_memory_reserve(&local.show_times, local.history_size * 4);
	movie_memory_reserve(&local.frame_read_times, local.history_size * 4);
	movie_memory_reserve(&local.idle_read_times, local.history_size * 4);
	movie_memory_reserve(&local.busy_read_times, local.history_size * 4);
	movie_memory_reserve(&local.tracks, (g_next_track_count ? g_next_track_count : 1) * sizeof(s_track));
	movie_memory_reserve(&local.playing_tracks, g_next_track_count * 4);
	// the sizes stand where the addresses go
	list_get_sizes((u32 *)local.lists, local.plane_width);
	movie_memory_reserve(&local.lists[0], (u32)local.lists[0]);
	movie_memory_reserve(&local.lists[1], (u32)local.lists[1]);
	movie_memory_reserve(&local.lists[2], (u32)local.lists[2]);
	movie_memory_reserve(&local.lists[3], (u32)local.lists[3]);
	movie_memory_reserve(&local.lists[4], (u32)local.lists[4]);
	movie_memory_reserve(&local.lists[5], (u32)local.lists[5]);
	movie_memory_reserve(&local.lists[6], (u32)local.lists[6]);
	movie_memory_reserve(&local.lists[7], (u32)local.lists[7]);
	movie_memory_reserve(&local.lists[8], (u32)local.lists[8]);
	if (!(flags & k_movie_in_memory))
	{
		movie_memory_reserve(&local.offsets, local.offset_count * 4 + 4);
		movie_memory_reserve(&local.track_sizes, local.track_count * 4);
		movie_memory_reserve(&local.track_types, local.track_count * 4);
		movie_memory_reserve(&local.track_ids, local.track_count * 4);
	}
	movie = (s_movie *)movie_allocate(&local, sizeof(s_movie));
	if (movie == 0)
		goto no_memory;

	*movie = local;
	movie->io.movie = movie;
	movie->sound_times[0] = 0;
	movie->video_times[0] = 0;
	movie->show_times[0] = 0;
	movie->frame_read_times[0] = 0;
	movie->idle_read_times[0] = 0;
	movie->busy_read_times[0] = 0;
	if (in_memory)
	{
		movie->track_sizes = (u32 *)(name + sizeof(s_file_header));
		movie->track_types = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 4);
		movie->track_ids = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 8);
		movie->offsets = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 12);
	}
	else
	{
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_sizes, movie->track_count * 4);
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_types, movie->track_count * 4);
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_ids, movie->track_count * 4);
		movie->io.read_header(&movie->io, k_where_it_is, movie->offsets, movie->offset_count * 4 + 4);
	}
	// the pictures; the second one is only needed for frames that build on the one before
	movie->second_size = find_largest_second(movie->offsets, movie->frame_count, movie->history_size, &movie->second_frame, &all_keys);
	if (movie->flags & k_movie_alpha)
	{
		movie_memory_reserve(&movie->alphas[0], movie->plane_height * movie->plane_width);
		if (!all_keys)
			movie_memory_reserve(&movie->alphas[1], movie->plane_height * movie->plane_width);
	}
	if (!all_keys)
		movie_memory_reserve(&movie->pictures[1], movie->plane_height * movie->plane_width + movie->color_height * movie->color_width * 2);
	movie->pictures[0] = movie_allocate(movie, movie->plane_height * movie->plane_width + movie->color_height * movie->color_width * 2);
	if (movie->pictures[0] == 0)
		goto free_movie;
	if (all_keys)
	{
		movie->pictures[1] = movie->pictures[0];
		movie->alphas[1] = movie->alphas[0];
	}
	// the frames: all at once, or through a ring that holds the largest second
	if ((flags & k_movie_ring_size) && g_next_ring_size != k_not_set)
	{
		movie->ring_size = g_next_ring_size;
		g_next_ring_size = k_not_set;
	}
	else
		movie->ring_size = movie->second_size;
	if ((flags & k_movie_read_rate) && g_next_read_rate != k_not_set)
	{
		slow_rate = g_next_read_rate;
		g_next_read_rate = k_not_set;
	}
	else
		slow_rate = 0;
	if (in_memory)
		movie->preloaded = (u8 *)name + OFFSET(movie, 0);
	else
	{
		movie->ring_size = movie->io.round_ring_size(&movie->io, movie->ring_size);
		if (movie->ring_size >= movie->file_size * 9 / 10)
		{
			flags |= k_movie_preload;
			movie->flags |= k_movie_preload;
		}
		if (flags & k_movie_preload)
		{
			size = movie->file_size - OFFSET(movie, 0) + 8;
			movie->preloaded = (u8 *)movie_allocate(movie, size);
			if (movie->preloaded == 0)
			{
				movie_memory_free(local.pictures[0]);          // always null: as in the original the pictures are not freed
				goto free_movie;
			}
			movie->io.set_ring(&movie->io, 0, 0, movie->file_size + 8, slow_rate);
			movie->io.read_frame(&movie->io, 0, OFFSET(movie, 0), movie->preloaded, size);
			movie->io.close(&movie->io);
			movie->io.frame_time = 0;
		}
		else
		{
			movie_memory_reserve(&movie->frame_data, movie->largest_frame);
			movie->ring = movie_allocate(movie, movie->ring_size);
			if (movie->ring == 0)
				movie->ring_size = 0;
			movie->io.set_ring(&movie->io, movie->ring, movie->ring_size, movie->file_size + 8, slow_rate);
		}
	}

	// a byte behind the mask that no block marks
	movie->mask[movie->mask_size] = 0;
	movie->frame = 0xffffffff;          // none yet
	if (movie->frame_rate != 0)
		movie->two_frames = multiply_divide(2000, movie->frame_rate_divisor, movie->frame_rate);
	else
		movie->two_frames = 2000;
	movie->video_on = 1;
	movie_read_frame(movie, 1);
	movie->open_time = movie_get_time() - movie->open_time;
	// the tracks that shall play, and can
	movie->tracks[0].speed = k_normal_speed;
	movie->playing_count = 0;
	if (movie->track_count != 0 && g_next_track_count != 0)
	{
		for (i = 0; i < g_next_track_count; i++)
		{
			for (j = 0; (s32)j < movie->track_count; j++)
			{
				if (movie->track_ids[j] == g_next_track_ids[i])
				{
					movie->playing_tracks[movie->playing_count] = j;
					movie->playing_count++;
					break;
				}
			}
		}
	}
	g_next_track_ids[0] = 0;
	g_next_track_count = 1;
	for (n = 0; n < movie->playing_count;)
	{
		movie->tracks[n].data = 0;
		if (movie->track_types[movie->playing_tracks[n]] & k_track_playable)
		{
			if (g_sound_open == 0)
				movie_set_sound_system(sound_output_system, 0);
			if (g_sound_open != 0)
			{
				// at another frame rate than the file's the sound plays that much faster or slower
				rate = TRACK_RATE(movie->track_types[movie->playing_tracks[n]]);
				if (local.frame_rate != 0 && local.frame_rate_divisor != 0)
					rate = (u32)((float)(s32)rate * (s32)local.file_rate_divisor * (s32)local.frame_rate
						/ ((float)(s32)local.file_rate * (s32)local.frame_rate_divisor));
				if (g_sound_open(&movie->tracks[n], rate, TRACK_BITS(movie->track_types[movie->playing_tracks[n]]),
					TRACK_CHANNELS(movie->track_types[movie->playing_tracks[n]]), movie->flags, movie))
				{
					if (movie->tracks[n].size_mask == 0)
						movie->tracks[n].size_mask = 0xffffffff;          // any size
					movie->tracks[n].size = (movie->track_sizes[movie->playing_tracks[n]] + 255) & ~255;
					movie->tracks[n].data = (u8 *)movie_allocate(movie, movie->tracks[n].size);
					if (movie->tracks[n].data == 0)
						movie->tracks[n].close(&movie->tracks[n]);
					else
					{
						g_open_track_count++;
						movie->tracks[n].to_8_bits = TRACK_BITS(movie->track_types[movie->playing_tracks[n]]) == 8;
						movie->tracks[n].data_end = movie->tracks[n].data + movie->tracks[n].size;
						movie->tracks[n].write = movie->tracks[n].data;
						movie->tracks[n].read = movie->tracks[n].data;
						movie->tracks[n].silence_size = multiply_divide(rate * TRACK_CHANNELS(movie->track_types[movie->playing_tracks[n]]) * 2,
							k_silence_time - movie->tracks[n].latency, 1000) & ~3;
						if (movie->tracks[n].silence_size > movie->tracks[n].size)
							movie->tracks[n].silence_size = movie->tracks[n].size;
						movie->tracks[n].decoder = track_decoder_open(TRACK_RATE(movie->track_types[movie->playing_tracks[n]]),
							TRACK_CHANNELS(movie->track_types[movie->playing_tracks[n]]),
							!(movie->track_types[movie->playing_tracks[n]] & k_track_not_cosine) && (movie->track_types[movie->playing_tracks[n]] & k_track_is_cosine));
						movie->tracks[n].ending_frame = movie->frame_count - movie->file_rate * 3 / (movie->file_rate_divisor * 4);
						movie->tracks[n].filled = 0;
					}
				}
			}
		}
		if (movie->tracks[n].speed == 0)
			movie->tracks[n].speed = k_normal_speed;
		if (movie->tracks[n].data == 0)
		{
			movie->playing_count--;
			memcpy(&movie->playing_tracks[n], &movie->playing_tracks[n + 1], (movie->playing_count - n) * 4);
		}
		else
			n++;
	}
	// the helper threads
	if (movie->playing_count != 0)
	{
		movie->sound_on = 1;
		if (movie->tracks[0].no_feeder == 0)
		{
			if (g_feeder == 0)
			{
				g_feeder = worker_create(-13);          // 13 times a second, with a priority below normal
				worker_resume(g_feeder);
			}
			worker_add_job(g_feeder, &movie->feed_job, feeder_get_urgency, feeder_run);
		}
	}
	if (!(movie->flags & k_movie_no_reader) && movie->preloaded == 0)
	{
		if (g_reader == 0)
		{
			g_reader = worker_create(5);          // 5 times a second
			worker_resume(g_reader);
		}
		worker_add_job(g_reader, &movie->io.job, reader_get_urgency, reader_run);
	}
	movie->io.unlock = reader_unlock;
	movie->io.lock = reader_lock;
	movie->io.try_lock = reader_try_lock;
	movie->io.yield = reader_yield;
	if (movie->preloaded == 0 && !(flags & k_movie_no_fill))
	{
		while (movie->io.read_ahead(&movie->io))
			;
	}
	return movie;

free_movie:
	movie_memory_free(movie);
no_memory:
	movie_set_error("Out of memory.");
failed:
	if (!(flags & k_movie_in_memory))
		local.io.close(&local.io);
	return 0;
}

// Reads the next part of the file in between, if less than three quarters of the ring are filled. If the reader is at it,
// lets it run.
static __forceinline void read_more(s_movie *movie)
{
	if (movie->preloaded == 0 && movie->io.reads_ahead == 0)
	{
		if (RING_PERCENT(movie) < 75)
		{
			if (job_try_lock(g_reader, &movie->io.job))
			{
				movie->io.read_ahead(&movie->io);
				job_unlock(g_reader, &movie->io.job);
			}
			else if (!(movie->flags & k_movie_no_reader))
				worker_yield();
		}
	}
}

// calls a function for whole pictures or one for blocks
#define PICTURE(copy) copy(to, x, y, pitch, movie->pictures[movie->shown], from_x, from_y, width, height, \
	movie->plane_width, movie->plane_height, movie->alphas[movie->shown], flags)
#define BLOCKS(copy) copy(to, x, y, pitch, movie->mask, movie->mask_pitch, movie->pictures[movie->shown], from_x, from_y, width, height, \
	movie->plane_width, movie->plane_height, movie->alphas[movie->shown], flags)

// Copies a part of the current picture to a surface, in the pixel format that the low bits of `flags` name (k_surface_...);
// another format copies nothing. `pitch` is in bytes, less than 0 for a surface that stands upside down; only then to_height, its
// number of rows, is used. All other numbers are pixels, and the part is given in those of the enlarged picture. Only the changed
// blocks are copied if enough of them stayed the same. With sound, a picture that is more than two frames late is not copied,
// but at most three times in a row. Returns 1 if the picture was left out, or if a late one was copied only because of
// k_movie_no_skip; else 0.
// @retail 0x3e1a10
s32 __stdcall movie_copy_part(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 from_x, u32 from_y, u32 width, u32 height, u32 flags)
{
	s32 late = 0;
	s32 whole;
	u32 surface, now, due, time;

	if (movie == 0)
		return 0;
	if (to == 0)
		return 0;
	from_x = multiply_divide(from_x, movie->picture_width, movie->width);
	width = multiply_divide(width, movie->picture_width, movie->width);
	from_y = multiply_divide(from_y, movie->picture_height, movie->height);
	height = multiply_divide(height, movie->picture_height, movie->height);
	if (from_x >= movie->picture_width)
		from_x = movie->picture_width;
	if (from_y >= movie->picture_height)
		from_y = movie->picture_height;
	if (from_x + width > movie->picture_width)
		width = movie->picture_width - from_x;
	if (from_y + height > movie->picture_height)
		height = movie->picture_height - from_y;
	if (width == 0 || height == 0 || movie->left_out)
		return movie->left_out;
	flags |= movie->flags & (k_movie_size | k_movie_gray | k_movie_swap_red_blue);
	movie->io.player_works = 1;
	if (movie->alphas[0] == 0)
		flags &= ~k_movie_show_alpha;
	surface = flags & k_surface_mask;
	convert_set_surface(surface);
	if (pitch < 0)
	{
		// the surface stands upside down: the rows are written from its end
		to -= (to_height - y - 1) * pitch;
		y = 0;
	}
	if (movie->playing_count != 0 && movie->frame_rate != 0 && movie->paused == 0)
	{
		movie_start_clock(movie);
		now = movie_get_time();
		due = multiply_divide((movie->decoded_count - movie->sync_frame) * 1000, movie->frame_rate_divisor, movie->frame_rate);
		due = scale_shift(due, movie->tracks[0].speed, 16);
		time = now - movie->delay - movie->sync_time;
		if (time >= due)
		{
			time -= due;
			if (time > movie->two_frames)
			{
				movie->late_count++;
				if (movie->late_count > k_most_late_count)
					movie->late_count = 0;
				else if (!(flags & k_movie_no_skip) && !(movie->flags & k_movie_no_skip))
				{
					movie->left_out = 1;
					movie->keep_mask = 1;
					movie->left_out_count++;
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
			movie->keep_mask = 0;
		}
	}
	read_more(movie);
	movie->copy_flags = flags;
	whole = (flags & k_movie_copy_all) || movie->unchanged_blocks < movie->many_unchanged;
	if (whole)
	{
		switch (surface)
		{
		case k_surface_32_alpha:
			if (movie->alphas[0] != 0)
			{
				PICTURE(movie_copy_picture_rgba32);
				break;
			}
		case k_surface_32:
			PICTURE(movie_copy_picture_rgb32);
			break;
		case k_surface_5551:
			if (movie->alphas[0] != 0)
			{
				PICTURE(movie_copy_picture_rgba5551);
				break;
			}
			goto picture_16;
		case k_surface_4444:
			if (movie->alphas[0] != 0)
			{
				PICTURE(movie_copy_picture_rgba4444);
				break;
			}
		case k_surface_555:
		case k_surface_565:
		case k_surface_655:
		case k_surface_664:
picture_16:
			PICTURE(movie_copy_picture_rgb16);
			break;
		case k_surface_yuy2:
			PICTURE(movie_copy_picture_yuy2);
			break;
		}
	}
	else
	{
		switch (surface)
		{
		case k_surface_32_alpha:
			if (movie->alphas[0] != 0)
			{
				BLOCKS(movie_copy_blocks_rgba32);
				break;
			}
		case k_surface_32:
			BLOCKS(movie_copy_blocks_rgb32);
			break;
		case k_surface_5551:
			if (movie->alphas[0] != 0)
			{
				BLOCKS(movie_copy_blocks_rgba5551);
				break;
			}
			goto blocks_16;
		case k_surface_4444:
			if (movie->alphas[0] != 0)
			{
				BLOCKS(movie_copy_blocks_rgba4444);
				break;
			}
		case k_surface_555:
		case k_surface_565:
		case k_surface_655:
		case k_surface_664:
blocks_16:
			BLOCKS(movie_copy_blocks_rgb16);
			break;
		case k_surface_yuy2:
			BLOCKS(movie_copy_blocks_yuy2);
			break;
		}
	}
	movie->io.player_works = 0;
	return late;
}

// Notes how long the frame took from the start of its decoding up to `time`, if it is one of the two slowest.
// @retail 0x3e22d0
static void movie_end_frame(s_movie *movie, u32 time)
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

// Returns 1 while it is too early for the next frame, and uses the time to read ahead; 0 when the next frame is due. Always
// 1 while the movie is paused or its sound is turned off, always 0 after an error or without a movie;
// and 0, unless it is paused, without a frame rate or before the first frame was decoded. If the player is more than two frames late, the clock is moved: at once without sound,
// bit by bit within a second with sound.
// @retail 0x3e2330
s32 __stdcall movie_wait(s_movie *movie)
{
	u32 sync, now;
	s32 due, time;

	if (movie == 0)
		return 0;
	if ((movie->decoded_count == 0 && movie->paused == 0) || movie->error)
		return 0;
	sync = movie->sync_time;
	if (sync == 0)
	{
		movie_start_clock(movie);
		sync = movie->sync_time;
	}
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	now = movie_get_time();
	if (movie->decoded_time != 0)
	{
		movie->show_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	movie_end_frame(movie, now);
	if (movie->paused == 0 && (movie->playing_count == 0 || movie->sound_on))
	{
		if (movie->frame_rate == 0)
			return 0;
		due = multiply_divide((movie->decoded_count - movie->sync_frame) * 1000, movie->frame_rate_divisor, movie->frame_rate);
		due = scale_shift(due, movie->tracks[0].speed, 16);
		time = now - movie->delay - sync;
		if (time >= due)
		{
			time -= due;
			if (time > (s32)movie->two_frames)
			{
				if (movie->playing_count == 0)
				{
					movie->sync_time = now;
					movie->sync_frame = movie->decoded_count - 1;
				}
				else
				{
					// all of the delay is gone after the frames of a second
					movie->delay = time;
					movie->delay_step = multiply_divide(movie->delay, movie->frame_rate_divisor, movie->frame_rate);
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
		if (job_try_lock(g_reader, &movie->io.job))
		{
			movie->io.read_ahead(&movie->io);
			job_unlock(g_reader, &movie->io.job);
		}
	}
	return 1;
}

// Pauses the movie with its sound, or goes on. Returns `pause`, or 0 without a movie.
// @retail 0x3e2530
s32 __stdcall movie_pause(s_movie *movie, s32 pause)
{
	u32 now, i;

	if (movie == 0)
		return 0;
	now = movie_get_time();
	if (movie->decoded_time != 0)
	{
		movie->show_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	movie_end_frame(movie, now);
	if (pause == 0 && movie->paused != 0)
	{
		movie->sync_time = 0;
		movie->delay = 0;
	}
	movie->paused = pause;
	for (i = 0; i < movie->playing_count; i++)
		movie->tracks[i].pause(&movie->tracks[i], pause);
	if (movie->decoded_count != 0 && movie->playing_count != 0)
		movie_feed_sounds(movie);
	return movie->paused;
}

// Returns the number of the playing track with this id, -1 if there is none.
// @retail 0x3e25f0
static s32 movie_find_track(s_movie *movie, u32 id)
{
	s32 i;

	for (i = 0; i < (s32)movie->playing_count; i++)
		if (movie->track_ids[movie->playing_tracks[i]] == id)
			return i;
	return -1;
}

// Sets the speakers (mix bins) that a track goes to; see sound_output_set_mixbins. `id` is that of the track in the file. Does
// nothing if the track does not play.
// @retail 0x3e2630
void __stdcall movie_set_mixbins(s_movie *movie, u32 id, const u32 *bins, u32 count)
{
	s32 i;

	if (movie != 0 && movie->playing_count != 0)
	{
		i = movie_find_track(movie, id);
		if (i != -1 && movie->tracks[i].set_mixbins != 0)
			movie->tracks[i].set_mixbins(&movie->tracks[i], bins, count);
	}
}

// Sets how loud a track is on each speaker (mix bin); see sound_output_set_mixbin_volumes. Does nothing if the track does
// not play.
// @retail 0x3e2680
void __stdcall movie_set_mixbin_volumes(s_movie *movie, u32 id, const u32 *bins, const s32 *volumes, u32 count)
{
	s32 i;

	if (movie != 0 && movie->playing_count != 0)
	{
		i = movie_find_track(movie, id);
		if (i != -1 && movie->tracks[i].set_mixbin_volumes != 0)
			movie->tracks[i].set_mixbin_volumes(&movie->tracks[i], bins, volumes, count);
	}
}

// Turns one track on or off. When the sound goes off, the ring of decoded sound is emptied and gets some silence for the
// next start. As in the original that happens only to the first track, because sound_on is 0 afterwards.
static __forceinline s32 turn_track_on(s_movie *movie, u32 i, s32 on, s32 *any)
{
	s32 plays = movie->tracks[i].turn_on(&movie->tracks[i], on != 0);

	if (plays)
		*any = 1;
	else if (movie->sound_on)
	{
		movie->tracks[i].write = movie->tracks[i].data;
		movie->tracks[i].read = movie->tracks[i].data;
		movie->tracks[i].filled = 0;
		if (movie->frame != 1 || movie->decoded_frame == 1)
			sound_add_silence(&movie->tracks[i]);
		movie->sound_on = 0;
	}
	return plays;
}

// Turns the sound on or off. Returns 1 if a track plays now, else 0.
// @retail 0x3e26e0
s32 __stdcall movie_turn_sound_on(s_movie *movie, s32 on)
{
	s32 any = 0;

	if (movie != 0)
	{
		s32 locked = 0;
		u32 i;

		for (i = 0; i < movie->playing_count; i++)
		{
			if (movie->tracks[i].turn_on != 0)
			{
				if (!locked)
				{
					locked = 1;
					job_lock(g_feeder, &movie->feed_job);
				}
				if (turn_track_on(movie, i, on, &any) && movie->sound_on == 0)
				{
					movie->sound_on = 1;
					movie->sync_time = 0;
					movie->delay = 0;
				}
			}
		}
		if (locked)
			job_unlock(g_feeder, &movie->feed_job);
	}
	return any;
}

// Entry for the game: sets the functions that allocate and free memory; null means malloc and free.
// @retail 0x3e2820
void __stdcall movie_set_memory_functions(allocate_block allocate, free_block release)
{
	movie_memory_set_functions(allocate, release);
}

// Copies the whole current picture to a surface at `x`, `y`; see movie_copy_part.
// @retail 0x3e2830
s32 __stdcall movie_copy(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 flags)
{
	return movie_copy_part(movie, to, pitch, to_height, x, y, 0, 0, movie->width, movie->height, flags);
}

// Returns the number of the playing track that is number `track` of the file, -1 if that one does not play.
static __inline s32 find_track(s_movie *movie, s32 track)
{
	s32 i;

	for (i = 0; i < (s32)movie->playing_count; i++)
		if (movie->playing_tracks[i] == track)
			return i;
	return -1;
}

// Decodes the sound and the picture of the current frame, unless that is done already. Sound that finds no room pushes out
// the oldest. Returns 1 if the file could not be read, now or before, and decodes nothing then; else 0.
// @retail 0x3e2870
s32 __stdcall movie_decode_frame(s_movie *movie)
{
	s32 locked = 0;
	s32 track, sound, previous;
	u8 *data;
	u32 size, sound_done, now;

	if (movie == 0)
		return 0;
	if (movie->decoded_frame == movie->frame)
		return 0;
	if (movie->restart_sound)
	{
		movie->restart_sound = 0;
		if (movie->sound_on)
		{
			movie_turn_sound_on(movie, 0);
			movie_turn_sound_on(movie, 1);
		}
		movie->sync_time = 0;
		movie->delay = 0;
	}
	movie->left_out = 0;
	movie->io.player_works = 1;
	movie->start_time = movie_get_time();
	previous = movie->history_at;
	movie->history_at--;
	if (movie->history_at < 0)
		movie->history_at = movie->history_size - 1;
	movie->frame_times[movie->history_at] = movie->start_time;
	movie->video_times[movie->history_at] = movie->video_time;
	movie->sound_times[movie->history_at] = movie->sound_time;
	movie->show_times[movie->history_at] = movie->show_time;
	movie->frame_read_times[movie->history_at] = movie->io.frame_time;
	movie->idle_read_times[movie->history_at] = movie->io.idle_time;
	movie->busy_read_times[movie->history_at] = movie->io.busy_time;
	if (movie->first_time == 0)
	{
		movie->frame_times[previous] = movie->start_time - multiply_divide(1000, movie->file_rate_divisor, movie->file_rate);
		movie->first_time = movie->start_time;
		movie->io.busy_time = 0;
		movie->io.idle_time = 0;
	}
	else if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->whole_time = movie->start_time;
	data = movie->frame_data;
	if (movie->io.error)
		movie->error = 1;
	if (movie->error)
		return 1;          // as in the original player_works stays 1
	// for each track of the file: the size of its data, and in front of the data the bytes that come out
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
				job_lock(g_feeder, &movie->feed_job);
			}
			while (left != 0)
			{
				u8 *out;
				u32 out_size, space, over, part;

				space = movie->tracks[sound].size - movie->tracks[sound].filled;
				track_decoder_decode(movie->tracks[sound].decoder, &out, &out_size, in, &in);
				if (out_size > left)
					out_size = left;
				left -= out_size;
				if (out_size > space)
				{
					// no room: the oldest sound goes
					over = out_size - space;
					movie->tracks[sound].read += over;
					add_to(&movie->tracks[sound].filled, -(s32)over);
					if (movie->tracks[sound].read > movie->tracks[sound].data_end)
						movie->tracks[sound].read -= movie->tracks[sound].size;
				}
				add_to(&movie->tracks[sound].filled, out_size);
				part = movie->tracks[sound].data_end - movie->tracks[sound].write;
				if (part < out_size)
				{
					if (part != 0)
					{
						memcpy(movie->tracks[sound].write, out, part);
						out_size -= part;
						out += part;
					}
					memcpy(movie->tracks[sound].data, out, out_size);
					movie->tracks[sound].write = movie->tracks[sound].data + out_size;
				}
				else
				{
					memcpy(movie->tracks[sound].write, out, out_size);
					movie->tracks[sound].write += out_size;
				}
			}
		}
		data += size;
	}
	if (locked)
		job_unlock(g_feeder, &movie->feed_job);
	sound_done = movie_get_time();
	if (movie->video_on)
	{
		if (movie->keep_mask == 0)
			memset(movie->mask, 0, (movie->plane_height / 16) * (movie->plane_width / 16));
		read_more(movie);
		movie->unchanged_blocks = picture_decode(movie->pictures[movie->shown ^ 1], movie->pictures[movie->shown],
			movie->alphas[movie->shown ^ 1], movie->alphas[movie->shown], movie->mask, movie->picture_width, movie->picture_height,
			movie->plane_width, movie->plane_height, data, movie->offsets[movie->frame - 1] & 1, movie->lists, movie->flags, movie->file_flags);
		movie->shown ^= 1;
	}
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->field_b4 = -1;
	movie->decoded_count++;
	movie_start_clock(movie);
	now = movie_get_time();
	movie->decoded_time = now;
	movie->sound_time += sound_done - movie->start_time;
	movie->video_time += now - sound_done;
	movie->io.player_works = 0;
	movie->decoded_frame = movie->frame;
	movie->last_frame = movie->frame;
	return 0;
}

// Goes to the next frame and gets its data; the first one follows the last one. If the sound had run dry, it first fills
// nine tenths of the ring of the file and starts the sound anew. An error in reading is only noticed by movie_decode_frame.
// @retail 0x3e2e50
void __stdcall movie_next_frame(s_movie *movie)
{
	s32 dry = 0;
	u32 i, now;

	if (movie == 0)
		return;
	movie->io.player_works = 1;          // of no use: the same as leaving it 0, but the field is volatile
	movie->left_out = 0;
	movie->io.player_works = 0;
	for (i = 0; i < movie->playing_count; i++)
	{
		if (movie->tracks[i].ran_dry)
		{
			movie->tracks[i].ran_dry = 0;
			if (movie->frame > 1 && (s32)movie->frame <= movie->tracks[i].ending_frame)
				dry = 1;
		}
	}
	if (dry)
	{
		movie->dry_count++;
		job_lock_two(g_feeder, &movie->feed_job, g_reader, &movie->io.job);
		movie_turn_sound_on(movie, 0);
		while (RING_PERCENT(movie) < 90)
		{
			if (!movie->io.read_ahead(&movie->io))
				break;
		}
		movie->sync_time = 0;
		movie->delay = 0;
		movie_turn_sound_on(movie, 1);
		job_unlock(g_feeder, &movie->feed_job);
		job_unlock(g_reader, &movie->io.job);
	}
	movie->io.player_works = 1;
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	now = movie_get_time();
	if (movie->decoded_time != 0)
	{
		movie->show_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
	movie_read_frame(movie, movie->frame >= movie->frame_count ? 1 : movie->frame + 1);
	movie->io.player_works = 0;
}

// Closes a movie, ends the helper threads if this was the last one that needed them, and frees everything, but not a movie in
// the game's memory, nor does it close a file that the game had opened. Null is allowed.
// @retail 0x3e2ff0
void __stdcall movie_close(s_movie *movie)
{
	u32 i;
	s_worker *reader, *feeder;

	if (movie == 0)
		return;
	movie_pause(movie, 1);
	reader = !(movie->flags & k_movie_no_reader) && movie->preloaded == 0 ? g_reader : 0;
	feeder = movie->playing_count != 0 ? g_feeder : 0;
	switch (worker_remove_two_jobs(reader, &movie->io.job, feeder, &movie->feed_job, 1))
	{
	case 1:                    // the threads that have ended
		g_reader = 0;
		break;
	case 2:
		g_feeder = 0;
		break;
	case 3:
		g_feeder = 0;
		g_reader = 0;
		break;
	}
	for (i = 0; i < movie->playing_count; i++)
	{
		movie->tracks[i].close(&movie->tracks[i]);
		track_decoder_close(movie->tracks[i].decoder);
		if (movie->tracks[i].data != 0)
			movie_memory_free(movie->tracks[i].data);
	}
	convert_free_rows();
	if (movie->preloaded != 0)
	{
		if (!(movie->flags & k_movie_in_memory))
			movie_memory_free(movie->preloaded);
	}
	else
	{
		movie->io.close(&movie->io);
		movie_memory_free(movie->ring);
	}
	if (movie->pictures[0] != 0)
		movie_memory_free(movie->pictures[0]);
	memset(movie, 0, sizeof(*movie));
	movie_memory_free(movie);
}
