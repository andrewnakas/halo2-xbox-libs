// The program of the runs: takes the folder for the drives and the name of a run.
#include <stdio.h>
#pragma push_macro("long")                     // this header needs the `long` of the compiler, for which port.h has another meaning with 64 bits
#undef long
#include <unistd.h>
#pragma pop_macro("long")
#include "runs.h"

s_own_title g_own_title = { 0x12340064, "Runs" };

static const struct { const char *name; void (*run)(); } k_runs[] = {
	{ "files", files }, { "folders", folders }, { "signatures", signatures }, { "signature_files", signature_files }, { "threads", threads },
	{ "mutexes", mutexes }, { "pages", pages }, { "heap", heap }, { "network_heap", network_heap }, { "cable", cable } };
static const char *g_name;
static dword g_random = 1;

void say(const char *format, ...)
{
	char line[1000];
	va_list values;
	va_start(values, format);
	const int length = vsnprintf(line, sizeof(line), format, values);
	va_end(values);
	if (length < 0 || length >= (int)sizeof(line))
		abort();                                        // the line is too long for this
	write(1, line, length);                             // at once, because the program can end in the middle of a run
}

void step(const char *what, DWORD result) { say("%s: %x, error %u\n", what, (unsigned int)result, (unsigned int)GetLastError()); }

dword random_number(dword limit)
{
	g_random = g_random * 1103515245 + 12345;           // the row of numbers in the standard of C
	return (g_random >> 16) % limit;
}

void fill(void *memory, dword size, byte with) { memset(memory, with, size); }

bool is_filled(const void *memory, dword size, byte with)
{
	for (dword i = 0; i < size; i++)
		if (((const byte *)memory)[i] != with)
			return false;
	return true;
}

int title_main(int, char **, char **)
{
	const s_left before = what_is_left();
	for (const auto &row : k_runs)
		if (strcmp(row.name, g_name) == 0)
			row.run();
	const s_left now = what_is_left();
	say("left: %d handles, %d threads, %d pages, %d ranges\n", (int)(now.handles - before.handles), (int)(now.threads - before.threads),
		(int)(now.pages - before.pages), (int)(now.ranges - before.ranges));
	program_ends(0);
	return 0;
}

int main(int count, char **arguments)
{
	if (count < 3)
		return 2;
	g_name = arguments[2];
	kernel_start_here(arguments[1], strcmp(g_name, "cable") == 0);       // only there the console has one
	program_starts();
}
