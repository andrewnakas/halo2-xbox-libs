// Takes the place of the loudspeaker of native/pc/duet in a test on Windows: writes what is played into the file that SOUND_OF_THE_TEST names. On Linux the
// program itself is tested, with another `aplay` (test_pc.py).
#include "../../duet/duet.h"

static FILE *g_file;

void loudspeaker_start() { g_file = fopen(getenv("SOUND_OF_THE_TEST"), "wb"); }

void sound_goes_out(const short *samples, dword count)
{
	if (g_file != 0)
		fwrite(samples, 2 * sizeof(short), count, g_file);
}

void loudspeaker_end()
{
	fclose(g_file);
	g_file = 0;
}
