// Online library: the first state of the news of a player; its callers must not see it.
// @flags /O1 /Oi
#include "xonline_lib.h"

// Sets the place and the client of a player; all counts as new.
// @retail 0x3bbbf4
void c_player_events::init(dword place, c_client *owner)
{
	player = place;
	client = owner;
	seen[0] = NOTHING_SEEN;
	seen[1] = NOTHING_SEEN;
	seen[2] = NOTHING_SEEN;
	seen[3] = NOTHING_SEEN;
}
