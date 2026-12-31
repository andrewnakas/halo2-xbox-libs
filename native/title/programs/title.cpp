// The title: it begins with the four libraries one after the other, draws 600 pictures, which takes ten seconds, and ends with them in the reverse order.
// Begin with run_program, which the console calls (native/xnet/console/main.cpp).
#include "console.h"
#include "title.h"
#include "devices.h"

// Moves a place one step on its way around the middle of the screen: a circle in whole numbers, a sixteenth of the distance at a time.
static void go_on(s_place *place)
{
	long x = place->x - k_width / 2, y = place->y - k_height / 2;
	x -= y / 16;
	y += x / 16;
	place->x = (short)(x + k_width / 2);
	place->y = (short)(y + k_height / 2);
}

static void play_the_title(bool is_first)
{
	s_place own = { (short)(is_first ? k_width / 2 + 160 : k_width / 2 - 160), k_height / 2 };
	bool has_address = false, is_online = false;

	for (dword picture = 0; picture < k_picture_count; picture++)
	{
		graphics_wait();
		// The search for an address and the logon take their time. The title does not wait for them, but asks once for each picture
		if (!has_address && (has_address = network_has_address()))
			is_online = online_begin(is_first);
		if (is_online)
			online_step(picture, &own);
		go_on(&own);
		sound_step(online_other());
		graphics_draw(&own, online_other());
	}
	if (is_online)
		online_end();
}

static void note_block(const char *name, dword size) { note("still in use: %u bytes, %s", size, name); }

void run_program(void *)
{
	dword blocks, bytes;

	// What stands in the header of an executable (include/console_records.h): the online service wants to know which version of the title it talks to
	g_executable.certificate->version = 3;
	g_executable.certificate->region = 1;              // America

	if (graphics_begin() && sound_begin() && network_begin())
	{
		play_the_title(g_setup.role == 0);
		network_end();
		sound_end();
		graphics_end();
	}
	else
		note("a library does not start");
	kernel_shut_down();
	kernel_count_memory(&blocks, &bytes);
	note("stopped; blocks of memory still in use: %u", blocks);
	kernel_name_blocks(note_block);
	note("whole pages still in use: %u bytes", kernel_count_pages());
	devices_tell();                                    // what the chips were told last
	note("the program has ended");
}
