// Structures and functions shared by the sources of the movie player library.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned char u8;
typedef unsigned short u16;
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
	u8 unknown_1c[0x394 - 0x1c];
};

sound_open __stdcall function_3e3c90(void *parameter);

// ---- memory and time

void *__stdcall function_36d3b0(u32 size);
void __stdcall function_36d420(void *block);
u32 __stdcall function_3e4560(void);

#ifdef __cplusplus
}
#endif
