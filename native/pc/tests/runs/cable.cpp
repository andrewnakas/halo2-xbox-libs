// The end of the cable for the run with the network library: says each packet that leaves, byte by byte, and nothing ever comes in. The random numbers are the
// same in each run, so the packets are, too, also what is encrypted in them. The linker puts these functions in the place of those with the same names, see
// `asked` in native/build.py.
#include "runs.h"

bool talk();                      // native/pc/example/talk.cpp: calls the other console, for ten seconds

extern "C"
{
	bool __wrap_system_cable_open(word, word) { return true; }
	dword __wrap_system_cable_take(void *, dword) { return 0; }

	void __wrap_system_cable_send(const void *data, dword size)
	{
		char text[2 * 1518 + 1] = "";                   // the longest packet that Ethernet allows
		for (dword i = 0; i < size; i++)
			snprintf(text + 2 * i, 3, "%02x", ((const byte *)data)[i]);
		say("%u ms: %s\n", (unsigned)GetTickCount(), text);
	}

	// the key for the random numbers of the library: the same in each run
	void __real_XcRC4Key_36d1ee(byte *state, dword size, const byte *key);
	void __wrap_XcRC4Key_36d1ee(byte *state, dword size, const byte *)
	{
		static const byte k_key[20] = "the same key";
		__real_XcRC4Key_36d1ee(state, size, k_key);
	}
}

void cable() { say("heard: %d\n", talk()); }
