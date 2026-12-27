// Online library: takes a peer out of its group. presence_peers.cpp and presence_list.cpp include this file: both are one source in
// retail, and the callers depend on having seen this body.
// @flags /O1 /Oi
#include "xonline_lib.h"

// @retail 0x3a60ea
void c_peer_list::leave_group(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(&group->session, 0, 8);
	else if (peer->data.state.received_invite)
	{
		if (group->inviting)
			group->inviting--;
	}
}
