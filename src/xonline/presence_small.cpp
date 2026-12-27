// Online library: takes a peer out of its group; and the constants of the list of watched players. presence_peers.cpp and
// presence_list.cpp include this file: both are one source in retail, and the callers depend on having seen this body.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define MOST_PEERS                   1000

// s_service_task.state of the three requests of the list
#define PEER_TASK_START              0          // the request goes out at the next step
#define PEER_TASK_IDLE               3

// sizes in bytes
#define STOP_REQUEST_SIZE            0x28       // head and user
#define WATCH_REQUEST_HEAD           0x2a       // then 8 for each peer
#define PEER_REPLY_SIZE              0x124      // room for the answers to these two
#define NEWS_HEAD                    0x3e       // of an s_peer_news, without its counters
#define NEWS_ROOM                    0x1870     // for the counters and the entries

// tags of the memory blocks
#define PEER_BODY_TAG                0x8f
#define PEER_LIST_TAG                0x808e
#define WATCH_TASK_TAG               0x809c
#define STOP_TASK_TAG                0x809d
#define NEWS_TASK_TAG                0x809e

// Counts the peer of a slot out of its group, and his invitation too. A group without peers has no session and is free again. The
// slot keeps its pointer to the group.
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
