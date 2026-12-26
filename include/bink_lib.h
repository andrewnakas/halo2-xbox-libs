// Structures and functions shared by the sources of the movie player library.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned long u32;
typedef long s32;

// ---- helper threads: a thread that runs the most urgent of its items every period

typedef struct s_thread_item s_thread_item;
struct s_thread_item               // 0x18 bytes
{
	s_thread_item *next;           // 0x0
	void *mutex;                   // 0x4
	s_thread_item *next_sorted;    // 0x8
	u32 urgency;                   // 0xc
	u32 (__stdcall *get_urgency)(s_thread_item *item, u32 round);   // 0x10
	void (__stdcall *run)(s_thread_item *item, u32 round);          // 0x14
};

typedef struct s_thread s_thread;
struct s_thread                    // 0x24 bytes
{
	u32 state;                     // 0x0: 0 not started, 1 runs, 2 paused, 3 ends, 4 pause requested
	u32 period;                    // 0x4: milliseconds
	void *wake;                    // 0x8: event
	void *handle;                  // 0xc
	u32 id;                        // 0x10
	void *mutex;                   // 0x14
	s_thread_item *items;          // 0x18
	u32 round;                     // 0x1c
	s32 item_count;                // 0x20
};

s_thread *__stdcall function_3e3ef0(s32 rate);
void __stdcall function_3e3fa0(s_thread *thread, s_thread_item *item, void *get_urgency, void *run);
void __stdcall function_3e4050(s_thread *a, s_thread *b);
void __stdcall function_3e40d0(s_thread *thread);
void __stdcall function_3e4100(s_thread *thread);
s32 __stdcall function_3e4180(s_thread *thread, s_thread_item *item);
void __stdcall function_3e41b0(s_thread *thread, s_thread_item *item);
void __stdcall function_3e41e0(s_thread *thread_a, s_thread_item *a, s_thread *thread_b, s_thread_item *b);
void __stdcall function_3e4240(s_thread *thread, s_thread_item *item);
void __stdcall function_3e4260(s_thread *a, s_thread *b);
void __stdcall function_3e4300(void);
s32 __stdcall function_3e4380(s_thread *thread_a, s_thread_item *a, s_thread *thread_b, s_thread_item *b, s32 end);

// ---- one sound track, filled in by the function that opens the sound system

typedef struct s_movie s_movie;
typedef struct s_sound s_sound;

typedef struct s_sound_output      // 0x100 bytes: what the sound system keeps for a track
{
	void *buffer;                  // 0x0
	void *memory;                  // 0x4
	u32 size;                      // 0x8: bytes of the ring buffer
	u32 chunk;                     // 0xc
	u32 rate;                      // 0x10
	s32 bits;                      // 0x14
	s32 channels;                  // 0x18
	s32 volume;                    // 0x1c
	s32 pan;                       // 0x20
	s32 playing;                   // 0x24
	s32 paused;                    // 0x28
	u32 position;                  // 0x2c: where the next data goes
	u32 available;                 // 0x30
	u32 first_available;           // 0x34
	u32 last_write;                // 0x38
	u32 last_play;                 // 0x3c
	u32 limit;                     // 0x40
	u32 last_time;                 // 0x44
	u32 max_time;                  // 0x48
	u32 locked_size;               // 0x4c
	void *locked;                  // 0x50
	u32 locked_size_2;             // 0x54
	void *locked_2;                // 0x58
	u32 bin_count;                 // 0x5c
	u32 bin_volume_count;          // 0x60
	u32 bins[8];                   // 0x64
	u32 volume_bins[8];            // 0x84
	s32 bin_volumes[8];            // 0xa4
	u8 unknown_c4[0x100 - 0xc4];
} s_sound_output;

struct s_sound                     // 0x17c bytes
{
	s32 (__stdcall *ready)(s_sound *);                              // 0x0
	s32 (__stdcall *lock)(s_sound *, u8 **data, u32 *size);         // 0x4
	s32 (__stdcall *unlock)(s_sound *, u32 size);                   // 0x8
	void (__stdcall *set_volume)(s_sound *, s32);                   // 0xc
	void (__stdcall *set_pan)(s_sound *, s32);                      // 0x10
	s32 (__stdcall *pause)(s_sound *, s32);                         // 0x14
	s32 (__stdcall *turn_on)(s_sound *, s32);                       // 0x18
	void (__stdcall *close)(s_sound *);                             // 0x1c
	void (__stdcall *set_bins)(s_sound *, const u32 *bins, u32 count);                          // 0x20
	void (__stdcall *set_bin_volumes)(s_sound *, const u32 *bins, const s32 *volumes, u32 count);   // 0x24
	u32 size;                      // 0x28: ring of decoded sound
	u8 *data;                      // 0x2c
	u8 *data_end;                  // 0x30
	u8 *write;                     // 0x34
	u8 *read;                      // 0x38
	void *decoder;                 // 0x3c
	u32 filled;                    // 0x40
	s32 to_8_bits;                 // 0x44
	s32 first_frame;               // 0x48
	u32 first_size;                // 0x4c
	u32 field_50;
	u32 best_size;                 // 0x54
	u32 size_mask;                 // 0x58
	s32 restarted;                 // 0x5c
	s32 no_thread;                 // 0x60
	s32 on;                        // 0x64
	s32 latency;                   // 0x68
	u32 speed;                     // 0x6c: 16.16
	u32 rate;                      // 0x70
	s32 bits;                      // 0x74
	s32 channels;                  // 0x78
	u32 output[0x100 / 4];         // 0x7c: a s_sound_output
};

typedef s32 (__stdcall *sound_open)(s_sound *sound, u32 rate, s32 bits, s32 channels, u32 flags, s_movie *movie);
typedef sound_open (__stdcall *sound_system)(void *parameter);

// ---- reading the file

typedef struct s_movie_io s_movie_io;
struct s_movie_io                  // 0x13c bytes
{
	u32 (__stdcall *read_header)(s_movie_io *, s32 offset, void *data, u32 size);                 // 0x0
	u32 (__stdcall *read_frame)(s_movie_io *, u32 frame, u32 offset, void *data, u32 size);       // 0x4
	u32 (__stdcall *buffer_size)(s_movie_io *, u32 size);                                         // 0x8
	void (__stdcall *set_buffer)(s_movie_io *, void *buffer, u32 size, u32 file_size, u32 rate);  // 0xc
	u32 (__stdcall *read_ahead)(s_movie_io *);                                                    // 0x10
	void (__stdcall *close)(s_movie_io *);                                                        // 0x14
	s_movie *movie;                // 0x18
	volatile s32 error;            // 0x1c
	volatile s32 reading;          // 0x20
	volatile u32 field_24;
	volatile s32 player_works;     // 0x28
	volatile u32 field_2c;
	volatile u32 time_1;             // 0x30
	volatile u32 time_2;             // 0x34
	volatile u32 time_3;             // 0x38
	volatile u32 field_3c;
	volatile u32 field_40;
	volatile u32 capacity;         // 0x44
	volatile u32 used;             // 0x48
	u8 unknown_4c[0xec - 0x4c];
	void (__stdcall *lock)(s_movie_io *);                          // 0xec
	s32 (__stdcall *try_lock)(s_movie_io *);                       // 0xf0
	void (__stdcall *unlock)(s_movie_io *);                        // 0xf4
	void (__stdcall *rest)(s_movie_io *);                          // 0xf8
	s_thread_item item;            // 0xfc
	u8 unknown_114[0x13c - 0x114];
};

typedef s32 (__stdcall *open_file)(s_movie_io *io, const char *name, u32 flags);

// ---- the movie

struct s_movie                     // 0x394 bytes
{
	u32 width;                     // 0x0
	u32 height;                    // 0x4
	u32 frame_count;               // 0x8
	u32 frame;                     // 0xc
	u32 last_frame;                // 0x10
	u32 frame_rate;                // 0x14
	u32 frame_rate_divisor;        // 0x18
	s32 error;                     // 0x1c
	u32 flags;                     // 0x20
	u32 file_flags;                // 0x24
	u32 file_size;                 // 0x28
	u8 unknown_2c[0xb4 - 0x2c];
	s32 field_b4;                  // 0xb4
	u32 plane;                     // 0xb8: which of the two pictures is shown
	void *planes[2];               // 0xbc
	void *alpha_planes[2];         // 0xc4
	u32 plane_width;               // 0xcc
	u32 plane_height;              // 0xd0
	u32 color_width;               // 0xd4
	u32 color_height;              // 0xd8
	u8 *mask;                      // 0xdc: one byte for each block of 16x16
	u32 mask_pitch;                // 0xe0
	u32 mask_size;                 // 0xe4
	u32 largest_frame;             // 0xe8
	u32 offset_count;              // 0xec
	s32 track_count;               // 0xf0
	u32 second_size;               // 0xf4: bytes of the largest second
	u32 second_frame;              // 0xf8: and where it starts
	s32 paused;                    // 0xfc
	u32 field_100;
	u8 *frame_data;                // 0x104
	u8 *preloaded;                 // 0x108
	u32 *offsets;                  // 0x10c: bit 0 = key frame
	s_movie_io io;                 // 0x110
	void *io_buffer;               // 0x24c
	u32 io_buffer_size;            // 0x250
	u32 picture_width;             // 0x254
	u32 picture_height;            // 0x258
	s32 *track_indices;            // 0x25c: the tracks that are played
	u32 *track_sizes;              // 0x260
	u32 *track_types;              // 0x264
	u32 *track_ids;                // 0x268
	u32 field_26c;
	u32 played;                    // 0x270
	u32 first_time;                // 0x274
	u32 start_time;                // 0x278
	u32 decoded_time;              // 0x27c
	u32 sync_time;                 // 0x280
	u32 sync_frame;                // 0x284
	u32 two_frames;                // 0x288: milliseconds
	u32 whole_time;                // 0x28c
	u32 slowest;                   // 0x290
	u32 slowest_frame;             // 0x294
	u32 slowest_2;                 // 0x298
	u32 slowest_2_frame;           // 0x29c
	s32 sound_on;                  // 0x2a0
	s32 video_on;                  // 0x2a4
	u32 memory;                    // 0x2a8
	u32 video_time;                // 0x2ac
	u32 sound_time;                // 0x2b0
	u32 blit_time;                 // 0x2b4
	u32 open_time;                 // 0x2b8
	u32 file_rate;                 // 0x2bc
	u32 file_rate_divisor;         // 0x2c0
	s32 history_count;             // 0x2c4: frames of one second
	s32 history;                   // 0x2c8
	u32 *frame_times;              // 0x2cc
	u32 *sound_times;              // 0x2d0
	u32 *video_times;              // 0x2d4
	u32 *blit_times;               // 0x2d8
	u32 *read_times;               // 0x2dc
	u32 *read_times_2;             // 0x2e0
	u32 *read_times_3;             // 0x2e4
	u32 blit_flags;                // 0x2e8
	u32 decoded_frame;             // 0x2ec
	u32 resync_time;               // 0x2f0
	s32 resync;                    // 0x2f4
	u32 changed_blocks;            // 0x2f8
	u32 many_blocks;               // 0x2fc
	u32 sound_count;               // 0x300
	u32 sound_skips;               // 0x304
	s_sound *sounds;               // 0x308
	s32 mask_kept;                 // 0x30c
	s32 skip;                      // 0x310
	u32 skip_count;                // 0x314
	void *tables[9];               // 0x318
	u32 late_count;                // 0x33c
	u32 delay;                     // 0x340
	u32 delay_step;                // 0x344
	u32 field_348;
	u32 io_round;                  // 0x34c
	u32 sound_round;               // 0x350
	s_thread_item sound_item;      // 0x354
	u8 unknown_36c[0x394 - 0x36c];
};

sound_open __stdcall function_3e3c90(void *parameter);

// ---- memory and time

void *__stdcall function_36d3b0(u32 size);
void __stdcall function_36d420(void *block);
u32 __stdcall function_3e4560(void);

#ifdef __cplusplus
}
#endif
