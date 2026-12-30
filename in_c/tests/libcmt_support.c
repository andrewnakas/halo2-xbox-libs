// What the C versions of the runtime leave to the program that uses them, made for the tests: it keeps the last report of an error, and a
// function with __try statements notes what happens to it.
#include <math.h>
#include <stdint.h>

struct s_report
{
	int count, operation, error;
	double x, y, result;
};

struct s_report g_report;

double math_error(int operation, int error, double x, double y, double result)
{
	g_report.count++;
	g_report.operation = operation;
	g_report.error = error;
	g_report.x = x;
	g_report.y = y;
	g_report.result = result;
	return result;
}

int64_t crt_ftol2(long double x);

// Calls crt_ftol2 with a number of 80 bits, which Python does not have: `mantissa` has its digits, the rest its sign and its exponent.
int64_t ftol2_of(uint64_t mantissa, unsigned int sign_and_exponent)
{
	int exponent = (int)(sign_and_exponent & 0x7fff);
	long double x;

	if (exponent == 0x7fff)
	{
		x = mantissa << 1 != 0 ? (long double)NAN : (long double)INFINITY;
	}
	else
	{
		x = ldexpl((long double)mantissa, exponent - 16383 - 63);
	}
	return crt_ftol2(sign_and_exponent & 0x8000 ? -x : x);
}

// ---- the frames of functions with __try ----

#include "../libcmt/frames.h"

s_unwind_notice g_unwind_notice;

#define k_most_statements 6
#define k_most_events 32

// The events that a test compares.
enum e_event
{
	_event_filter = 1,         // which filter, the locals it gets
	_event_block = 2,          // which block, the locals it gets, the block that the function is in then
	_event_abnormal = 3,       // which block, what is_abnormal_termination tells it
	_event_unwind = 4          // the distance of the frame from the one that is expected
};

// What run_try_statements gets and gives, as numbers of 32 bits.
typedef struct s_statement
{
	int32_t outer, has_filter, answer, enters;        // enters: its __finally block is in a __try of its own when it asks is_abnormal_termination
} s_statement;
typedef struct s_try_case
{
	int32_t way;               // 0: except_handler, else run_finally_blocks
	int32_t current, level, flags;
	s_statement statements[k_most_statements];
} s_try_case;
typedef struct s_try_events
{
	int32_t count, result, current;
	int32_t events[k_most_events][4];
} s_try_events;

static const s_try_case *g_case;
static s_try_events *g_events;
static s_try_frame g_frame;

static void note(int kind, int which, int value, int current)
{
	int32_t *event = g_events->events[g_events->count++];

	event[0] = kind;
	event[1] = which;
	event[2] = value;
	event[3] = current;
}

static int ask_filter(int which, void *locals)
{
	note(_event_filter, which, (int)(intptr_t)locals, 0);
	return g_case->statements[which].answer;
}

static void run_block(int which, void *locals)
{
	int kept = g_frame.current;

	note(_event_block, which, (int)(intptr_t)locals, kept);
	if (g_case->statements[which].has_filter)
	{
		return;
	}
	if (g_case->statements[which].enters)
	{
		g_frame.current = k_most_statements + 1;
	}
	note(_event_abnormal, which, is_abnormal_termination(), 0);
	g_frame.current = kept;
}

#define STATEMENT(n) \
	static int filter_##n(void *locals) { return ask_filter(n, locals); } \
	static void block_##n(void *locals) { run_block(n, locals); }
STATEMENT(0)
STATEMENT(1)
STATEMENT(2)
STATEMENT(3)
STATEMENT(4)
STATEMENT(5)

void unwind_inner_frames(s_try_frame *frame)
{
	note(_event_unwind, (int)(frame - &g_frame), 0, 0);
}

void run_try_statements(const int32_t *numbers, int32_t *found)
{
	static int (*const k_filters[])(void *) = { filter_0, filter_1, filter_2, filter_3, filter_4, filter_5 };
	static void (*const k_blocks[])(void *) = { block_0, block_1, block_2, block_3, block_4, block_5 };
	s_scope scopes[k_most_statements];
	s_exception_record record;
	int i;

	g_case = (const s_try_case *)numbers;
	g_events = (s_try_events *)found;
	for (i = 0; i < k_most_statements; i++)
	{
		scopes[i].outer = g_case->statements[i].outer;
		scopes[i].filter = g_case->statements[i].has_filter ? k_filters[i] : 0;
		scopes[i].block = k_blocks[i];
	}
	g_frame.scopes = scopes;
	g_frame.current = g_case->current;
	g_frame.locals = (void *)(intptr_t)16;        // no address: a number that tells whether it comes through
	record.code = 0xc0000005;
	record.flags = (uint32_t)g_case->flags;
	if (g_case->way == 0)
	{
		g_events->result = except_handler(&record, &g_frame, 0);
	}
	else
	{
		run_finally_blocks(&g_frame, g_case->level);
	}
	g_events->current = g_frame.current;
}

// What the block that call_noting_block has called gets, and what a debugger knows while it runs.
typedef struct s_noted_call
{
	void *locals;
	uint32_t code;             // of the last notice
	int is_of_block;           // 1 if that notice has the address of the block
} s_noted_call;

s_noted_call g_noted_call;
static const void *g_go_on;

static const void *noting_block(void *locals)
{
	g_noted_call.locals = locals;
	g_noted_call.code = g_unwind_notice.code;
	g_noted_call.is_of_block = g_unwind_notice.address == (uintptr_t)noting_block;
	return g_go_on;
}

const void *call_noting_block(void *locals, uint32_t code, const void *go_on)
{
	g_go_on = go_on;
	return call_frame_block(noting_block, locals, code);
}
