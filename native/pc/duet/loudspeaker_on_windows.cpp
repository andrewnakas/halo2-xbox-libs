// Windows plays one block after the other. Without a sound device nothing is heard, and all else goes on.
#include "duet.h"
#include "windows_functions.h"
#include <mmsystem.h>

enum { k_blocks = 16, k_block_size = 960 };             // samples for each speaker, 20 milliseconds
static struct { WAVEHDR head; short samples[k_block_size][2]; } g_blocks[k_blocks];        // Windows says in `head` which it still has
static HWAVEOUT g_device;
static dword g_block, g_filled;

void loudspeaker_start()
{
	WAVEFORMATEX format = { WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0 };
	waveOutOpen(&g_device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL);
}

void sound_goes_out(const short *samples, dword count)
{
	auto &block = g_blocks[g_block % k_blocks];

	if (g_device == 0 || block.head.dwFlags & WHDR_INQUEUE)        // all blocks wait: the device is slower than the console, and loses this piece
		return;
	memcpy(block.samples[g_filled], samples, count * sizeof(block.samples[0]));
	g_filled = (g_filled + count) % k_block_size;
	if (g_filled != 0)
		return;
	block.head = { (char *)block.samples, sizeof(block.samples) };
	waveOutPrepareHeader(g_device, &block.head, sizeof(block.head));
	waveOutWrite(g_device, &block.head, sizeof(block.head));
	g_block++;
}

void loudspeaker_end()
{
	while (waveOutClose(g_device) == WAVERR_STILLPLAYING)
		Sleep(10);
	g_device = 0;
}
