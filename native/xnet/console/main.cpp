// Takes the orders of the test and gives the answers. Begin with take_orders, which calls a function for each of the five orders. What the console has to tell
// collects in g_outbox, and the test takes it after each order.
//
// On this computer the console is a program of its own: take_orders reads the orders from the standard input and writes g_outbox to the standard output.
// An order is a letter and what belongs to it; the numbers have the byte order of the processor:
//   S  s_console_setup            switches the console on
//   R  int64 time                 moves the clock on to this time, in units of 100 ns since the start
//   F  dword size, bytes          a packet comes in
//   C  dword connected            the cable is pulled out (0) or put in (1)
//   D  dword size, bytes          something for the program that runs, see take_from_test
// The answer is a dword with the size of the rest, then the int64 time at which the console wants to go on, and the entries of g_outbox: each
// a letter, an int64 time, a dword size, and the bytes. F is a packet that goes out, N a note, X the reason why the console has stopped; G and S are what
// the graphics chip and the sound chip of a title were told (native/title/console/devices.cpp).
#include "console.h"

#ifndef k_around_the_original
#include <stdio.h>
#include "compare_values.h"
extern "C" void exit(int);    // stdlib.h also declares the `select` of the system, which has the name of one of ours
#endif

#define EXPORTED extern "C"   // for the emulator, which finds these functions by their names

struct s_outbox
{
	dword size;                   // of what follows
	int64 next_time __attribute__((packed));
	byte entries[0x240000];       // twice the pool, for the first time that it is told (kept_memory.cpp), and some more
};
EXPORTED { s_outbox g_outbox; }

// Adds an entry to g_outbox.
void tell(char kind, const void *data, dword size)
{
	struct __attribute__((packed)) { char kind; int64 time; dword size; } head = { kind, kernel_time(), size };
	byte *out = (byte *)&g_outbox.next_time + g_outbox.size;
	if (g_outbox.size + sizeof(head) + size > sizeof(g_outbox) - sizeof(g_outbox.size))
		__builtin_trap();
	memcpy(out, &head, sizeof(head));
	memcpy(out + sizeof(head), data, size);
	g_outbox.size += sizeof(head) + size;
}

void frame_goes_out(const void *data, dword size)
{
	tell('F', data, size);
}

EXPORTED void answer();

void stop_with(const char *why, dword value)
{
	tell('X', why, strlen(why));
	note("%x", value);
	answer();
	__builtin_trap();
}

// ---- the five orders

EXPORTED void console_start(const s_console_setup *setup)
{
	system_start(setup);
	cable_changes(setup->cable);
	kernel_start_thread(run_program, 0);
}

EXPORTED void console_run(int64 until)
{
	kernel_run(until);
}

EXPORTED void console_receive(const void *data, dword size)
{
	frame_comes_in(data, size);
}

EXPORTED void console_cable(long connected)
{
	cable_changes(connected);
}

// Something for the program that runs, which takes it with take_from_test. What does not fit is lost.
static struct { byte data[k_most_from_test]; dword size; } g_from_test[32];
static dword g_from_test_count;

EXPORTED void console_data(const void *data, dword size)
{
	if (g_from_test_count < sizeof(g_from_test) / sizeof(g_from_test[0]) && size <= k_most_from_test)
	{
		memcpy(g_from_test[g_from_test_count].data, data, size);
		g_from_test[g_from_test_count++].size = size;
	}
}

long take_from_test(void *to)
{
	if (g_from_test_count == 0)
		return -1;
	dword size = g_from_test[0].size;
	memcpy(to, g_from_test[0].data, size);
	memmove(&g_from_test[0], &g_from_test[1], --g_from_test_count * sizeof(g_from_test[0]));
	return size;
}

// Ends an answer. Then the test can take g_outbox.
EXPORTED void answer()
{
	g_outbox.next_time = kernel_next_time();
#ifndef k_around_the_original
	fwrite(&g_outbox, 1, g_outbox.size + sizeof(g_outbox.size), stdout);
	fflush(stdout);
#endif
}

// Begins a new answer.
EXPORTED void begin_answer()
{
	g_outbox.size = sizeof(g_outbox.next_time);
}

#ifndef k_around_the_original
// Reads bytes from the test. When there are no more, the console ends.
static void take(void *to, dword size)
{
	if (fread(to, 1, size, stdin) != size)
		exit(0);
}

static void take_orders()
{
	for (;;)
	{
		static byte bytes[2048];
		s_console_setup setup;
		int64 time;
		dword number;
		char order;
		take(&order, 1);
		begin_answer();
		if (order == 'S')
		{
			take(&setup, sizeof(setup));
			console_start(&setup);
		}
		else if (order == 'R')
		{
			take(&time, sizeof(time));
			console_run(time);
		}
		else if (order == 'F' || order == 'D')
		{
			take(&number, sizeof(number));
			take(bytes, MIN(number, sizeof(bytes)));
			(order == 'F' ? console_receive : console_data)(bytes, number);
		}
		else
		{
			take(&number, sizeof(number));
			console_cable(number);
		}
		answer();
	}
}

// With the word `values` behind its name the program takes no orders, and compares the tables that its libraries have read instead: compare_values.h.
int main(int count, char **arguments)
{
	values_read_or_end();
	if (count > 1 && strcmp(arguments[1], "values") == 0)
		compare_values();
	else
		take_orders();
}
#endif
