// What happens when an exception meets a function with __try. Begin with except_handler.
//
// The C version of src/libcmt/try_frames.cpp. Some of its functions work on the processor's stack and registers and have no counterpart in C:
//   __SEH_prolog (0x3205e4) and __SEH_epilog (0x32061f) open and close the frame of a function
//   _global_unwind2 (0x320c04) calls the kernel (unwind_inner_frames in frames.h)
//   __chkstk (0x320560) makes room on the stack and touches each page of it
//   handler_signature (0x320630) is a mark, the letters "VC20XC00", and never runs
#include "frames.h"

// A __finally block that runs because of an unwind. In the original this is a frame that is linked in front of the others.
typedef struct s_running_block
{
	const s_try_frame *frame;
	int outer;                       // the number of the block around it
	const struct s_running_block *before;
} s_running_block;

// Tracks the innermost active unwind block. A threaded port needs one pointer per thread. Restore it on nonlocal exits.
static const s_running_block *g_running_block;

// Notes for a debugger where a jump out of a block goes. frame_jumps.c calls it.
// Stands for notify_unwind (0x320cd1). That one has a second entry, _NLG_Notify, which run_finally_blocks and except_handler call in the original
// before each block (_notice_finally, _notice_except). By a mistake it notes the first argument of the function that the frame belongs to in place
// of the code, so these notices are left out here.
void notify_unwind(uintptr_t address, uint32_t code, const void *locals)
{
	g_unwind_notice.address = address;
	g_unwind_notice.code = code;
	g_unwind_notice.locals = locals;
}

// Runs __finally blocks from the current scope outward, stopping before `level`. Pass k_no_block to unwind the entire frame.
// Leave each scope before calling its block so another exception cannot run it twice.
// Stands for _local_unwind2 (0x320c46), and for __seh_longjmp_unwind (0x32070a), which takes frame and level from the buffer of setjmp.
void run_finally_blocks(s_try_frame *frame, int level)
{
	s_running_block running;

	running.frame = frame;
	running.before = g_running_block;
	while (frame->current != k_no_block && frame->current != level)
	{
		const s_scope *scope = &frame->scopes[frame->current];

		running.outer = scope->outer;
		frame->current = scope->outer;
		if (scope->filter == 0)
		{
			g_running_block = &running;
			scope->block(frame->locals);
			g_running_block = running.before;
		}
	}
}

// Returns 1 if the __finally block that calls it runs because of an unwind, and 0 if the program came to it in the ordinary way. If the block has
// entered a __try of its own meanwhile the answer is 0, too.
// Stands for abnormal_termination (0x320cae).
int is_abnormal_termination(void)
{
	return g_running_block != 0 && g_running_block->outer == g_running_block->frame->current;
}

// Searches from the innermost __try outward. A zero filter result keeps searching. A negative result resumes execution.
// A positive result unwinds inner frames, then inner scopes, then enters the handler. The original handler never returns here.
// During an unwind, run all __finally blocks instead. Return _continue_search after unwinding or if no filter accepts.
// Stands for __except_handler3 (0x320638).
int except_handler(const s_exception_record *record, s_try_frame *frame, void *context)
{
	s_exception_pointers pointers;
	int level;

	if (record->flags & (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND))
	{
		run_finally_blocks(frame, k_no_block);
		return _continue_search;
	}
	pointers.record = record;
	pointers.context = context;
	frame->exception = &pointers;
	for (level = frame->current; level != k_no_block; level = frame->scopes[level].outer)
	{
		const s_scope *scope = &frame->scopes[level];
		int answer = scope->filter == 0 ? 0 : scope->filter(frame->locals);

		if (answer < 0)
		{
			return _continue_execution;
		}
		if (answer > 0)
		{
			unwind_inner_frames(frame);
			run_finally_blocks(frame, level);
			frame->current = scope->outer;
			scope->block(frame->locals);
			break;        // A returning C callback falls through to _continue_search.
		}
	}
	return _continue_search;
}

// Reports a second unwind during local unwinding. Stores the interrupted frame in *dispatcher_frame and returns _collided_unwind.
// Other exceptions return _continue_search.
// Stands for __unwind_handler (0x320c24).
int unwind_collision_handler(const s_exception_record *record, void *frame, void **dispatcher_frame)
{
	if (!(record->flags & (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND)))
	{
		return _continue_search;
	}
	*dispatcher_frame = frame;
	return _collided_unwind;
}
