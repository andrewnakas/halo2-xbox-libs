// What the C versions of the graphics library leave to the program, made for the tests: a push buffer that gets new room at another place.
#include "../d3d8/d3d.h"

s_push_buffer g_push_buffer;
s_push_buffer g_next_room;
s_push_buffer g_full;            // what `put` and `limit` were when new room was asked for
int g_rooms_made;

uint32_t *push_make_space(void)
{
	g_rooms_made++;
	g_full = g_push_buffer;
	g_push_buffer = g_next_room;
	return g_push_buffer.put;
}
