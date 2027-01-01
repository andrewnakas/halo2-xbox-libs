// The Bink player. Begin with movie_open. Halo calls movie_decode_frame, then movie_next_frame to fetch new input.
// It locks the texture and calls movie_copy for the picture just decoded. It polls movie_wait separately for timing.
// The player also feeds the sound tracks and closes the movie. These functions share static helpers and variables.
// A track number i here indexes the playing tracks in movie->tracks. Its number in the file is
// movie->playing_tracks[i].
// @flags /O2 /QIfist
#include "bink_lib.h"
#include "layout_checks.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void *__cdecl memset(void *, int, unsigned int);

// The start of a file. After it follow four tables: for each track the size that its ring of decoded sound should have
// (movie->track_sizes), for each its type, for each its id, and the offsets of all frames with one more, the end of the last.
typedef struct s_file_header       // 0x2c bytes
{
	u32 marker;                    // 0x0: "BIK" and a letter for the version, k_file_...
	u32 size;                      // 0x4: bytes after this field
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

#define k_uncounted_size 8                   // bytes that s_file_header::size leaves out: the marker and the size itself

#define k_file_f 'fKIB'                      // the versions of the format: "BIKf" ... "BIKi"
#define k_file_g 'gKIB'
#define k_file_h 'hKIB'
#define k_file_i 'iKIB'

#define k_not_set 0xffffffff
#define k_normal_stretch 0x10000             // s_track::frame_stretch of a movie that plays as recorded
#define k_silence_time 750                   // ms before subtracting output latency. The silence target is capped at the decoded ring size.
#define k_most_late_count 3                  // after this many late copy attempts the next late one goes through
#define k_sound_restart_time (5 * 60 * 1000) // ms before a return to frame one can restart sound that is on
#define k_ring_unit 256                      // bytes; the ring of decoded sound is a multiple of this

static char g_movie_error[256];              // text of the last error

// What movie_set_sound_system has chosen.
static sound_system g_sound_system;
static open_track g_sound_open;              // opens a track
static s32 g_open_track_count;               // opened tracks of all movies; never counted down, see movie_set_sound_system

// The helper threads; they exist while a movie needs them.
static s_worker *g_reader;
static s_worker *g_feeder;

// What the next movie is opened with, if its flags say so. In this executable no function is left that sets any of it;
// movie_open only sets it back.
static u32 g_next_frame_rate = k_not_set;    // k_movie_frame_rate
static u32 g_next_frame_rate_divisor;
static u32 g_next_ring_size = k_not_set;     // k_movie_ring_size: bytes
static u32 g_next_read_rate = k_not_set;     // k_movie_read_rate: bytes per second
static u32 g_next_track_count = 1;           // k_movie_chosen_tracks
static u32 g_next_track_ids[8];
static open_file g_next_open_file;           // k_movie_own_files

// Tells where a frame begins in the file; index 0 is the first frame. Bit 0 of an offset says that it is a key frame.
#define OFFSET(movie, index) ((movie)->offsets[index] & ~1)

// Tells how full the ring of the file is, in percent of what it can hold now. If it can hold nothing it is full.
#define RING_PERCENT(movie) (((movie)->io.used + 1) * 100 / ((movie)->io.capacity + 1))

// Gives what the file says about the playing track i: see TRACK_RATE and below it.
#define PLAYING_TYPE(i) (movie->track_types[movie->playing_tracks[i]])

// Returns (a * b) >> bits, with 64 bits for the product.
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

// Counts the request and the reserved bytes in movie->allocated_size before allocating. The count omits padding on `size`
// and includes failed requests. Returns 0 if there is no memory.
// @retail 0x3e0400
static void *movie_allocate(s_movie *movie, u32 size)
{
	movie->allocated_size += movie_memory_reserved_size() + size;
	return movie_memory_allocate_reserved(size);
}

// Copies the last movie error into a shared buffer. The
// text must fit in 255 characters plus a terminator.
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

// Chooses the sound system for the movies that are opened from now on. Returns 1 if it can open tracks. Returns 0 for null, and
// if tracks of another system were opened. If it has no function to open tracks, the one of the last system stays, and the result
// is 1 if there is one. As in the original g_open_track_count does not go down when a movie is closed: once a track has been
// opened, another system is refused for good.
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

// Puts silence in front of the decoded sound of a track, so that at least silence_size bytes are there. Returns how long the
// silence is in milliseconds, 0 if none was needed. For a track that plays 8 bits the result is twice as much, because the ring
// always holds 16; nothing uses it.
// @retail 0x3e04a0
static u32 sound_add_silence(s_track *track)
{
	u32 size, time, part;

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

// Copies `size` bytes of 16-bit samples as unsigned 8-bit ones. Returns the place after them.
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

// Moves decoded sound of all tracks into the sound system, as much as it takes. A track waits until it has more than one chunk
// of sound (wanted_size), except in the last 3/4 second of the movie. Does nothing if the feeder is at work with this movie, or
// if the tracks are not all open yet.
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
			// `size`: as much as was decoded and has room; the ring holds 16 bits for each sample, also if 8 are played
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
			// from the ring to the sound system, in two pieces where the ring ends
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

// Starts the clock that says when each frame is due, if it does not run: the frame that was decoded last is due now.
// @retail 0x3e07f0
static void movie_start_clock(s_movie *movie)
{
	if (movie->sync_time == 0)
	{
		movie->sync_time = movie_get_time();
		movie->sync_frame = movie->decoded_count - 1;
	}
}

// Does the same as OFFSET. A function only for the compiler: with OFFSET it would compute the start of a frame once, and the
// original does it twice (docs/STEERED.md).
static __inline u32 frame_start(u32 offset)
{
	u32 key = offset & 1;

	return offset ^ key;
}

// Gets the packed data of a frame; 1 is the first, and 0 means the same. When the movie returns to the first frame more than 5
// minutes after its first start, or after the last such restart, the next decoding resets the clock and restarts the sound
// if it is on. movie_decode_frame checks for a read error.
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
		movie->io.read_frame(&movie->io, frame, OFFSET(movie, frame), movie->frame_data,
			OFFSET(movie, frame + 1) - frame_start(movie->offsets[frame]));
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->frame = frame + 1;
}

// Returns how many bytes the largest second of a movie takes: `second` frames in a row, the number of frames in a second. `frame`
// gets the first of these frames (0 is the first of the movie), `all_keys` whether all frames of the movie are key frames. For a
// movie that is not longer than a second, the result is what a second takes on the average. As in the original the last second is
// not looked at. By default this estimate is rounded up for the file ring, which can be too small if that second is the largest.
// Each difference of two offsets can be wrong by one, because the bits for key frames are still in them.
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

// Give the movie that a job belongs to.
#define MOVIE_OF_READ_JOB(j) ((s_movie *)((u8 *)(j) - offsetof(s_movie, io.job)))
#define MOVIE_OF_FEED_JOB(j) ((s_movie *)((u8 *)(j) - offsetof(s_movie, feed_job)))

// Returns how urgently the reader should read for this movie. A ring that is less than half full comes before all others, the
// emptiest one first. A fuller one gets one turn in each round, first the movie whose last turn was the longest ago; after its turn
// the result is 0, not at all.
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

// Reads one part of the file ahead: the reader's work for a movie.
// @retail 0x3e0a00
static void __stdcall reader_run(s_job *job, u32 round)
{
	MOVIE_OF_READ_JOB(job)->io.read_ahead(&MOVIE_OF_READ_JOB(job)->io);
	MOVIE_OF_READ_JOB(job)->read_round = round;
}

// The next four are the last functions in s_movie_io. movie_file.c calls them to keep the reader away from the file. If a movie has
// no reader there is nothing to lock: its job has no mutex then.

// Waits until no other thread works with the file of this movie, and locks it.
// @retail 0x3e0a20
static void __stdcall reader_lock(s_movie_io *io)
{
	job_lock(g_reader, &io->job);
}

// Locks the file of this movie if no other thread works with it. Returns 1 if that went well, else 0.
// @retail 0x3e0a40
static s32 __stdcall reader_try_lock(s_movie_io *io)
{
	return job_try_lock(g_reader, &io->job);
}

// Releases the movie's read lock if the reader job has a mutex, doing nothing otherwise.
// @retail 0x3e0a60
static void __stdcall reader_unlock(s_movie_io *io)
{
	job_unlock(g_reader, &io->job);
}


// @retail 0x3e0a80
static void __stdcall reader_yield(s_movie_io *io)
{
	worker_yield();
}

// Returns how urgently the feeder should feed the tracks of this movie. Each movie gets one turn in a round, first the one whose
// last turn was the longest ago; after its turn the result is 0, not at all.
// @retail 0x3e0a90
static u32 __stdcall feeder_get_urgency(s_job *job, u32 round)
{
	if (MOVIE_OF_FEED_JOB(job)->feed_round != round)
		return 0xffffffff - MOVIE_OF_FEED_JOB(job)->feed_round;
	return 0;
}

// Moves the decoded sound of a movie into the sound system: the feeder's work.
// @retail 0x3e0ab0
static void __stdcall feeder_run(s_job *job, u32 round)
{
	s_movie *movie = MOVIE_OF_FEED_JOB(job);

	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->feed_round = round;
}

// ---- the steps of movie_open that have a function of their own, in the order in which they are taken

// Sets how large the picture is on the surface: as the game wants it, else as the file says.
static __forceinline void set_size(s_movie *movie, const s_file_header *header, u32 flags)
{
	if ((flags & k_movie_size) != k_size_as_it_is)
	{
		if (flags & k_movie_size)
			movie->flags |= flags & k_movie_size;
		else
			movie->flags |= header->flags & k_movie_size;
		switch (movie->flags & k_movie_size)
		{
		case k_size_high:
		case k_size_high_gaps:
			movie->height = header->height * 2;
			break;
		case k_size_wide:
			movie->width = header->width * 2;
			break;
		case k_size_both:
		case k_size_wide_gaps:
			movie->width = header->width * 2;
			movie->height = header->height * 2;
			break;
		}
	}
}

// Reserves the memory of a list. The nine sizes are in the memory where the nine addresses go, see reserve_tables.
#define RESERVE_LIST(i) movie_memory_reserve(&movie->lists[i], ((u32 *)movie->lists)[i]);

// Reserves the memory for the small tables of a movie, which are allocated together with it. A movie in the game's memory has the
// tables of the file there already.
static __forceinline void reserve_tables(s_movie *movie, u32 flags)
{
	movie_memory_reserve(&movie->mask, movie->mask_size + 16);
	movie_memory_reserve(&movie->frame_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->sound_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->video_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->show_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->frame_read_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->idle_read_times, movie->history_size * sizeof(u32));
	movie_memory_reserve(&movie->busy_read_times, movie->history_size * sizeof(u32));
	// one track at least: the clock uses its frame_stretch
	movie_memory_reserve(&movie->tracks, (g_next_track_count ? g_next_track_count : 1) * sizeof(s_track));
	movie_memory_reserve(&movie->playing_tracks, g_next_track_count * sizeof(s32));
	// the sizes of the nine lists are where their addresses go
	list_get_sizes((u32 *)movie->lists, movie->plane_width);
	RESERVE_LIST(_list_types)
	RESERVE_LIST(_list_doubled_types)
	RESERVE_LIST(_list_colors)
	RESERVE_LIST(_list_patterns)
	RESERVE_LIST(_list_motion_x)
	RESERVE_LIST(_list_motion_y)
	RESERVE_LIST(_list_first_values)
	RESERVE_LIST(_list_first_differences)
	RESERVE_LIST(_list_runs)
	if (!(flags & k_movie_in_memory))
	{
		movie_memory_reserve(&movie->offsets, (movie->offset_count + 1) * sizeof(u32));
		movie_memory_reserve(&movie->track_sizes, movie->track_count * sizeof(u32));
		movie_memory_reserve(&movie->track_types, movie->track_count * sizeof(u32));
		movie_memory_reserve(&movie->track_ids, movie->track_count * sizeof(u32));
	}
}

// Gets the four tables that are after the header. In the game's memory they are used where they are.
static __forceinline void read_file_tables(s_movie *movie, const char *name, u32 flags)
{
	if (flags & k_movie_in_memory)
	{
		movie->track_sizes = (u32 *)(name + sizeof(s_file_header));
		movie->track_types = (u32 *)(name + sizeof(s_file_header) + movie->track_count * sizeof(u32));
		movie->track_ids = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 2 * sizeof(u32));
		movie->offsets = (u32 *)(name + sizeof(s_file_header) + movie->track_count * 3 * sizeof(u32));
	}
	else
	{
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_sizes, movie->track_count * sizeof(u32));
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_types, movie->track_count * sizeof(u32));
		movie->io.read_header(&movie->io, k_where_it_is, movie->track_ids, movie->track_count * sizeof(u32));
		movie->io.read_header(&movie->io, k_where_it_is, movie->offsets, (movie->offset_count + 1) * sizeof(u32));
	}
}

// The bytes of a picture: the brightness, and after it the two color planes.
#define PICTURE_SIZE(movie) \
	((movie)->plane_height * (movie)->plane_width + (movie)->color_height * (movie)->color_width * 2)

// Reserves the memory for the transparency and for the second picture. The second ones are only needed for frames that build on the
// one before, so not if all frames are key frames.
static __forceinline void reserve_pictures(s_movie *movie, s32 all_keys)
{
	if (movie->flags & k_movie_alpha)
	{
		movie_memory_reserve(&movie->alphas[0], movie->plane_height * movie->plane_width);
		if (!all_keys)
			movie_memory_reserve(&movie->alphas[1], movie->plane_height * movie->plane_width);
	}
	if (!all_keys)
		movie_memory_reserve(&movie->pictures[1], PICTURE_SIZE(movie));
}

// Finds the tracks that are to play, in the order of their ids in g_next_track_ids, and notes their numbers in the file; an id that
// the file does not have is passed over. The choice for the next movie is the id 0 again.
static __forceinline void choose_tracks(s_movie *movie)
{
	u32 wanted, track;

	movie->playing_count = 0;
	if (movie->track_count != 0 && g_next_track_count != 0)
	{
		for (wanted = 0; wanted < g_next_track_count; wanted++)
		{
			for (track = 0; (s32)track < movie->track_count; track++)
			{
				if (movie->track_ids[track] == g_next_track_ids[wanted])
				{
					movie->playing_tracks[movie->playing_count] = track;
					movie->playing_count++;
					break;
				}
			}
		}
	}
	g_next_track_ids[0] = 0;
	g_next_track_count = 1;
}

// Opens these tracks: the sound system, the ring of decoded sound, the decoder. A track without the first or the second is taken
// out of the list; one without a decoder stays, see movie_open. `local` is the record in which movie_open has prepared the movie;
// `movie` is a copy of it.
static __forceinline void open_tracks(s_movie *movie, const s_movie *local)
{
	u32 i, rate;

	for (i = 0; i < movie->playing_count;)
	{
		movie->tracks[i].data = 0;
		if (PLAYING_TYPE(i) & k_track_playable)
		{
			// without a choice of the game the usual sound system plays
			if (g_sound_open == 0)
				movie_set_sound_system(sound_output_system, 0);
			if (g_sound_open != 0)
			{
				// at another frame rate than the file's the sound plays that much faster or slower
				rate = TRACK_RATE(PLAYING_TYPE(i));
				if (local->frame_rate != 0 && local->frame_rate_divisor != 0)
					rate = (u32)ROUNDED((float)(s32)rate * (s32)local->file_rate_divisor * (s32)local->frame_rate
						/ ((float)(s32)local->file_rate * (s32)local->frame_rate_divisor));
				if (g_sound_open(&movie->tracks[i], rate, TRACK_BITS(PLAYING_TYPE(i)),
					TRACK_CHANNELS(PLAYING_TYPE(i)), movie->flags, movie))
				{
					if (movie->tracks[i].size_mask == 0)
						movie->tracks[i].size_mask = 0xffffffff;          // any size
					// the ring of decoded sound; without memory for it the track does not play
					movie->tracks[i].size = ROUND_UP(movie->track_sizes[movie->playing_tracks[i]], k_ring_unit);
					movie->tracks[i].data = (u8 *)movie_allocate(movie, movie->tracks[i].size);
					if (movie->tracks[i].data == 0)
						movie->tracks[i].close(&movie->tracks[i]);
					else
					{
						g_open_track_count++;
						movie->tracks[i].to_8_bits = TRACK_BITS(PLAYING_TYPE(i)) == 8;
						movie->tracks[i].data_end = movie->tracks[i].data + movie->tracks[i].size;
						movie->tracks[i].write = movie->tracks[i].data;
						movie->tracks[i].read = movie->tracks[i].data;
						movie->tracks[i].silence_size = multiply_divide(rate * TRACK_CHANNELS(PLAYING_TYPE(i)) * 2,
							k_silence_time - movie->tracks[i].latency, 1000) & ~3;
						if (movie->tracks[i].silence_size > movie->tracks[i].size)
							movie->tracks[i].silence_size = movie->tracks[i].size;
						movie->tracks[i].decoder = track_decoder_open(TRACK_RATE(PLAYING_TYPE(i)),
							TRACK_CHANNELS(PLAYING_TYPE(i)),
							!(PLAYING_TYPE(i) & k_track_not_cosine) && (PLAYING_TYPE(i) & k_track_is_cosine));
						movie->tracks[i].ending_frame = movie->frame_count - movie->file_rate * 3 / (movie->file_rate_divisor * 4);
						movie->tracks[i].filled = 0;
					}
				}
			}
		}
		if (movie->tracks[i].frame_stretch == 0)
			movie->tracks[i].frame_stretch = k_normal_stretch;
		if (movie->tracks[i].data == 0)
		{
			movie->playing_count--;
			memcpy(&movie->playing_tracks[i], &movie->playing_tracks[i + 1], (movie->playing_count - i) * sizeof(s32));
		}
		else
			i++;
	}
}

// Starts the feeder for playing tracks unless the first track declines it. Starts the reader unless k_movie_no_reader is set
// or the movie is already in memory. Installs the file lock functions in either case.
static __forceinline void start_helpers(s_movie *movie)
{
	if (movie->playing_count != 0)
	{
		movie->sound_on = 1;
		if (movie->tracks[0].no_feeder == 0)
		{
			if (g_feeder == 0)
			{
				g_feeder = worker_create(-13);          // about 13 times a second, with a priority below normal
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
}

// ----

// Opens a movie and gets the data of its first frame. `name` is the file's name, or with a flag an open file or the movie itself
// in memory, which must stay until movie_close. Returns 0 on failure and keeps a text that says why; a file that the game had
// opened stays open then. A first frame that cannot be read whole is no failure here: movie_decode_frame returns 1 for it. A
// track that cannot be played is left out, and is no failure. As in the original the movie can keep a track even when
// there was no memory for its decoder. The caller must give a movie with a frame rate and divisor above 0.
// Two threads must not open movies at the same time, because all movies share the settings for the next one
// and the list of memory_reserve.c.
// @retail 0x3e0af0
s_movie *__stdcall movie_open(const char *name, u32 flags)
{
	s_file_header header;
	s_movie local;
	s_movie *movie;
	open_file open = movie_file_open;
	u32 size, slow_rate, plane_height;
	s32 all_keys;

	if (!(flags & k_movie_chosen_tracks))
	{
		g_next_track_count = 1;
		g_next_track_ids[0] = 0;
	}
	memset(&local, 0, sizeof(local));
	local.open_time = movie_get_time();
	g_movie_error[0] = 0;
	// the header, from memory or from the file
	if (flags & k_movie_in_memory)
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

	// what the header says: first the sizes of the picture and its planes
	local.width = header.width;
	local.height = header.height;
	local.picture_width = header.width;
	local.picture_height = header.height;
	local.file_flags = header.flags;
	local.color_width = ROUND_UP((header.width + 1) / 2, 8);
	local.color_height = ROUND_UP((header.height + 1) / 2, 8);
	local.plane_width = local.color_width * 2;
	plane_height = local.color_height * 2;
	local.plane_height = plane_height;
	local.mask_pitch = local.plane_width / 16;
	local.flags = ((header.flags & k_movie_gray) | flags) & ~k_movie_size;
	if (!(header.flags & k_movie_alpha))
		local.flags &= ~k_movie_alpha;
	set_size(&local, &header, flags);
	// what is different in older versions of the format
	if (header.marker == k_file_f || header.marker == k_file_g)
		local.flags |= k_movie_old | k_movie_swap_red_blue;
	else if (header.marker == k_file_h)
		local.flags |= k_movie_old;
	local.frame_count = header.frame_count;
	local.offset_count = header.offset_count;
	// the frame rate and the other numbers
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
	local.many_unchanged = local.mask_size / 4;          // threshold for copying marked blocks unless k_movie_copy_all is set
	local.history_size = (header.frame_rate + header.frame_rate_divisor / 2) / header.frame_rate_divisor;
	if (local.history_size == 0)
		local.history_size = 1;

	// one block for the movie and its small tables
	reserve_tables(&local, flags);
	movie = (s_movie *)movie_allocate(&local, sizeof(s_movie));
	if (movie == 0)
		goto no_memory;
	// Point the file reader back at the permanent movie before reading its tables.
	*movie = local;
	movie->io.movie = movie;
	movie->sound_times[0] = 0;
	movie->video_times[0] = 0;
	movie->show_times[0] = 0;
	movie->frame_read_times[0] = 0;
	movie->idle_read_times[0] = 0;
	movie->busy_read_times[0] = 0;
	read_file_tables(movie, name, flags);
	// Independent frames can share one picture buffer. Other frames need the previous picture during decoding.
	movie->second_size = find_largest_second(movie->offsets, movie->frame_count, movie->history_size, &movie->second_frame, &all_keys);
	reserve_pictures(movie, all_keys);
	movie->pictures[0] = movie_allocate(movie, PICTURE_SIZE(movie));
	if (movie->pictures[0] == 0)
		goto free_movie;
	if (all_keys)
	{
		movie->pictures[1] = movie->pictures[0];
		movie->alphas[1] = movie->alphas[0];
	}
	// Packed input uses a separate ring by default. Its size starts with the estimate from find_largest_second.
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
	if (flags & k_movie_in_memory)
		movie->preloaded = (u8 *)name + OFFSET(movie, 0);
	else
	{
		movie->ring_size = movie->io.round_ring_size(&movie->io, movie->ring_size);
		// if the ring is nearly as large as the file, preload the frame data
		if (movie->ring_size >= movie->file_size * 9 / 10)
		{
			flags |= k_movie_preload;
			movie->flags |= k_movie_preload;
		}
		if (flags & k_movie_preload)
		{
			size = movie->file_size - OFFSET(movie, 0) + k_uncounted_size;
			movie->preloaded = (u8 *)movie_allocate(movie, size);
			if (movie->preloaded == 0)
			{
				// This frees nothing: the address of the pictures is in `movie`, that in `local` is always null. As in the original the
				// pictures stay allocated when there is no memory for the file
				movie_memory_free(local.pictures[0]);
				goto free_movie;
			}
			movie->io.set_ring(&movie->io, 0, 0, movie->file_size + k_uncounted_size, slow_rate);
			movie->io.read_frame(&movie->io, 0, OFFSET(movie, 0), movie->preloaded, size);
			movie->io.close(&movie->io);
			movie->io.frame_time = 0;
		}
		else
		{
			movie_memory_reserve(&movie->frame_data, movie->largest_frame);      // Reserve one frame alongside the ring.
			movie->ring = movie_allocate(movie, movie->ring_size);
			if (movie->ring == 0)
				movie->ring_size = 0;
			movie->io.set_ring(&movie->io, movie->ring, movie->ring_size, movie->file_size + k_uncounted_size, slow_rate);
		}
	}

	// a byte after the mask; nothing here reads it
	movie->mask[movie->mask_size] = 0;
	movie->frame = 0xffffffff;          // none yet
	if (movie->frame_rate != 0)
		movie->two_frames = multiply_divide(2000, movie->frame_rate_divisor, movie->frame_rate);
	else
		movie->two_frames = 2000;
	movie->video_on = 1;
	movie_read_frame(movie, 1);          // Set frame and frame_data before the optional ring fill. No picture is decoded yet.
	movie->open_time = movie_get_time() - movie->open_time;
	movie->tracks[0].frame_stretch = k_normal_stretch;          // the clock uses it even if no track plays
	choose_tracks(movie);      // Open the selected tracks before starting the threads that use them.
	open_tracks(movie, &local);
	start_helpers(movie);
	// fills the ring of the file. If the reader is at work with it, the result is -1 and the loop asks again
	if (movie->preloaded == 0 && !(flags & k_movie_no_fill))
	{
		while (movie->io.read_ahead(&movie->io))
			;
	}
	return movie;

free_movie:      // Picture or preload allocation failed.
	movie_memory_free(movie);
no_memory:      // Failure to allocate the movie skips the first cleanup step.
	movie_set_error("Out of memory.");
failed:      // Header and allocation errors both come here to close the file if one was opened.
	if (!(flags & k_movie_in_memory))
		local.io.close(&local.io);
	return 0;
}

// Reads the next part of the file, unless another thread has locked the reader's job for this movie. Returns 0 if one has, else
// 1, also if there was nothing to read.
static __forceinline s32 try_read_ahead(s_movie *movie)
{
	if (!job_try_lock(g_reader, &movie->io.job))
		return 0;
	movie->io.read_ahead(&movie->io);
	job_unlock(g_reader, &movie->io.job);
	return 1;
}

// Reads the next part of the file in between, if less than three quarters of the ring are filled and no other thread is reading
// ahead at the moment. If the reader has locked its job for this movie, lets it run instead.
static __forceinline void read_more(s_movie *movie)
{
	if (movie->preloaded == 0 && movie->io.reads_ahead == 0)
	{
		if (RING_PERCENT(movie) < 75)
		{
			if (!try_read_ahead(movie) && !(movie->flags & k_movie_no_reader))
				worker_yield();
		}
	}
}

// Stops the clock, and forgets how far the picture may stay behind it. The next movie_start_clock starts it again.
static __forceinline void movie_reset_clock(s_movie *movie)
{
	movie->sync_time = 0;
	movie->delay = 0;
}

// Returns when the next frame is due, in milliseconds after movie->sync_time. The movie must have a frame rate.
static __forceinline u32 frame_due(s_movie *movie)
{
	u32 due = multiply_divide((movie->decoded_count - movie->sync_frame) * 1000, movie->frame_rate_divisor, movie->frame_rate);

	return scale_shift(due, movie->tracks[0].frame_stretch, 16);
}

// Adds the time from the end of the last decoding up to `now` to movie->show_time, if that was not done yet.
static __inline void end_showing(s_movie *movie, u32 now)
{
	if (movie->decoded_time != 0)
	{
		movie->show_time += now - movie->decoded_time;
		movie->decoded_time = 0;
	}
}

// Calls one of the functions movie_copy_picture_... or movie_copy_blocks_... of bink_lib.h.
#define PICTURE(copy) copy(to, x, y, pitch, movie->pictures[movie->shown], from_x, from_y, width, height, \
	movie->plane_width, movie->plane_height, movie->alphas[movie->shown], flags)
#define BLOCKS(copy) copy(to, x, y, pitch, movie->mask, movie->mask_pitch, movie->pictures[movie->shown], from_x, from_y, \
	width, height, movie->plane_width, movie->plane_height, movie->alphas[movie->shown], flags)

// Calls the function for the pixel format of the surface: movie_copy_picture_rgba32 and so on with (PICTURE, picture),
// movie_copy_blocks_rgba32 and so on with (BLOCKS, blocks). If no transparency was decoded, a surface with transparency is filled
// like one without.
#define COPY_IN_FORMAT(CALL, kind) \
	switch (surface) \
	{ \
	case k_surface_32_alpha: \
		if (movie->alphas[0] != 0) \
		{ \
			CALL(movie_copy_##kind##_rgba32); \
			break; \
		} \
		/* falls through */ \
	case k_surface_32: \
		CALL(movie_copy_##kind##_rgb32); \
		break; \
	case k_surface_5551: \
		if (movie->alphas[0] != 0) \
		{ \
			CALL(movie_copy_##kind##_rgba5551); \
			break; \
		} \
		goto kind##_16; \
	case k_surface_4444: \
		if (movie->alphas[0] != 0) \
		{ \
			CALL(movie_copy_##kind##_rgba4444); \
			break; \
		} \
		/* falls through */ \
	case k_surface_555: \
	case k_surface_565: \
	case k_surface_556: \
	case k_surface_466: \
	kind##_16: \
		CALL(movie_copy_##kind##_rgb16); \
		break; \
	case k_surface_yuy2: \
		CALL(movie_copy_##kind##_yuy2); \
		break; \
	}

// Copies a part of the current picture to a surface, to the place `x`, `y`. Returns 1 if the picture was left out because it is
// late, or was late and copied only because of k_movie_no_skip; else 0.
//
// The part (from_x, from_y, width, height) is given in pixels of the enlarged picture. `flags` holds the pixel format (k_surface_...,
// another number copies nothing) and flags of movie_copy. `pitch` is the number of bytes from row to row, less than 0 for a surface
// that is upside down; only then to_height, the number of its rows, is used.
//
// If enough blocks stayed the same, only the changed ones are copied, and the edges that whole blocks do not cover. The surface must
// still hold the last picture then, and the part should begin at multiples of 16 pixels of the packed picture, which are counted
// before it is enlarged; with k_size_half_rows more is needed, see convert_blocks. Or k_movie_copy_all must be set: that copies the
// whole part.
//
// With an open track and a frame rate, an unpaused movie checks how late the next frame is after subtracting movie->delay.
// More than two frames late, it skips the picture unless k_movie_no_skip is set. Every fourth late copy attempt goes through
// and resets the count. A frame due now or up to two frames ago also resets the count. An early frame leaves it alone.
// With k_movie_no_skip each part of a late picture counts separately when the caller copies it in parts.
// The time and the allowance are in milliseconds.
// @retail 0x3e1a10
s32 __stdcall movie_copy_part(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 from_x, u32 from_y, u32 width,
	u32 height, u32 flags)
{
	s32 late = 0;
	s32 whole;
	u32 surface, now, due, time;

	if (movie == 0)
		return 0;
	if (to == 0)
		return 0;
	// from the enlarged picture to the one that was packed, and no further than its edges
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
		// the surface is upside down: the rows are written from its end
		to -= (s32)((to_height - y - 1) * pitch);
		y = 0;
	}
	// an open track counts even with sound turned off
	if (movie->playing_count != 0 && movie->frame_rate != 0 && movie->paused == 0)
	{
		movie_start_clock(movie);
		now = movie_get_time();
		due = frame_due(movie);
		time = now - movie->delay - movie->sync_time;
		if (time >= due)
		{
			time -= due;
			if (time > movie->two_frames)
			{
				movie->late_count++;
				// After three late copy attempts this one goes through. As in the original keep_mask stays 1 if pictures were left
				// out: the next one copies the changes of this one again, which only takes time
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
			// Both early pictures and those within the delay allowance clear the mask on the next decode.
			movie->keep_mask = 0;
		}
	}
	read_more(movie);
	movie->copy_flags = flags;
	// Use the mask only when enough blocks stayed unchanged and the caller allows a partial copy.
	whole = (flags & k_movie_copy_all) || movie->unchanged_blocks < movie->many_unchanged;
	if (whole)
		COPY_IN_FORMAT(PICTURE, picture)
	else
		COPY_IN_FORMAT(BLOCKS, blocks)
	movie->io.player_works = 0;
	return late;
}

// Measures how long the last decoded frame took, from the start of its decoding up to `time`. If that is one of the two longest
// times, keeps it together with movie->frame, which after movie_next_frame is the number of the frame after it. Does nothing if
// the frame was measured already.
// @retail 0x3e22d0
static void movie_end_frame(s_movie *movie, u32 time)
{
	if (movie->measured_from != 0)
	{
		time -= movie->measured_from;
		movie->measured_from = 0;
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

// Returns 1 as long as the next frame is not due, and uses the time to read ahead; else 0. The clock does not count in these
// cases, of which the first one that fits decides:
//   no movie, or an error                                  0
//   no frame was decoded yet, and the movie is not paused  0
//   paused, or tracks open with sound turned off           1
//   the movie has no frame rate                            0
// If the next frame is over two frames late, a silent movie restarts its clock. With sound, the remaining lateness replaces
// movie->delay. Each time a frame is due the player subtracts delay_step, which can round down to zero milliseconds.
// @retail 0x3e2330
s32 __stdcall movie_wait(s_movie *movie)
{
	u32 sync, now;
	s32 due, time;

	if (movie == 0)
		return 0;
	if ((movie->decoded_count == 0 && movie->paused == 0) || movie->error)
		return 0;
	// the clock, the sound, and the times of the frame before
	sync = movie->sync_time;
	if (sync == 0)
	{
		movie_start_clock(movie);
		sync = movie->sync_time;
	}
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	now = movie_get_time();
	end_showing(movie, now);
	movie_end_frame(movie, now);
	// is the next frame due? If it is late, that is taken back or, with sound, allowed for the time being
	if (movie->paused == 0 && (movie->playing_count == 0 || movie->sound_on))
	{
		if (movie->frame_rate == 0)
			return 0;
		due = frame_due(movie);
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
					// The picture may stay this far behind. The steps take that back in about a second; but a step is rounded
					// down, and with 0, for a delay of fewer milliseconds than there are frames in a second, the delay stays.
					// As in the original a delay that is still there is not in `time`, and is lost: after two stalls in a row
					// the picture counts as late by the first one.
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
	// there is time left: reads ahead
	if (movie->preloaded == 0)
		try_read_ahead(movie);
	return 1;
}

// Pauses the movie and its sound for nonzero `pause`. Zero resumes it and resets the clock only if it was paused.
// Returns `pause`, or 0 without a movie.
// @retail 0x3e2530
s32 __stdcall movie_pause(s_movie *movie, s32 pause)
{
	u32 now, i;

	if (movie == 0)
		return 0;
	now = movie_get_time();
	end_showing(movie, now);
	movie_end_frame(movie, now);
	if (pause == 0 && movie->paused != 0)
	{
		movie_reset_clock(movie);
	}
	movie->paused = pause;
	for (i = 0; i < movie->playing_count; i++)
		movie->tracks[i].pause(&movie->tracks[i], pause);
	if (movie->decoded_count != 0 && movie->playing_count != 0)
		movie_feed_sounds(movie);
	return movie->paused;
}

// Returns the number i of the playing track that has this id in the file, -1 if none has.
// @retail 0x3e25f0
static s32 movie_find_track_by_id(s_movie *movie, u32 id)
{
	s32 i;

	for (i = 0; i < (s32)movie->playing_count; i++)
		if (movie->track_ids[movie->playing_tracks[i]] == id)
			return i;
	return -1;
}

// Sets the mix bins that a track goes to: `count` numbers in `bins`, see sound_output_set_mixbins. `id` is the track's id in the
// file. Does nothing if the track does not play.
// @retail 0x3e2630
void __stdcall movie_set_mixbins(s_movie *movie, u32 id, const u32 *bins, u32 count)
{
	s32 i;

	if (movie != 0 && movie->playing_count != 0)
	{
		i = movie_find_track_by_id(movie, id);
		if (i != -1 && movie->tracks[i].set_mixbins != 0)
			movie->tracks[i].set_mixbins(&movie->tracks[i], bins, count);
	}
}

// Sets how loud a track is in each of its mix bins: `count` numbers in `bins` and as many volumes, see
// sound_output_set_mixbin_volumes. `id` is the track's id in the file. Does nothing if the track does not play.
// @retail 0x3e2680
void __stdcall movie_set_mixbin_volumes(s_movie *movie, u32 id, const u32 *bins, const s32 *volumes, u32 count)
{
	s32 i;

	if (movie != 0 && movie->playing_count != 0)
	{
		i = movie_find_track_by_id(movie, id);
		if (i != -1 && movie->tracks[i].set_mixbin_volumes != 0)
			movie->tracks[i].set_mixbin_volumes(&movie->tracks[i], bins, volumes, count);
	}
}

// Turns one track on or off. Returns whether it is on now, and sets `any` to 1 if it is. When the sound goes off, the first
// track to report it has its ring emptied and movie->sound_on goes to zero. The ring gets some silence for the next start
// unless the first frame waits to be decoded.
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

// Turns the sound of a movie on or off. Returns 1 if any track callback reports sound on, else 0. When sound goes on, the clock
// starts over. When it goes off, only the first track to report it has its ring emptied. Others can keep old sound.
// In this executable a movie never plays more than one track.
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
					movie_reset_clock(movie);
				}
			}
		}
		if (locked)
			job_unlock(g_feeder, &movie->feed_job);
	}
	return any;
}

// Sets the functions that allocate and free memory. If `allocate` is null, malloc and free are used; if not, `release` must not be
// null either.
// @retail 0x3e2820
void __stdcall movie_set_memory_functions(allocate_block allocate, free_block release)
{
	movie_memory_set_functions(allocate, release);
}

// Copies the whole current picture to a surface, to the place `x`, `y`; movie_copy_part explains the parameters. Returns 1 if the
// picture came too late and was left out, or was late and copied only because of k_movie_no_skip; else 0.
// @retail 0x3e2830
s32 __stdcall movie_copy(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 flags)
{
	return movie_copy_part(movie, to, pitch, to_height, x, y, 0, 0, movie->width, movie->height, flags);
}

// Returns the number i of the playing track that is the one with the number `track` in the file, -1 if that one does not play.
static __inline s32 find_track_by_number(s_movie *movie, s32 track)
{
	s32 i;

	for (i = 0; i < (s32)movie->playing_count; i++)
		if (movie->playing_tracks[i] == track)
			return i;
	return -1;
}

// Notes the times so far in the history of the last second. Returns the entry of the frame before.
static __forceinline s32 note_times(s_movie *movie)
{
	s32 previous = movie->history_at;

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
	return previous;
}

// Decodes the sound and the picture of the current frame. If that is done already, it only returns 0. Sound that finds no room
// pushes out the oldest. Returns 1 if the file could not be read, now or before, and decodes nothing then; else 0.
// @retail 0x3e2870
s32 __stdcall movie_decode_frame(s_movie *movie)
{
	s32 locked = 0;
	s32 file_track, playing_track, previous;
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
		movie_reset_clock(movie);
	}
	movie->left_out = 0;
	movie->io.player_works = 1;
	movie->start_time = movie_get_time();
	previous = note_times(movie);
	if (movie->first_time == 0)
	{
		// the first frame counts as if one more had gone before
		movie->frame_times[previous] = movie->start_time - multiply_divide(1000, movie->file_rate_divisor, movie->file_rate);
		movie->first_time = movie->start_time;
		movie->io.busy_time = 0;
		movie->io.idle_time = 0;
	}
	else if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->measured_from = movie->start_time;
	data = movie->frame_data;          // Only the local cursor moves through this frame.
	if (movie->io.error)
		movie->error = 1;
	if (movie->error)
		return 1;          // player_works stays 1, but after an error the reader does nothing and measures nothing
	// Each track starts with its packed size. The outer loop advances `data` past every track, even one that does not play.
	// Inside a playing track, `in` advances one packed block at a time. `left` counts decoded bytes still needed.
	for (file_track = 0; file_track < movie->track_count; file_track++)
	{
		size = *(u32 *)data;
		data += sizeof(u32);
		playing_track = find_track_by_number(movie, file_track);
		if (playing_track != -1 && size != 0)
		{
			u8 *in = data;
			u32 left = *(u32 *)in;

			in += sizeof(u32);
			// Lock the feeder once for all the playing tracks, starting with the first one that has data.
			if (!locked)
			{
				locked = 1;
				job_lock(g_feeder, &movie->feed_job);
			}
			while (left != 0)
			{
				u8 *out;
				u32 out_size, space, over, part;

				space = movie->tracks[playing_track].size - movie->tracks[playing_track].filled;
				track_decoder_decode(movie->tracks[playing_track].decoder, &out, &out_size, in, &in);
				if (out_size > left)
					out_size = left;
				left -= out_size;
				if (out_size > space)
				{
					// no room: the oldest sound goes
					over = out_size - space;
					movie->tracks[playing_track].read += over;
					add_to(&movie->tracks[playing_track].filled, -(s32)over);
					if (movie->tracks[playing_track].read > movie->tracks[playing_track].data_end)
						movie->tracks[playing_track].read -= movie->tracks[playing_track].size;
				}
				add_to(&movie->tracks[playing_track].filled, out_size);
				// after the newest sound in the ring, in two pieces where the ring ends
				part = movie->tracks[playing_track].data_end - movie->tracks[playing_track].write;
				if (part < out_size)
				{
					if (part != 0)
					{
						memcpy(movie->tracks[playing_track].write, out, part);
						out_size -= part;
						out += part;
					}
					memcpy(movie->tracks[playing_track].data, out, out_size);
					movie->tracks[playing_track].write = movie->tracks[playing_track].data + out_size;
				}
				else
				{
					memcpy(movie->tracks[playing_track].write, out, out_size);
					movie->tracks[playing_track].write += out_size;
				}
			}
		}
		data += size;
	}
	if (locked)
		job_unlock(g_feeder, &movie->feed_job);
	sound_done = movie_get_time();
	// data now points to the picture. Decode into the other slot using the picture at shown.
	if (movie->video_on)
	{
		if (movie->keep_mask == 0)
			memset(movie->mask, 0, (movie->plane_height / 16) * (movie->plane_width / 16));
		read_more(movie);
		movie->unchanged_blocks = picture_decode(movie->pictures[movie->shown ^ 1], movie->pictures[movie->shown],
			movie->alphas[movie->shown ^ 1], movie->alphas[movie->shown], movie->mask, movie->picture_width, movie->picture_height,
			movie->plane_width, movie->plane_height, data, movie->offsets[movie->frame - 1] & 1, movie->lists, movie->flags,
			movie->file_flags);
		movie->shown ^= 1;          // movie_copy reads this slot even after movie_next_frame advances frame.
	}
	// this frame is done: the clock, and how long sound and picture took
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	movie->unused_b4 = -1;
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

// Goes to the next frame and gets its data. The first follows the last. If a track reports that it ran dry after frame one
// and before the last 3/4 second, sound goes off while the player tries to bring the file ring to 90 percent.
// It stops filling sooner if read_ahead returns 0. movie_decode_frame reports read errors.
// @retail 0x3e2e50
void __stdcall movie_next_frame(s_movie *movie)
{
	s32 dry = 0;
	u32 i, now;

	if (movie == 0)
		return;
	movie->io.player_works = 1;          // for a moment only; the reader's time counts as busy_time if it sees this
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
		movie_reset_clock(movie);
		movie_turn_sound_on(movie, 1);
		job_unlock(g_feeder, &movie->feed_job);
		job_unlock(g_reader, &movie->io.job);
	}
	movie->io.player_works = 1;
	if (movie->playing_count != 0)
		movie_feed_sounds(movie);
	now = movie_get_time();
	end_showing(movie, now);
	movie_read_frame(movie, movie->frame >= movie->frame_count ? 1 : movie->frame + 1);
	movie->io.player_works = 0;
}

// Closes a movie: its tracks, its file and its memory, and the helper threads if no other movie needs them. A movie in the game's
// memory stays there, and a file that the game had opened stays open. Null is allowed.
// @retail 0x3e2ff0
void __stdcall movie_close(s_movie *movie)
{
	u32 i;
	s_worker *reader, *feeder;

	if (movie == 0)
		return;
	// the helper threads lose their jobs; one without any job ends
	movie_pause(movie, 1);
	reader = !(movie->flags & k_movie_no_reader) && movie->preloaded == 0 ? g_reader : 0;
	feeder = movie->playing_count != 0 ? g_feeder : 0;
	switch (worker_remove_two_jobs(reader, &movie->io.job, feeder, &movie->feed_job, 1))
	{
	case k_first_worker_ended:
		g_reader = 0;
		break;
	case k_second_worker_ended:
		g_feeder = 0;
		break;
	case k_first_worker_ended | k_second_worker_ended:
		g_feeder = 0;
		g_reader = 0;
		break;
	}
	// the tracks, then the file and its memory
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
