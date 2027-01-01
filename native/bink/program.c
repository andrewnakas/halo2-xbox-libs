// The Bink test driver reads a film and a list of playback steps from tests/test_bink.py. Start at main and follow play.
// It reports each decoded frame, surface copy, sound block and system request. A simulated clock and explicit turns for
// the reader and sound threads make the sequence repeatable.
#include "message.h"
#include "rounding.h"
#include "compare_values.h"
#include "bink_lib.h"
#include "win32_functions.h"

#define WAIT_TIMEOUT 0x102                 // Win32: the time to wait is over
#define k_bytes_at_once 0x1000             // the most sound that the player can hand over at once

s_movie *movie_open(const char *name, u32 flags);
s32 movie_decode_frame(s_movie *movie);
s32 movie_copy_part(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 from_x, u32 from_y, u32 width, u32 height, u32 flags);
void movie_next_frame(s_movie *movie);
s32 movie_wait(s_movie *movie);
void movie_close(s_movie *movie);
s32 movie_set_sound_system(sound_system system, void *parameter);
void movie_set_memory_functions(allocate_block allocate, free_block release);
s32 movie_copy(s_movie *movie, u8 *to, s32 pitch, u32 to_height, u32 x, u32 y, u32 flags);
s32 movie_pause(s_movie *movie, s32 pause);
s32 movie_turn_sound_on(s_movie *movie, s32 on);
void movie_set_mixbins(s_movie *movie, u32 id, const u32 *bins, u32 count);
void movie_set_mixbin_volumes(s_movie *movie, u32 id, const u32 *bins, const s32 *volumes, u32 count);
void rdft(u32 count, s32 sign, float *data, s32 *work, float *table);

// What is different in a case, as the test sends it.
typedef struct s_settings
{
	u32 start;                 // the film begins so many bytes after the start of the file, which the game has opened then
	u32 refusals;              // so often the file cannot be opened
	u32 memory;                // 0 = enough; 1 = the game has none for each third block, so malloc is asked; 2 + n = after n blocks nobody has any
	u32 has_no_counter;        // the processor has no counter for the clock
	u32 wants_feeder;          // the sound output wants the helper thread for sound
	u32 others;                // 0 = nobody else has a mutex when the player looks; else the first of the numbers that decide it
	u32 ring_time;             // the milliseconds that the sound output holds if it is to play, or 0 if it only collects
	u32 stamps;                // between two time stamps lie random numbers; 1: more and more each time, 2: fewer and fewer
} s_settings;
static s_settings g_settings;

// All that the player asks of the system and of the sound output but data and time, as rows of numbers: what, and with which arguments.
enum
{
	_asked_thread, _asked_priority, _asked_resume, _asked_mutex, _asked_release, _asked_event, _asked_set, _asked_wait, _asked_wait_for_two, _asked_sleep,
	_asked_close, _asked_bins, _asked_volumes, _asked_pause, _asked_sound, _asked_file
};
static u32 g_asked[100000], g_asked_count;

static void note(u32 request, u32 first, u32 second, u32 third)
{
	if (g_asked_count + 4 > sizeof(g_asked) / sizeof(g_asked[0]))
		give_up("the player asks too often");
	g_asked[g_asked_count++] = request;
	g_asked[g_asked_count++] = first;
	g_asked[g_asked_count++] = second;
	g_asked[g_asked_count++] = third;
}

// ---- what a port gives

// Each counter read advances the clock. GetTickCount advances it only when the counter is unavailable.
#define k_ticks_per_second 1000000
static __int64 g_ticks;
static u32 g_ticks_each;

s32 QueryPerformanceFrequency(__int64 *frequency)
{
	*frequency = k_ticks_per_second;
	return !g_settings.has_no_counter;
}

s32 QueryPerformanceCounter(__int64 *counter)
{
	g_ticks += g_ticks_each;
	*counter = g_ticks;
	return 1;
}

unsigned long GetTickCount(void)
{
	if (g_settings.has_no_counter)
		g_ticks += g_ticks_each;
	return (unsigned long)(g_ticks / (k_ticks_per_second / 1000));
}

// The time stamp counter of the processor, with which the player finds out which converter is faster. The increments are random,
// increasing or decreasing. Integer division can give ties.
static u32 g_stamp, g_stamp_seed, g_stamp_count;

unsigned int read_time_stamp(void)
{
	g_stamp_count++;
	g_stamp_seed = g_stamp_seed * 69069 + 1;
	g_stamp += g_settings.stamps == 1 ? g_stamp_count : g_settings.stamps == 2 ? 1000000 / g_stamp_count + 1 : 1 + (g_stamp_seed >> 26);
	return g_stamp;
}

// The file. There is one, and it is in memory. Whoever opens it gets a position of its own, whose address is the handle.
#define k_most_openings 8
static u8 *g_file;
static u32 g_file_size, g_positions[k_most_openings], g_opening_count;
#define IS_FILE(handle) ((u32 *)(handle) >= g_positions && (u32 *)(handle) < g_positions + k_most_openings)

static u32 *open_file_at(u32 position)
{
	if (g_opening_count == k_most_openings)
		give_up("the file is opened too often");
	g_positions[g_opening_count] = position;
	return &g_positions[g_opening_count++];
}

void *CreateFileA(const char *path, unsigned long access, unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *model)
{
	(void)path, (void)security, (void)disposition, (void)model;
	note(_asked_file, access, share, flags);
	if (g_settings.refusals != 0)
	{
		g_settings.refusals--;
		return INVALID_HANDLE_VALUE;
	}
	return open_file_at(0);
}

unsigned long SetFilePointer(void *file, long distance, long *distance_high, unsigned long method)
{
	(void)distance_high;
	if (method == FILE_BEGIN)
		*(u32 *)file = distance;
	return *(u32 *)file;
}

int ReadFile(void *file, void *buffer, unsigned long size, unsigned long *read, struct s_overlapped *overlapped)
{
	u32 *position = (u32 *)file;
	u32 rest = *position < g_file_size ? g_file_size - *position : 0;

	(void)overlapped;
	*read = size < rest ? size : rest;
	memcpy(buffer, g_file + *position, *read);
	*position += *read;
	return 1;
}

// The helper threads, and what they and the player wait for. Everything that a thread keeps from one round to the next is in memory: so the test has it take a
// turn by a call of its function, which ends when the thread would sleep once more. Handles are numbers.
#define k_first_handle 0x200
#define k_most_handles 64
#define HANDLE_OF(i) ((void *)(size_t)(k_first_handle + (i)))
static struct { u32 (*start)(void *); void *parameter; s32 is_event, is_set, has_ended; } g_objects[k_most_handles];
static u32 g_object_count, g_rounds;       // how many rounds the thread that has its turn may go on

// A number that says whether somebody else has a mutex, out of `count` answers.
static u32 others_choose(u32 count)
{
	if (g_settings.others == 0)
		return 0;
	g_settings.others = g_settings.others * 69069 + 1;
	return (g_settings.others >> 16) % count;
}

static u32 new_object(void)
{
	if (g_object_count == k_most_handles)
		give_up("the player makes too many objects");
	memset(&g_objects[g_object_count], 0, sizeof(g_objects[0]));
	return g_object_count++;
}

static u32 number_of(void *handle)
{
	return (u32)(size_t)handle - k_first_handle;
}

int CloseHandle(void *object)
{
	note(_asked_close, IS_FILE(object) ? 0 : number_of(object) + 1, 0, 0);
	if (!IS_FILE(object))
		g_objects[number_of(object)].has_ended = 1;          // a helper thread gets no more turns
	return 1;
}

void *CreateThread(void *security, u32 stack, u32 (*start)(void *), void *parameter, u32 flags, u32 *id)
{
	u32 i = new_object();

	(void)security;
	g_objects[i].start = start;
	g_objects[i].parameter = parameter;
	*id = i;
	note(_asked_thread, i, stack, flags);
	return HANDLE_OF(i);
}

void *CreateMutexA(void *security, s32 owned, const char *name)
{
	u32 i = new_object();

	(void)security, (void)name;
	note(_asked_mutex, i, owned, 0);
	return HANDLE_OF(i);
}

void *CreateEventA(void *security, int manual, int set, const char *name)
{
	u32 i = new_object();

	(void)security, (void)name;
	g_objects[i].is_event = 1;
	note(_asked_event, i, manual, set);
	return HANDLE_OF(i);
}

s32 SetThreadPriority(void *thread, s32 priority) { note(_asked_priority, number_of(thread), priority, 0); return 1; }
u32 ResumeThread(void *thread) { note(_asked_resume, number_of(thread), 0, 0); return 1; }
s32 ReleaseMutex(void *mutex) { note(_asked_release, number_of(mutex), 0, 0); return 1; }
void Sleep(unsigned long milliseconds) { note(_asked_sleep, milliseconds, 0, 0); }

int SetEvent(void *event)
{
	note(_asked_set, number_of(event), 0, 0);
	g_objects[number_of(event)].is_set = 1;
	return 1;
}

// A thread sleeps by waiting for the event that ends it: that is where its turn ends. Who waits for a thread lets it run to its end.
unsigned long WaitForSingleObject(void *object, unsigned long milliseconds)
{
	u32 i = number_of(object);

	note(_asked_wait, i, milliseconds, 0);
	if (g_objects[i].is_event)
	{
		if (g_objects[i].is_set ? others_choose(2) == 0 : g_rounds == 0)
			return WAIT_OBJECT_0;
		g_rounds -= g_rounds != 0;
		g_ticks += milliseconds * (k_ticks_per_second / 1000);
		return WAIT_TIMEOUT;
	}
	if (g_objects[i].start != 0 && !g_objects[i].has_ended)
	{
		g_objects[i].has_ended = 1;
		return g_objects[i].start(g_objects[i].parameter);
	}
	return milliseconds == 0 && others_choose(2) != 0 ? WAIT_TIMEOUT : WAIT_OBJECT_0;
}

u32 WaitForMultipleObjects(u32 count, void *const *objects, s32 all, u32 milliseconds)
{
	u32 chosen = others_choose(milliseconds == 0 ? count + 1 : count);

	note(_asked_wait_for_two, count, all, milliseconds);
	note(_asked_wait_for_two, number_of(objects[0]), number_of(objects[count - 1]), chosen);
	return chosen < count ? WAIT_OBJECT_0 + chosen : WAIT_TIMEOUT;
}

// The player would take the sound library's output (src/bink/sound_output.c) if the game had not chosen another one, which it does below.
open_track sound_output_system(void *parameter) { give_up("sound_output_system is called"); return 0; }

// Memory, filled with a number so that nothing works by chance. If a case says so, the game has none now and then: with 0 the player asks malloc, and -1 says
// that nobody has any.
static u32 g_block_count, g_outstanding;

static void *allocate(u32 size)
{
	void *block;

	g_block_count++;
	if (g_settings.memory == 1 && g_block_count % 3 == 0)
		return 0;
	if (g_settings.memory >= 2 && g_block_count > g_settings.memory - 2)
		return (void *)-1;
	block = malloc(size);

	if (block != NULL)
	{
		g_outstanding++;
		memset(block, 0xcd, size);
	}
	return block;
}

static void release(void *block)
{
	g_outstanding -= block != NULL;
	free(block);
}

// ---- the sound outputs: what both have in common, then the one that collects, then the one that plays

static u8 g_sound_buffer[k_bytes_at_once];
static u8 *g_sound;                        // all that has come since the last answer
static u32 g_sound_size, g_sound_room;     // the bytes that can be taken: until the next step, or until playback frees more room

static s32 output_ready(s_track *track) { return track->on && g_sound_room != 0; }

static s32 output_lock(s_track *track, u8 **data, u32 *size)
{
	(void)track;
	*data = g_sound_buffer;
	*size = g_sound_room < k_bytes_at_once ? g_sound_room : k_bytes_at_once;
	return 1;
}

static s32 output_unlock(s_track *track, u32 size)
{
	(void)track;
	g_sound = (u8 *)realloc(g_sound, g_sound_size + size + 1);
	if (g_sound == NULL)
		give_up("no memory");
	memcpy(g_sound + g_sound_size, g_sound_buffer, size);
	g_sound_size += size;
	g_sound_room -= size;
	return 1;
}

static void output_set(s_track *track, s32 value) { (void)track, (void)value; }
static s32 output_pause(s_track *track, s32 pause) { (void)track; note(_asked_pause, pause, 0, 0); return pause; }
static s32 output_turn_on(s_track *track, s32 on) { note(_asked_sound, on, 0, 0); return track->on = on; }
static void output_close(s_track *track) { (void)track; }

static void output_set_bins(s_track *track, const u32 *bins, u32 count)
{
	u32 i;

	(void)track;
	for (i = 0; i < count; i++)
		note(_asked_bins, count, i, bins[i]);
}

static void output_set_volumes(s_track *track, const u32 *bins, const s32 *volumes, u32 count)
{
	u32 i;

	(void)track;
	for (i = 0; i < count; i++)
		note(_asked_volumes, count, bins[i], volumes[i]);
}

static u32 g_plays_nothing;                // the sound system has no room for the next track

static s32 output_open(s_track *track, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie)
{
	(void)flags, (void)movie;
	if (g_plays_nothing)
		return 0;
	memset(track, 0, sizeof(*track));
	track->ready = output_ready;
	track->lock = output_lock;
	track->unlock = output_unlock;
	track->set_volume = output_set;
	track->set_pan = output_set;
	track->pause = output_pause;
	track->turn_on = output_turn_on;
	track->close = output_close;
	track->rate = rate;
	track->bits = bits;
	track->channels = channels;
	track->wanted_size = 256;
	track->on = 1;
	track->no_feeder = !g_settings.wants_feeder;
	track->set_mixbins = output_set_bins;
	track->set_mixbin_volumes = output_set_volumes;
	return 1;
}

// The output that plays stands for the one of the console (src/bink/sound_output.c), whose sound buffer is a ring: when its end has been played, it goes on
// at its start. Nothing is played here, and no ring is kept; only the bytes are counted. The sound begins once the ring is full, and from then on the clock
// says how much of it has been played. If that is more than has come, the sound has run dry, and two chunks of silence are put in, as there.
#define k_chunks_in_ring 12                            // while playing, wait for room for at least one chunk
#define k_write_unit 4                                 // bytes: all sizes are multiples of this
#define WHOLE_UNITS(bytes) ((bytes) & ~(k_write_unit - 1))
static u32 g_ring_size, g_chunk_size;                  // bytes
static u32 g_bytes_per_second;
static u32 g_written;                                  // the bytes that have come since the sound was turned on, with the silence
static s32 g_playing;
static __int64 g_start;                                // the ticks at which it began

static s32 ring_ready(s_track *track)
{
	u32 played = 0;

	if (track->on == 0)
		return 0;
	if (g_playing)
	{
		played = WHOLE_UNITS((u32)((g_ticks - g_start) * g_bytes_per_second / k_ticks_per_second));
		if (played > g_written)
		{
			track->ran_dry = 1;
			g_written = played + 2 * g_chunk_size;
		}
	}
	g_sound_room = g_ring_size - (g_written - played);
	return g_sound_room >= (g_playing ? g_chunk_size : k_write_unit);
}

static s32 ring_unlock(s_track *track, u32 size)
{
	output_unlock(track, size);
	g_written += size;
	if (!g_playing && g_written >= g_ring_size)
	{
		g_playing = 1;
		g_start = g_ticks;
	}
	return 1;
}

static s32 ring_turn_on(s_track *track, s32 on)
{
	if (on && track->on == 0)
		g_playing = g_written = 0;
	return output_turn_on(track, on);
}

static s32 ring_open(s_track *track, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie)
{
	if (!output_open(track, rate, bits, channels, flags, movie))
		return 0;
	track->ready = ring_ready;
	track->unlock = ring_unlock;
	track->turn_on = ring_turn_on;
	g_bytes_per_second = rate * channels * (bits / 8);
	g_ring_size = WHOLE_UNITS(g_bytes_per_second / 1000 * g_settings.ring_time);
	g_chunk_size = WHOLE_UNITS(g_ring_size / k_chunks_in_ring);
	track->wanted_size = g_chunk_size;
	g_playing = g_written = 0;
	return 1;
}

static open_track output_system(void *parameter)
{
	(void)parameter;
	return g_settings.ring_time ? ring_open : output_open;
}

// Two other sound systems: one that can open tracks as well, and one that cannot.
static open_track other_system(void *parameter) { (void)parameter; return output_open; }
static open_track silent_system(void *parameter) { (void)parameter; return 0; }

// ---- a case

// What the test wants to be done, one after the other.
enum
{
	_action_decode, _action_copy, _action_next, _action_wait, _action_copy_whole, _action_pause, _action_turn_sound_on, _action_set_bins,
	_action_set_volumes, _action_runs_dry, _action_helper, _action_open, _action_choose, _action_close,
	_action_work,                  // time goes by, as if the computer had something else to do
	_action_until_due,             // waits for the next picture
	_action_disc,                  // from now on less of the file can be read
	_action_sound_system, _action_read_stats, _action_outstanding
};
typedef struct s_step
{
	u32 action;
	// For _action_copy the parameters of movie_copy_part. The whole picture uses `flags`, `x` and `y`. Other actions use at most `flags` and `x`.
	// _action_open: more flags for the second film, and whether it has no sound
	// _action_work: ticks that go by
	// _action_disc: how many bytes of the file can still be read from now on
	// _action_sound_system: one of `systems` below
	u32 flags, x, y, from_x, from_y, width, height;
} s_step;

// The films that are open. The second one is the same film once more.
#define k_most_movies 2
static s_movie *g_movies[k_most_movies];
static const char *g_name;
static u32 g_flags;

// The sound, and what the player has asked for, since the last answer.
static void put_sound(void)
{
	put_block(g_sound, g_sound_size);
	put_block(g_asked, g_asked_count * sizeof(g_asked[0]));
	g_sound_size = 0;
	g_asked_count = 0;
}

// Waits until the next picture is due. Puts how often it has asked, the time, and how often the sound has run dry so far.
static void wait_until_due(s_movie *movie)
{
	u32 looks = 1;

	for (; movie_wait(movie); looks++)
		;
	put_number(looks);
	put_number(GetTickCount());
	put_number(movie->dry_count);
}

// Has helper thread number `which` take its turn, if the player has made one with this number: the reader or the feeder.
static void let_helper_run(u32 which, u32 rounds)
{
	u32 i;

	for (i = 0; i < g_object_count; i++)
	{
		if (g_objects[i].start != 0 && !g_objects[i].has_ended && which-- == 0)
		{
			g_rounds = rounds;
			g_objects[i].start(g_objects[i].parameter);
			break;
		}
	}
}

// Send the planes and change mask before any conversion to the destination surface.
static void decode_frame(s_movie *movie)
{
	put_number(movie_decode_frame(movie));
	put_number(movie->unchanged_blocks);
	put_block(movie->pictures[movie->shown], movie->plane_width * movie->plane_height + movie->color_width * movie->color_height * 2);
	put_block(movie->alphas[movie->shown], movie->alphas[0] ? movie->plane_width * movie->plane_height : 0);
	put_block(movie->mask, movie->mask_size);
}

// Each step gets a fresh sound allowance. Report the sound and system calls even for steps without a picture.
static void play(const s_step *steps, u32 count, u32 sound_room, u8 *surface, s32 pitch, u32 rows)
{
	static const u32 bins[] = { 0, 1, 4, 5, 10, 11 };                          // front left and right, back left and right, and two more
	static const s32 volumes[] = { 0x8000, 0x8000, 0x3000, 0x3000, 0x1000, 0 };         // 0x8000 is full
	static const sound_system systems[] = { 0, output_system, other_system, silent_system };
	s_movie *movie = g_movies[0];
	u32 i;

	for (i = 0; i < count; i++)
	{
		const s_step *step = &steps[i];

		g_sound_room = sound_room;
		switch (step->action)
		{
		case _action_decode:         decode_frame(movie); break;
		case _action_copy:
		case _action_copy_whole:
			if (step->action == _action_copy_whole)
				put_number(movie_copy(movie, surface, pitch, rows, step->x, step->y, step->flags));
			else
				put_number(movie_copy_part(movie, surface, pitch, rows, step->x, step->y, step->from_x, step->from_y, step->width, step->height, step->flags));
			put_block(surface, abs(pitch) * rows);
			break;
		case _action_next:
			movie_next_frame(movie);
			put_number(movie->frame);
			break;
		case _action_wait:           put_number(movie_wait(movie)); break;
		case _action_pause:          put_number(movie_pause(movie, step->flags)); break;
		case _action_turn_sound_on:  put_number(movie_turn_sound_on(movie, step->flags)); break;
		case _action_set_bins:       movie_set_mixbins(movie, step->flags, bins, step->x); break;
		case _action_set_volumes:    movie_set_mixbin_volumes(movie, step->flags, bins, volumes, step->x); break;
		case _action_runs_dry:
			if (movie->playing_count != 0)
				movie->tracks[0].ran_dry = 1;
			break;
		case _action_helper:
			let_helper_run(step->flags, step->x);
			put_number(movie->io.used);
			put_number(movie->io.most_used);
			break;
		case _action_open:
			g_plays_nothing = step->x;
			g_movies[1] = movie_open(g_name, g_flags | step->flags);
			g_plays_nothing = 0;
			put_number(g_movies[1] != 0);
			break;
		case _action_choose:         movie = g_movies[step->flags]; break;
		case _action_close:
			movie_close(g_movies[step->flags]);
			g_movies[step->flags] = 0;
			break;
		case _action_work:           g_ticks += step->flags; break;
		case _action_until_due:      wait_until_due(movie); break;
		case _action_disc:           g_file_size = step->flags; break;
		case _action_read_stats:
			put_number(movie->io.ring_size);
			put_number(movie->io.frame_time);
			break;
		case _action_outstanding:    put_number(g_outstanding); break;
		case _action_sound_system:   put_number(movie_set_sound_system(systems[step->flags], 0)); break;
		}
		put_sound();
	}
}

// Transforms a row of numbers as the decoder of the sound does, only shorter ones, too. The sign says in which direction.
static void transform(void)
{
	s32 work[64], sign = take_number();
	uint32_t size;
	float *data = (float *)take_block(&size);
	float *table = (float *)malloc(size + sizeof(float));

	if (table == NULL)
		give_up("no memory");
	work[0] = 0;                           // the table has not been calculated yet
	rdft(size / sizeof(float), sign, data, work, table);
	put_block(data, size);
	free(table);
	free(data);
}

// A case: the ticks of the clock for each look at it, or 0 for a transform; the seed for the time stamps, the bytes of sound that the output takes in a step,
// the bytes from one row of the surface to the next, less than 0 if it is upside down, and its rows, the flags for movie_open, the settings, the file, and the
// list of steps.
int main(void)
{
	u32 ticks;

	round_as_the_console();
	values_read_or_end();
	movie_set_memory_functions(allocate, release);
	while (read_number((uint32_t *)&ticks))
	{
		u32 sound_room, rows, size, i;
		s32 pitch;
		s_step *steps;
		u8 *surface;
		s_settings *settings;

		if (ticks == (u32)k_compare_values)
		{
			compare_values();
			continue;
		}
		if (ticks == 0)
		{
			transform();
			continue;
		}
		g_ticks_each = ticks;
		g_stamp_seed = take_number();
		g_stamp = 0;
		sound_room = take_number();
		pitch = take_number();
		rows = take_number();
		g_flags = take_number();
		settings = (s_settings *)take_block((uint32_t *)&size);
		g_settings = *settings;
		free(settings);
		movie_set_sound_system(output_system, 0);
		// the player looks at a word after the end of the file, but does not use it
		g_file = take_block((uint32_t *)&g_file_size);
		g_file = (u8 *)realloc(g_file, g_file_size + sizeof(u32));
		if (g_file == NULL)
			give_up("no memory");
		steps = (s_step *)take_block((uint32_t *)&size);
		surface = (u8 *)malloc(abs(pitch) * rows);
		if (surface == NULL)
			give_up("no memory");
		memset(surface, 0xcd, abs(pitch) * rows);
		g_sound_room = sound_room;
		g_name = g_flags & k_movie_in_memory ? (const char *)g_file : g_flags & k_movie_name_is_handle ? (const char *)open_file_at(g_settings.start) : "film";
		g_movies[0] = movie_open(g_name, g_flags);
		put_number(g_movies[0] != 0);
		put_sound();
		if (g_movies[0] != 0)
			play(steps, size / sizeof(s_step), sound_room, surface, pitch, rows);
		for (i = 0; i < k_most_movies; i++)
			movie_close(g_movies[i]);
		put_sound();
		free(surface);
		free(steps);
		free(g_file);
	}
	return 0;
}
