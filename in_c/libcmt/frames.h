// The C versions of the runtime's code for exceptions: __try, __except and __finally of Windows, and the parts of C++ exceptions that are assembly.
//
// The compiler gives a function with __try a table of its __try statements, the scope table, and a record on the stack, the frame. All frames are
// linked, the newest first. When an exception happens the system calls their handlers in this order, until one of them takes it or lets the program
// go on. The words are explained in include/crt_eh.h.
//
// In the original a filter or a block is a piece of its function and runs with that function's frame pointer, by which code reaches local variables.
// Here it is a function that gets the address of these variables, `locals`.
#ifndef IN_C_LIBCMT_FRAMES_H
#define IN_C_LIBCMT_FRAMES_H

#include <stdint.h>

#define EXCEPTION_UNWINDING 2
#define EXCEPTION_EXIT_UNWIND 4

// What an exception handler returns.
enum e_handler_result
{
	_continue_execution = 0,     // go on where the exception happened
	_continue_search = 1,        // ask the next frame
	_collided_unwind = 3         // an unwind has met another one that was still under way
};

typedef struct s_exception_record
{
	uint32_t code;
	uint32_t flags;              // EXCEPTION_
} s_exception_record;

// What GetExceptionInformation() gives a filter.
typedef struct s_exception_pointers
{
	const s_exception_record *record;
	void *context;
} s_exception_pointers;

#define k_no_block (-1)
typedef struct s_scope               // a __try statement
{
	int outer;                       // the number of the one around it, or k_no_block
	int (*filter)(void *locals);     // the expression in __except: above 0 its handler takes the exception, 0: ask the statement around it, below 0:
	                                 // the program goes on where the exception happened. Null: this is a __finally
	void (*block)(void *locals);     // what follows it: the handler, or the __finally block
} s_scope;

typedef struct s_try_frame
{
	const s_scope *scopes;
	int current;                     // the block that the function is in, or k_no_block
	void *locals;
	const s_exception_pointers *exception;
} s_try_frame;

// try_frames.c
int except_handler(const s_exception_record *record, s_try_frame *frame, void *context);
void run_finally_blocks(s_try_frame *frame, int level);
int is_abnormal_termination(void);
int unwind_collision_handler(const s_exception_record *record, void *frame, void **dispatcher_frame);

// Unwinds every frame inside of this one: calls their handlers with EXCEPTION_UNWINDING, which run their __finally blocks. In the original it is
// _global_unwind2, which has RtlUnwind of the kernel do it; who builds these files provides it.
void unwind_inner_frames(s_try_frame *frame);

// What a debugger is told about a jump out of a block.
enum e_notice
{
	_notice_except = 1,              // the handler of a __try
	_notice_after_catch = 2,         // where the function goes on after a catch block
	_notice_catch = 0x100,
	_notice_finally = 0x101,
	_notice_unwind = 0x103           // the call of a destructor
};
typedef struct s_unwind_notice
{
	uint32_t signature;              // by which a debugger finds the record
	uintptr_t address;               // where the jump goes
	uint32_t code;                   // e_notice
	const void *locals;              // of the function that it goes into
} s_unwind_notice;
extern s_unwind_notice g_unwind_notice;
void notify_unwind(uintptr_t address, uint32_t code, const void *locals);

// frame_jumps.c
typedef const void *(*frame_block)(void *locals);
const void *call_frame_block(frame_block block, void *locals, uint32_t code);

#endif
