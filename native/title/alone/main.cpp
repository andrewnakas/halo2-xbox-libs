// The title on the clock of your PC, without a test, a network or servers around it. This file stands in place of native/xnet/console/main.cpp, and is where a
// port begins:
//
//   python native/build.py title --own=native/title/alone/main.cpp
//
// The clock is all that is real here. Nobody lends the console an address, so the title draws its 600 pictures alone and ends after ten seconds.
#include "console.h"
#include <stdio.h>
#include "values.h"
#pragma push_macro("long")                             // this header needs the `long` of the compiler, for which port.h has another meaning with 64 bits
#undef long
#include <time.h>
#pragma pop_macro("long")
extern "C" void exit(int);                             // as in native/xnet/console/main.cpp

static int64 pc_time()                                 // in units of 100 ns
{
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 10000000LL + now.tv_nsec / 100;
}

// What the programs and the chips have to tell. For a port only the notes, N, are of use.
void tell(char kind, const void *data, dword size)
{
	if (kind == 'N')
		printf("%7.3f  %.*s\n", kernel_time() / 1e7, (int)size, (const char *)data);
}

// A packet leaves the console, with its Ethernet header: a real network would get it here.
void frame_goes_out(const void *, dword) {}

// A library has broken a rule of the kernel.
void stop_with(const char *why, dword value)
{
	printf("STOPPED: %s, %x\n", why, value);
	exit(1);
}

static void whole_title(void *)
{
	run_program(0);
	exit(0);
}

int main()
{
	const int64 k_longest_pause = 100000;              // 10 milliseconds
	s_console_setup setup = {};

	values_read_or_end();                                     // the libraries take numbers from your own copy of the game
	setup.date = 130000000000000000LL;                 // in 2012; the network takes no date before 2002 for a good one
	setup.noise = 1;
	setup.mac[1] = 0x50;                               // the hardware address 00:50:f2:00:00:01, which stands for this console on the network
	setup.mac[2] = 0xf2;
	setup.mac[5] = 1;
	system_start(&setup);                              // the memory, the kernel, the devices
	cable_changes(1);
	kernel_start_thread(whole_title, 0);

	for (int64 start = pc_time();;)
	{
		// Whatever is due by now is done here: the chips, their interrupts, the timers, and the title. Before it a real network would hand over the packets
		// that have come in, with frame_comes_in
		kernel_run(pc_time() - start);
		int64 rest = kernel_next_time() - (pc_time() - start);
		timespec pause = { 0, (long)MIN(MAX(rest, 0), k_longest_pause) * 100 };
		nanosleep(&pause, 0);
	}
}
