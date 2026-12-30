// Takes the orders of the test and gives the answers. Begin with console_start; console_run, console_receive and console_cable are the
// others. What the console has to tell collects in g_outbox, and the test takes it after each order.
//
// On this computer the console is a program of its own: `main` reads the orders from the standard input and writes g_outbox to the standard output.
// An order is a letter and what belongs to it; the numbers have the byte order of the processor:
//   S  s_console_setup            switches the console on
//   R  int64 time                 moves the clock on to this time, in units of 100 ns since the start
//   F  dword size, bytes          a packet comes in
//   C  dword connected            the cable is pulled out (0) or put in (1)
// The answer is a dword with the size of the rest, then the int64 time at which the console wants to go on, and the entries of g_outbox: each
// a letter, an int64 time, a dword size, and the bytes. F is a packet that goes out, N a note, X the reason why the console has stopped.
#include "console.h"
#include <stdarg.h>

#ifdef _WIN32
#define EXPORTED extern "C"
#else
#include <stdio.h>
extern "C" void exit(int);    // stdlib.h also declares the `select` of the system, which has the name of one of ours
#define EXPORTED extern "C"
#endif

struct s_outbox
{
	dword size;                   // of what follows
	int64 next_time __attribute__((packed));
	byte entries[0x20000];
};
EXPORTED { s_outbox g_outbox; }

static void tell(char kind, const void *data, dword size)
{
	int64 time = kernel_time();
	byte *out = (byte *)&g_outbox.next_time + g_outbox.size;
	if (g_outbox.size + 13 + size > sizeof(g_outbox) - sizeof(g_outbox.size))
		__builtin_trap();
	*out = kind;
	memcpy(out + 1, &time, sizeof(time));
	memcpy(out + 9, &size, sizeof(size));
	memcpy(out + 13, data, size);
	g_outbox.size += 13 + size;
}

void frame_goes_out(const void *data, dword size)
{
	tell('F', data, size);
}

// Writes a number to `out`, without a 0 at its end. Returns the place after it.
static char *write_number(char *out, dword number, dword base)
{
	char digits[12];
	dword count = 0;
	do
		digits[count++] = "0123456789abcdef"[number % base];
	while ((number /= base) != 0);
	while (count > 0)
		*out++ = digits[--count];
	return out;
}

void note(const char *format, ...)
{
	char text[512], *out = text;
	va_list more;
	va_start(more, format);
	for (; *format != 0; format++)
	{
		if (*format != '%')
		{
			*out++ = *format;
			continue;
		}
		if (*++format == 's')
			for (const char *part = va_arg(more, const char *); *part != 0;)
				*out++ = *part++;
		else
		{
			dword number = va_arg(more, dword);
			if (*format == 'd' && (long)number < 0)
			{
				*out++ = '-';
				number = -number;
			}
			if (*format == 'a')
				for (long i = 0; i < 4; i++)
				{
					out = write_number(out, number >> (8 * i) & 0xff, 10);
					if (i < 3)
						*out++ = '.';
				}
			else
				out = write_number(out, number, *format == 'x' ? 16 : 10);
		}
	}
	va_end(more);
	tell('N', text, out - text);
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
	g_setup = *setup;
	kernel_start(setup);
	system_start();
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
#ifndef _WIN32
	fwrite(&g_outbox, 1, g_outbox.size + sizeof(g_outbox.size), stdout);
	fflush(stdout);
#endif
}

// Begins a new answer.
EXPORTED void begin_answer()
{
	g_outbox.size = sizeof(g_outbox.next_time);
}

#ifndef _WIN32
static void take(void *to, dword size)
{
	if (fread(to, 1, size, stdin) != size)
		exit(0);
}

int main()
{
	for (;;)
	{
		static byte frame[2048];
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
		else if (order == 'F')
		{
			take(&number, sizeof(number));
			take(frame, MIN(number, sizeof(frame)));
			console_receive(frame, number);
		}
		else if (order == 'D')
		{
			take(&number, sizeof(number));
			take(frame, MIN(number, sizeof(frame)));
			console_data(frame, number);
		}
		else
		{
			take(&number, sizeof(number));
			console_cable(number);
		}
		answer();
	}
}
#endif
