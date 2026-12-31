// What the base library calls of other libraries and of the game. For a port this is, besides the kernel, what it has to give. Here each asks the test, see
// native/xapilib/tests/base_console.py.
#include "console.h"

extern "C"
{
	dword XMemAlloc(dword size, dword attributes) { return ask("XMemAlloc", size, attributes); }
	dword XMemFree(dword memory, dword attributes) { return ask("XMemFree", memory, attributes); }
	dword title_main(dword count, dword arguments, dword environment) { return ask("title_main", count, arguments, environment); }
	dword video_cable_kind() { return ask("video_cable_kind"); }
	void do_nothing_22d82c(dword, dword) { }      // an empty function of the game: the disk gets it in place of its own while the console shuts down
	void debugger_prints(dword text) { ask("debugger_prints", text); }
	unsigned long long read_time_stamp() { return ask("read_time_stamp"); }
}
