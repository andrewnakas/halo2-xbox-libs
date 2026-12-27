// Online library: the first state of the news of a player (c_events::events_init in player_events.cpp calls it for each of the four).
// A file of its own only for the compiler: the caller must not see the body.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Sets the place and the client of a player; all counts as new.
// @retail 0x3bbbf4
void c_player_events::init(dword place, c_client *owner)
{
	player = place;
	client = owner;
	seen[0] = k_nothing_seen;
	seen[1] = k_nothing_seen;
	seen[2] = k_nothing_seen;
	seen[3] = k_nothing_seen;
}
