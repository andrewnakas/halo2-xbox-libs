// The log: one line for each thing that a program should know and that no function returns. A program that shows it elsewhere has both functions itself.
#include "parts.h"

const int k_exit_stopped = 1;                           // the exit code when somebody has broken a rule of the kernel

void kernel_log(const char *format, ...)
{
	va_list values;
	va_start(values, format);
	fprintf(stderr, "%8.3f  ", (double)kernel_time() / k_100ns_per_second);
	vfprintf(stderr, format, values);
	fputc('\n', stderr);
	va_end(values);
}

// A library or the program has broken a rule of the kernel. Nothing after that would be sure, so this ends the program. `value` belongs to the reason, 0 = none.
void stop_with(const char *why, dword value)
{
	kernel_log(value != 0 ? "STOPPED: %s, %x" : "STOPPED: %s", why, (unsigned int)value);
	fflush(stdout);
	_Exit(k_exit_stopped);
}
