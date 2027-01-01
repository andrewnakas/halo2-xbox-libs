// The Bink movie player. Halo can choose a sound system with movie_set_sound_system. It opens the movie with movie_open,
// which requests frame 1. Each frame follows the same sequence.
//   movie_decode_frame   decodes the current sound and picture
//   movie_next_frame     fetches the next frame's packed data
//   movie_copy           copies the picture if Halo got a pointer from the lock and the player does not skip it
// Halo checks timing separately with movie_wait. It returns 1 to wait, including during a pause. An error returns 0.
// All of these are in movie.c. Below them:
//   movie_file.c, worker.c             the file and the optional thread for reading ahead
//   track_decoder.c, sound_output.c    a sound track: decoding it, and playing it through DirectSound
//   picture_decoder.c, plane_decoder.c, lists.c, block_reader.c, transform.c    the picture
//   convert_*                          the copy to a surface, with a set of functions for each pixel format
//
// Words that all comments use:
//   a frame       a picture with the sound that belongs to it. Frames are counted from 1
//   a key frame   one that can be decoded without the frame before
//   a picture     brightness, then V and U at half width and height for color pictures. Transparency is kept separately
//   the mask      a byte for each 16x16 pixels of the picture: 0 = they did not change
//   a block       8x8 pixels of a plane
//   a list        values of one kind (block types, colors, motion ...) for a row of blocks, packed by themselves
//   U, V          the color planes: U says how far blue, V how far red lies from the brightness. 128 = not at all, which is gray
//   transparency  alpha: a plane of its own, as large as the brightness
//   a track       a sound track of the movie, with one or two channels
//   a mix bin     one of the 32 sums into which the sound chip mixes all it plays; the first six are the speakers
//   the ring      a piece of memory that is filled and emptied in a circle: one for the file, one for the decoded sound of each
//                 track, and the sound buffer that the hardware plays
//   the reader    the helper thread that reads the files ahead
//   the feeder    the helper thread that moves decoded sound into the sound buffers
//   a converter   turns rows of a picture into pixels of a surface
#pragma once
#include "win32_values.h"
#include "layout_checks.h"
#include "short_addresses.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef signed char s8;
typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned long u32;
typedef long s32;

// ---- flags of a movie: what the game gives to movie_open, together with what the file says (both have the same numbers). Those
//      marked "movie_copy" are given to movie_copy or movie_copy_part instead, together with a pixel format

#define k_movie_show_alpha      0x800        // movie_copy: the transparency in place of the brightness, and the other way round
#define k_movie_frame_rate      0x1000       // g_next_frame_rate holds for this movie
#define k_movie_preload         0x2000       // the whole file is read into memory at once
#define k_movie_chosen_tracks   0x4000       // g_next_track_ids says which tracks play; else the one with the id 0
#define k_movie_old             0x8000       // movie_open sets it for old files: colors with a sign, brightness without its size
#define k_movie_swap_red_blue   0x10000      // red and blue change places; movie_open sets it for the oldest files
#define k_movie_gray            0x20000      // without colors: the color planes are not used, and a file may have none
#define k_movie_no_mmx          0x40000      // movie_copy: the conversion does without MMX
#define k_movie_no_skip         0x80000      // late pictures are copied anyway; also for movie_copy
#define k_movie_alpha           0x100000     // the transparency is decoded, if the file has it
#define k_movie_no_fill         0x200000     // movie_open does not fill the ring of the file
#define k_movie_read_rate       0x400000     // g_next_read_rate holds for this movie
#define k_movie_name_is_handle  0x800000     // `name` is an open file
#define k_movie_ring_size       0x1000000    // g_next_ring_size holds for this movie
#define k_movie_own_files       0x2000000    // g_next_open_file holds for this movie
#define k_movie_in_memory       0x4000000    // `name` points to the whole movie
#define k_movie_no_reader       0x8000000    // no helper thread reads ahead
#define k_movie_copy_all        0x80000000   // movie_copy: also the blocks that did not change

// how the picture is enlarged: one of these numbers in three bits of the flags
#define k_movie_size            0x70000000
#define k_size_high             0x10000000   // doubled in height
#define k_size_high_gaps        0x20000000   // every other row of the surface is left out
#define k_size_wide             0x30000000   // doubled in width
#define k_size_both             0x40000000   // doubled in width and height
#define k_size_wide_gaps        0x50000000   // doubled in width; every other row of the surface is left out
#define k_size_half_rows        0x60000000   // only every other row of the picture, to every other row of the surface
#define k_size_as_it_is         0x70000000   // movie_open: not enlarged; without any of these the file decides

// ---- pixel formats of a surface: the low four bits of the flags of movie_copy. 32 in a name are the bits of a whole pixel. The
//      others have 16, and the digits are the bits of red, green, blue and, if there is a fourth, transparency. The comments name
//      the parts of a pixel from the highest bits down, those of YUY2 the bytes in the order in which they are in memory

#define k_surface_mask          15
#define k_surface_32            3            // unused, red, green, blue: 8 bits each
#define k_surface_32_alpha      5            // transparency, red, green, blue: 8 bits each
#define k_surface_4444          7            // transparency, red, green, blue: 4 bits each
#define k_surface_5551          8            // transparency 1 bit; red, green, blue 5 bits each
#define k_surface_555           9            // unused 1 bit; red, green, blue
#define k_surface_565           10           // red, green, blue
#define k_surface_556           11           // red, green, blue
#define k_surface_466           12           // red, green, blue
#define k_surface_yuy2          13           // two pixels share four bytes: brightness, U, brightness, V

// ---- helper threads (worker.c). A thread sleeps for a period, then works for a round: it asks its jobs how urgent they are, runs
//      the most urgent one that no other thread has locked, asks again, and so on until no job wants to run

typedef struct s_job s_job;
typedef u32 (__stdcall *job_get_urgency)(s_job *job, u32 round);   // the larger the more urgent; 0 = nothing to do. Is called
                                                                   // without the job's mutex
typedef void (__stdcall *job_run)(s_job *job, u32 round);          // is called while the thread has that mutex
struct s_job                       // 0x18 bytes
{
	s_job *next;                   // 0x0: the next job of the same thread
	void *mutex;                   // 0x4: while somebody else has it the thread does not call `run`
	s_job *next_sorted;            // 0x8: next job in descending order of urgency, ties allowed
	u32 urgency;                   // 0xc: what get_urgency returned last
	job_get_urgency get_urgency;   // 0x10
	job_run run;                   // 0x14
};
CHECK_SIZE(s_job, 0x18);

// the states of a thread
#define k_worker_not_started     0
#define k_worker_runs            1
#define k_worker_paused          2           // whoever paused it has its mutex
#define k_worker_ends            3           // it was told to end
#define k_worker_pause_wanted    4           // somebody waits for its mutex: it ends its round as soon as it sees this

typedef struct s_worker            // 0x24 bytes
{
	u32 state;                     // 0x0: k_worker_...
	u32 period;                    // 0x4: milliseconds that it sleeps between two rounds
	void *end_event;               // 0x8: ends the sleep, and with it the thread
	void *handle;                  // 0xc: of the thread
	u32 id;                        // 0x10: of the thread
	void *mutex;                   // 0x14: the thread has it while it works
	s_job *jobs;                   // 0x18
	u32 round;                     // 0x1c: the number of the round: 1 before the first one, which has the number 2
	s32 job_count;                 // 0x20: updated as jobs come and go. The thread tests jobs itself for an empty list
} s_worker;
CHECK_SIZE(s_worker, 0x24);

s_worker *__stdcall worker_create(s32 rate);
void __stdcall worker_add_job(s_worker *worker, s_job *job, job_get_urgency get_urgency, job_run run);
void __stdcall worker_pause_two(s_worker *a, s_worker *b);
void __stdcall worker_resume(s_worker *worker);
void __stdcall worker_end(s_worker *worker);
s32 __stdcall job_try_lock(s_worker *worker, s_job *job);
void __stdcall job_lock(s_worker *worker, s_job *job);
void __stdcall job_lock_two(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b);
void __stdcall job_unlock(s_worker *worker, s_job *job);
void __stdcall worker_end_two(s_worker *a, s_worker *b);
void __stdcall worker_yield(void);

// which threads have ended, in the result of worker_remove_two_jobs
#define k_first_worker_ended     1
#define k_second_worker_ended    2
s32 __stdcall worker_remove_two_jobs(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b, s32 end);

// ---- a playing sound track. The sound system's function that opens it fills in the functions and what `output` holds

typedef struct s_movie s_movie;
typedef struct s_track s_track;

#define k_most_bins 8              // of a track
typedef struct s_track_output      // 0x100 bytes: the part of a track that belongs to sound_output.c; positions and sizes in bytes
{
	void *buffer;                  // 0x0: the DirectSound buffer
	void *memory;                  // 0x4: its data
	u32 size;                      // 0x8: 600 ms of data rounded up to a multiple of 1,024 bytes
	u32 chunk_size;                // 0xc: 50 ms rounded up to a multiple of 256 bytes, the usual minimum write
	u32 rate;                      // 0x10: samples per second
	s32 bits;                      // 0x14: 8 or 16, of a sample
	s32 channels;                  // 0x18: 1 or 2
	s32 volume;                    // 0x1c: 0 to 32767
	s32 pan;                       // 0x20: 0 to 65536. Stored but never read
	s32 playing;                   // 0x24: started since the track was turned on. Stays set during a pause
	s32 paused;                    // 0x28
	u32 position;                  // 0x2c: where the next data goes
	u32 available;                 // 0x30: how much can be written there
	u32 first_available;           // 0x34: bytes needed to start. The shorter of ring and track, or one chunk if duration is unknown
	u32 last_write;                // 0x38: where the hardware could be written when the positions were read last ...
	u32 last_play;                 // 0x3c: ... and where it played
	u32 most_available;            // 0x40: with this much room or more, playing counts as having overtaken the writing
	u32 last_time;                 // 0x44: milliseconds at the last position check, from movie_get_time
	u32 longest_time;              // 0x48: gap in milliseconds between checks that counts as running dry
	u32 locked_size;               // 0x4c: bytes in the first piece, up to the end of the ring
	void *locked;                  // 0x50
	u32 locked_size_2;             // 0x54: bytes at the start of the ring if the lock wraps
	void *locked_2;                // 0x58
	u32 bin_count;                 // 0x5c: up to eight bins, 0 selects the first six
	u32 bin_volume_count;          // 0x60: up to eight volume overrides. With 0 each bin plays at the track volume
	u32 bins[k_most_bins];         // 0x64
	u32 volume_bins[k_most_bins];  // 0x84: the mix bins of bin_volumes
	s32 bin_volumes[k_most_bins];  // 0xa4: hundredths of a decibel
	u8 unknown_c4[0x100 - 0xc4];   // 0xc4: nothing uses it
} s_track_output;
CHECK_SIZE(s_track_output, 0x100);

struct s_track                     // 0x17c bytes
{
	s32 (__stdcall *ready)(s_track *);                              // 0x0: does it take data?
	s32 (__stdcall *lock)(s_track *, u8 **data, u32 *size);         // 0x4: sets where data can go, and how much; 1 = `unlock` must follow
	s32 (__stdcall *unlock)(s_track *, u32 size);                   // 0x8: ends the writing; `size`: bytes that were written
	void (__stdcall *set_volume)(s_track *, s32 volume);            // 0xc: 0 to 32767
	void (__stdcall *set_pan)(s_track *, s32 pan);                  // 0x10: 0 to 65536
	s32 (__stdcall *pause)(s_track *, s32 pause);                   // 0x14: returns the new pause state
	s32 (__stdcall *turn_on)(s_track *, s32 on);                    // 0x18: returns whether the track is on now
	void (__stdcall *close)(s_track *);                             // 0x1c
	void (__stdcall *set_mixbins)(s_track *, const u32 *bins, u32 count);                              // 0x20
	void (__stdcall *set_mixbin_volumes)(s_track *, const u32 *bins, const s32 *volumes, u32 count);   // 0x24: volumes 0 to 32767
	u32 size;                      // 0x28: bytes in the ring of 16-bit samples, even for 8-bit output
	u8 *data;                      // 0x2c: that ring
	u8 *data_end;                  // 0x30: one past the ring
	u8 *write;                     // 0x34
	u8 *read;                      // 0x38
	void *decoder;                 // 0x3c
	u32 filled;                    // 0x40: bytes that are decoded and not handed over yet
	s32 to_8_bits;                 // 0x44: the decoder gives 16 bits, the track plays 8
	s32 ending_frame;              // 0x48: last frame with the usual minimum write. The last 3/4 second at the file rate follows
	u32 silence_size;              // 0x4c: this many bytes should be decoded before the sound starts over; else silence is put in front
	u32 unknown_50;                // 0x50: nothing uses it
	u32 wanted_size;               // 0x54: decoded bytes must exceed this through ending_frame before any are handed over
	u32 size_mask;                 // 0x58: mask for output bytes through ending_frame. Opening replaces 0 with 0xffffffff for any size
	s32 ran_dry;                   // 0x5c: the time or free space reached the limit for restarting with silence
	s32 no_feeder;                 // 0x60: the sound system does not want the feeder
	s32 on;                        // 0x64
	s32 latency;                   // 0x68: milliseconds, taken from the silence at the start
	u32 frame_stretch;             // 0x6c: 0x10000 = a frame lasts as long as recorded, twice as much = twice as long
	u32 rate;                      // 0x70: samples per second
	s32 bits;                      // 0x74: 8 or 16, of a sample
	s32 channels;                  // 0x78: 1 or 2
	u32 output[sizeof(s_track_output) / sizeof(u32)];    // 0x7c: what the sound system keeps; for sound_output.c an s_track_output
};
CHECK_SIZE(s_track, 0x17c);

// opens a track and fills in its functions; returns 0 on failure
typedef s32 (__stdcall *open_track)(s_track *track, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie);
// a sound system: returns the function that opens its tracks, or 0 if it cannot play
typedef open_track (__stdcall *sound_system)(void *parameter);

// ---- reading the file. The functions up to `close` are those of a file system: movie_file.c fills them in, or a function of the
//      game (k_movie_own_files). The four after `system` come from movie.c and keep the reader away from the file; they are null
//      until movie_open has read the first frame and opened the tracks (start_helpers). Nearly all numbers are volatile, because the
//      reader and the player work with them

typedef struct s_movie_io s_movie_io;
struct s_movie_io                  // 0x13c bytes
{
	u32 (__stdcall *read_header)(s_movie_io *, s32 offset, void *data, u32 size);                 // 0x0: bytes read. A short read leaves error alone
	u32 (__stdcall *read_frame)(s_movie_io *, u32 frame, u32 offset, u8 *data, u32 size);         // 0x4: bytes read. Frame index starts at 0
	u32 (__stdcall *round_ring_size)(s_movie_io *, u32 size);                                     // 0x8: rounds bytes up to whole parts
	void (__stdcall *set_ring)(s_movie_io *, u8 *ring, u32 size, u32 file_size, u32 rate);        // 0xc: rate in bytes per second, 0 for no limit
	u32 (__stdcall *read_ahead)(s_movie_io *);                                                    // 0x10: bytes read, 0 for none, -1 if busy or no lock
	void (__stdcall *close)(s_movie_io *);                                                        // 0x14
	s_movie *movie;                // 0x18
	volatile s32 error;            // 0x1c: short frame or read-ahead transfer. Further calls to either return 0
	volatile s32 reads_ahead;      // 0x20: read_ahead is waiting for the drive
	volatile u32 bytes_read;       // 0x24: since the movie was opened, without the header
	volatile s32 player_works;     // 0x28: the player is decoding or copying, or gets a frame
	volatile u32 drive_time;       // 0x2c: milliseconds spent reading frame data, including any simulated delay
	volatile u32 frame_time;       // 0x30: milliseconds that read_frame took
	volatile u32 idle_time;        // 0x34: milliseconds of reading ahead with player_works clear at both ends
	volatile u32 busy_time;        // 0x38: with player_works set at either end
	volatile u32 ring_size;        // 0x3c: usable bytes after rounding down to whole parts
	volatile u32 most_used;        // 0x40: the largest value of `used`
	volatile u32 capacity;         // 0x44: upper bound on used in bytes. It drops to used when space or data left falls below one part
	volatile u32 used;             // 0x48: bytes in the ring that the player has not taken yet
	u8 system[0xec - 0x4c];        // 0x4c: what the file system keeps, see s_file in movie_file.c
	void (__stdcall *lock)(s_movie_io *);                          // 0xec: waits until no other thread works with the file
	s32 (__stdcall *try_lock)(s_movie_io *);                       // 0xf0: returns 0 if somebody else does
	void (__stdcall *unlock)(s_movie_io *);                        // 0xf4
	void (__stdcall *yield)(s_movie_io *);                         // 0xf8: lets other threads run
	s_job job;                     // 0xfc: the reader's job for this movie
	u8 unknown_114[0x13c - 0x114]; // 0x114: nothing uses it
};
CHECK_SIZE(s_movie_io, 0x13c);

#define k_where_it_is (-1)           // as an offset: go on after the last reading

// opens the file and fills in the functions of the file system in `io`; returns 0 on failure
typedef s32 (__stdcall *open_file)(s_movie_io *io, const char *name, u32 flags);

// ---- the movie. Times are milliseconds

// the lists of values that a plane is packed as, see lists.c
enum e_list
{
	_list_types,                   // the types of the blocks
	_list_doubled_types,           // the types of the blocks that are enlarged to 16x16 pixels
	_list_colors,
	_list_patterns,                // which pixels of a block have the second of two colors
	_list_motion_x,                // where a block was in the last picture: pixels to the right
	_list_motion_y,                // and down
	_list_first_values,            // the first coefficient of each transformed block
	_list_first_differences,       // the same for blocks that are added to a moved one
	_list_runs,
	k_list_count
};

struct s_movie                     // 0x394 bytes
{
	u32 width;                     // 0x0: of the picture on the surface
	u32 height;                    // 0x4
	u32 frame_count;               // 0x8
	u32 frame;                     // 0xc: current frame, starting at 1. Before the first read it is 0xffffffff
	u32 last_frame;                // 0x10: the one before it, or the same one when it has been decoded
	u32 frame_rate;                // 0x14: divided by frame_rate_divisor: frames per second
	u32 frame_rate_divisor;        // 0x18
	s32 error;                     // 0x1c: set before decoding if io.error is set
	u32 flags;                     // 0x20: k_movie_...
	u32 file_flags;                // 0x24: original flags. k_movie_alpha means the file has an alpha plane even if decoding it is off
	u32 file_size;                 // 0x28: without the first 8 bytes
	u8 unknown_2c[0xb4 - 0x2c];    // 0x2c: nothing uses it
	s32 field_b4;                  // 0xb4: set to -1 with each frame; nothing reads it
	u32 shown;                     // 0xb8: slot 0 or 1 of the last picture decoded, even after frame advances
	void *pictures[2];             // 0xbc: the same one twice if all frames are key frames
	void *alphas[2];               // 0xc4: their transparency
	u32 plane_width;               // 0xcc: of the brightness; a multiple of 16
	u32 plane_height;              // 0xd0
	u32 color_width;               // 0xd4: of the color planes
	u32 color_height;              // 0xd8
	u8 *mask;                      // 0xdc: one byte per 16x16 block. The decoder marks changes for the next copy
	u32 mask_pitch;                // 0xe0: bytes per row of 16x16 blocks
	u32 mask_size;                 // 0xe4: bytes
	u32 largest_frame;             // 0xe8: bytes
	u32 offset_count;              // 0xec: frame offsets in the file, excluding the extra end offset
	s32 track_count;               // 0xf0: tracks in the file
	u32 second_size;               // 0xf4: estimated bytes in the largest second, see find_largest_second
	u32 second_frame;              // 0xf8: where it starts; 0 = the first frame
	s32 paused;                    // 0xfc
	u32 unknown_100;               // 0x100: nothing uses it
	u8 *frame_data;                // 0x104: packed data of the frame
	u8 *preloaded;                 // 0x108: all frames, if the whole movie is in memory
	u32 *offsets;                  // 0x10c: byte offsets from the movie start, then the end offset. Bit 0 marks a key frame
	s_movie_io io;                 // 0x110
	void *ring;                    // 0x24c: of the file
	u32 ring_size;                 // 0x250: bytes requested for the file ring, rounded up to whole parts
	u32 picture_width;             // 0x254: of the picture as it was packed
	u32 picture_height;            // 0x258
	s32 *playing_tracks;           // 0x25c: zero-based file index of each playing track
	u32 *track_sizes;              // 0x260: for each track of the file: bytes that its ring should have
	u32 *track_types;              // 0x264: low 16 bits for rate, high bits for transform, sample size and channels (TRACK_RATE and flags below)
	u32 *track_ids;                // 0x268
	u32 unknown_26c;               // 0x26c: nothing uses it
	u32 decoded_count;             // 0x270: frames decoded so far
	u32 first_time;                // 0x274: when the first one began
	u32 start_time;                // 0x278: when the decoding of this frame began
	u32 decoded_time;              // 0x27c: when it ended; 0 = show_time has it already
	u32 sync_time;                 // 0x280: start of the playback clock, 0 while stopped
	u32 sync_frame;                // 0x284: decoded_count minus one when the clock was set, including skipped pictures
	u32 two_frames;                // 0x288: how long two frames last
	u32 measured_from;             // 0x28c: start_time of a frame that movie_end_frame has not measured yet; 0 = none
	u32 slowest;                   // 0x290: longest time from start_time to movie_wait or movie_pause
	u32 slowest_frame;             // 0x294: frame at measurement, possibly the one after the slow frame
	u32 slowest_2;                 // 0x298: and the second longest
	u32 slowest_2_frame;           // 0x29c
	s32 sound_on;                  // 0x2a0
	s32 video_on;                  // 0x2a4: always 1
	u32 allocated_size;            // 0x2a8: bytes requested by movie_allocate, including reserved blocks
	u32 video_time;                // 0x2ac: sum of the times for decoding pictures
	u32 sound_time;                // 0x2b0: for decoding sound
	u32 show_time;                 // 0x2b4: total time from the end of decoding to the first wait, pause or advance after each picture
	u32 open_time;                 // 0x2b8: how long movie_open took up to the first frame; the sound comes after that
	u32 file_rate;                 // 0x2bc: frame rate as the file gives it
	u32 file_rate_divisor;         // 0x2c0
	s32 history_size;              // 0x2c4: the frames of about one second; the seven lists below have this many entries
	s32 history_at;                // 0x2c8: the entry of this frame; it goes down with each frame
	u32 *frame_times;              // 0x2cc: when each of these frames began ...
	u32 *sound_times;              // 0x2d0: ... and what the sums above and in `io` were then. The library reads none of these
	u32 *video_times;              // 0x2d4
	u32 *show_times;               // 0x2d8
	u32 *frame_read_times;         // 0x2dc
	u32 *idle_read_times;          // 0x2e0
	u32 *busy_read_times;          // 0x2e4
	u32 copy_flags;                // 0x2e8: combined movie and surface flags of the last copy
	u32 decoded_frame;             // 0x2ec: the frame that was decoded last
	u32 begin_time;                // 0x2f0: time of the first frame in milliseconds. Reset on a loop after k_sound_restart_time
	s32 restart_sound;             // 0x2f4: next decoding resets the clock and restarts sound if it is on
	u32 unchanged_blocks;          // 0x2f8: unchanged 16x16 blocks. For gray pictures the estimate is one fourth of the unchanged 8x8 blocks
	u32 many_unchanged;            // 0x2fc: from this many on only the changed ones are copied, unless k_movie_copy_all is set
	u32 playing_count;             // 0x300: open tracks, including those turned off
	u32 dry_count;                 // 0x304: restarts for a dry buffer after frame 1 and through ending_frame
	s_track *tracks;               // 0x308: open tracks. Slot 0 supplies frame_stretch even without sound
	s32 keep_mask;                 // 0x30c: keep changes from skipped pictures. A forced late copy leaves this flag unchanged
	s32 left_out;                  // 0x310: this picture came too late and was not copied
	u32 left_out_count;            // 0x314
	void *lists[k_list_count];     // 0x318: memory for the lists of values
	u32 late_count;                // 0x33c: late pictures, even with k_movie_no_skip. The fourth forces a copy and resets the count
	u32 delay;                     // 0x340: how far the picture may stay behind the clock
	u32 delay_step;                // 0x344: milliseconds subtracted when a frame is due, possibly zero
	u32 unknown_348;               // 0x348: nothing uses it
	u32 read_round;                // 0x34c: last round the reader tried, even if no bytes came in
	u32 feed_round;                // 0x350: last round the feeder tried
	s_job feed_job;                // 0x354
	u8 unknown_36c[0x394 - 0x36c]; // 0x36c: nothing uses it
};
CHECK_SIZE(s_movie, 0x394);

// what the type of a track says
#define TRACK_RATE(type)      ((type) & 0xffff)                       // samples per second
#define k_track_playable        0x90000000                              // one of these two bits: this player can decode it
#define k_track_not_cosine      0x80000000                              // Fourier transform, whatever the next bit says
#define k_track_is_cosine       0x10000000                              // cosine transform
#define TRACK_BITS(type)      (((((type) >> 30) & 1) + 1) << 3)       // 8 or 16
#define TRACK_CHANNELS(type)  ((((type) >> 29) & 1) + 1)              // 1 or 2

// ---- the parts of the player

open_track __stdcall sound_output_system(void *parameter);

#define k_track_cosine 1             // type of a track decoder: a cosine transform for each channel; 0 = a Fourier transform for all
void *__stdcall track_decoder_open(u32 rate, u32 channels, s32 type);
void __stdcall track_decoder_decode(void *decoder, u8 **data, u32 *size, u8 *in, u8 **in_end);
void __stdcall track_decoder_close(void *decoder);

s32 __stdcall movie_file_open(s_movie_io *io, const char *name, u32 flags);

void __stdcall list_get_sizes(u32 *sizes, u32 width);
u32 __stdcall picture_decode(u8 *picture, u8 *old_picture, u8 *alpha, u8 *old_alpha, u8 *mask, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u8 *data, s32 key_frame, void *const *lists, u32 flags, u32 file_flags);

extern s32 g_movie_uses_mmx;
void __cdecl movie_choose_mmx(u32 flags);

// ---- the copies of a picture to a surface: one function copies a part of the picture, one only the blocks of it that changed and
//      the edges that whole blocks do not cover. There are two for each pixel format, but the formats with 16 bits of red, green
//      and blue and without transparency share theirs (rgb16)
//      to, x, y, pitch       the surface, the place there in pixels, and the bytes from row to row
//      mask, mask_pitch      which blocks changed, and the bytes from row to row of the mask
//      planes, alpha         the picture and its transparency
//      from_x .. height      the part of it that is copied, in pixels of the picture as it was packed
//      plane_width, _height  the size of the brightness
//      flags                 k_movie_..., one of k_size_..., and k_surface_... in the low four bits

#define SURFACE_PARAMETERS \
	u8 *to, u32 x, u32 y, s32 pitch
#define PART_PARAMETERS \
	void *planes, u32 from_x, u32 from_y, u32 width, u32 height, u32 plane_width, u32 plane_height, void *alpha, u32 flags
#define PICTURE_PARAMETERS \
	SURFACE_PARAMETERS, PART_PARAMETERS
#define BLOCKS_PARAMETERS \
	SURFACE_PARAMETERS, u8 *mask, u32 mask_pitch, PART_PARAMETERS

void __stdcall movie_copy_picture_rgb32(PICTURE_PARAMETERS);
void __stdcall movie_copy_picture_rgba32(PICTURE_PARAMETERS);
void __stdcall movie_copy_picture_rgb16(PICTURE_PARAMETERS);
void __stdcall movie_copy_picture_rgba4444(PICTURE_PARAMETERS);
void __stdcall movie_copy_picture_rgba5551(PICTURE_PARAMETERS);
void __stdcall movie_copy_picture_yuy2(PICTURE_PARAMETERS);
void __stdcall movie_copy_blocks_rgb32(BLOCKS_PARAMETERS);
void __stdcall movie_copy_blocks_rgba32(BLOCKS_PARAMETERS);
void __stdcall movie_copy_blocks_rgb16(BLOCKS_PARAMETERS);
void __stdcall movie_copy_blocks_rgba4444(BLOCKS_PARAMETERS);
void __stdcall movie_copy_blocks_rgba5551(BLOCKS_PARAMETERS);
void __stdcall movie_copy_blocks_yuy2(BLOCKS_PARAMETERS);
void __stdcall convert_set_surface(u32 surface);
void __stdcall convert_free_rows(void);

// ---- memory and time

typedef void *(__stdcall *allocate_block)(u32 size);
typedef void (__stdcall *free_block)(void *block);

void __stdcall movie_memory_set_functions(allocate_block allocate, free_block release);
void *__stdcall movie_memory_allocate(u32 size);
void __stdcall movie_memory_free(void *block);
void __stdcall movie_memory_reserve(void *pointer, u32 size);
u32 __stdcall movie_memory_reserved_size(void);
void *__stdcall movie_memory_allocate_reserved(u32 size);
u32 __stdcall movie_get_time(void);

// ---- helpers

// Rounds `value` up to a multiple of `unit`, which must be a power of two.
#define ROUND_UP(value, unit) (((value) + ((unit) - 1)) & ~((unit) - 1))

// Turns a floating point number into a whole one of 64 bits. The files that use this are compiled with /QIfist, and that option makes the
// conversion round to the nearest number, a half to the even one. In standard C the same words cut off what is behind the point.
#define ROUNDED(value) ((__int64)(value))

// Returns a * b / c, with 64 bits for the product. The result must fit into 32 bits and `c` must not be 0, or the processor
// raises an exception.
static __inline u32 multiply_divide(u32 a, u32 b, u32 c)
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

// Adds `amount` to a number in memory, in one instruction, because two threads change the same number.
static __inline void add_to(volatile u32 *value, u32 amount)
{
	__asm
	{
		mov eax, [value]
		mov edx, [amount]
		add [eax], edx
	}
}

#ifdef __cplusplus
}
#endif
