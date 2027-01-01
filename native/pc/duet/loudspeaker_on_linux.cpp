// The program `aplay` (package alsa-utils) plays what comes through a pipe. Without it nothing is heard, and all else goes on.
#include "duet.h"
#include "linux_functions.h"

static FILE *g_player;

void loudspeaker_start()
{
	signal(SIGPIPE, SIG_IGN);                           // else this program would end with aplay
	g_player = popen("aplay -q -t raw -f S16_LE -c 2 -r 48000", "w");
}

void sound_goes_out(const short *samples, dword count)
{
	if (g_player != 0)
		fwrite(samples, 2 * sizeof(short), count, g_player);
}

void loudspeaker_end()
{
	if (g_player != 0)
		pclose(g_player);
	g_player = 0;
}
