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

// ---- memory and time

void *__stdcall function_36d3b0(u32 size);
void __stdcall function_36d420(void *block);
u32 __stdcall function_3e4560(void);

#ifdef __cplusplus
}
#endif
