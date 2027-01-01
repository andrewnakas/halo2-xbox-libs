// Plays the made-up sound chip without the library: a test writes the registers itself and asks what comes into the mix bins. So each rule of the chip can be
// held against numbers that were worked out by hand: native/dsound/tests/chip_rules.py.
//
// The message is a row of orders (e_order), each a number with its values behind it. The answer is a float for each sample that was asked for.
#include <string.h>
#include "chip.h"
#include "mixer.h"
#include "message.h"

enum e_order
{
	_order_fill,                                  // a place in the memory, and a block of bytes for it
	_order_write,                                 // a register by the address that it has on the console, and what goes into it
	_order_play,                                  // 0, and how many frames
	_order_tell                                   // a mix bin, and the number of a sample: what that was in the last frame
};

static float g_heard[k_mixbins][k_chip_frame];    // what was in the mix bins in the last frame, before anybody mixed them

static void listen(float bins[k_mixbins][k_chip_frame]) { memcpy(g_heard, bins, sizeof(g_heard)); }

int main()
{
	uint32_t order;

	chip_reset();
	g_chip.mixes = 1;
	g_mixer_effects = listen;
	while (read_number(&order))
	{
		const uint32_t what = take_number(), value = take_number();

		switch (order)
		{
		case _order_fill:
			if (what + value > k_chip_pool || !read_bytes(chip_at(what), value))         // up to there the memory has no gaps
				give_up("the memory in front of the pool is not so long, or the block is not");
			break;
		case _order_write:
			chip_write(what, value, 4);
			break;
		case _order_play:
			for (uint32_t i = 0; i < value; i++)
				chip_wait();
			break;
		case _order_tell:
			put_bytes(&g_heard[what % k_mixbins][value % k_chip_frame], sizeof(float));
			break;
		default:
			give_up("there is no such order");
		}
	}
	return 0;
}
