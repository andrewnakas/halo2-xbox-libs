// Online library: leave_group, which takes a peer out of its group, and the constants of the list of watched players. presence_peers.cpp and
// presence_list.cpp include this file: both were one source in the original, and the callers depend on having seen this body.
// @flags /O1 /Oi
#include "xonline_lib.h"


// sizes in bytes
#define k_stop_request_size            0x28       // head and user
#define k_watch_request_head           0x2a       // then the ids of the peers
#define k_peer_reply_size              0x124      // room for the answers to these two
#define k_news_head                    0x3e       // of an s_peer_news, without its counters
#define k_news_room                    0x1870     // for the counters and the entries

// tags of the memory blocks
#define k_peer_body_tag                0x8f
#define k_peer_list_tag                0x808e
#define k_watch_task_tag               0x809c
#define k_stop_task_tag                0x809d
#define k_news_task_tag                0x809e

// Takes the peer of a slot out of the count of its group, and its invitation out of that of the invitations. A group without peers has no
// session and is free again. The slot keeps its pointer to the group. As in the original the invitation of the last peer stays counted,
// also for the next game that gets the group; but nothing in the library sets the mark of an invitation (see presence_invite_details).
// @retail 0x3a60ea
void c_peer_list::leave_group(long slot)
{
	s_peer_group *group = slots[slot].group;
	s_peer *peer = slots[slot].peer;
	if (--group->count == 0)
		memset(&group->session, 0, sizeof(group->session));
	else if (peer->data.state.received_invite)
	{
		if (group->inviting)
			group->inviting--;
	}
}
