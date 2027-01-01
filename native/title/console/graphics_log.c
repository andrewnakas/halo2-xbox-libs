// Writes down what the graphics chip is told (graphics_chip.h), in dwords one after the other, until somebody takes the log:
//
//   1, place, value, size     a register was written
//   2, kind of the object, method, and how many values << 1 | whether all go to that one method; then the values
//   3, place                  the chip reads on at another place in the push buffer
//   4                         the display goes back to the top
#include <string.h>
#include "graphics_chip.h"

#define k_room 0x8000

static uint32_t g_log[k_room], g_used;

static void put(uint32_t word)
{
	if (g_used < k_room)
		g_log[g_used] = word;
	g_used++;                                          // also those without room: graphics_log_take tells of them
}

void graphics_log_tell(uint32_t news, uint32_t a, uint32_t b, uint32_t c)
{
	if (news == k_gpu_value)
	{
		put(a);
		return;
	}
	put(news == k_gpu_register ? 1 : news == k_gpu_command ? 2 : news == k_gpu_jump ? 3 : 4);
	if (news != k_gpu_retrace)
		put(a);
	if (news == k_gpu_register || news == k_gpu_command)
	{
		put(b);
		put(c);
	}
}

uint32_t graphics_log_take(void *to, uint32_t room)
{
	uint32_t size = 4 * g_used;

	if (g_used <= k_room && size <= room)
		memcpy(to, g_log, size);
	g_used = 0;
	return size;
}
