// Online library: the server that a name stands for, once the look-up is done.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define ONLINE_NOT_STARTED 0x80150005        // the library is not started
#define LOOKUP_DONE 9                        // s_lookup_task.state

// The server that was found.
// @retail 0x3c850a
HRESULT c_client::storage_lookup_get_result(s_lookup_task *task, s_server_address *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->state == LOOKUP_DONE)
		*out = task->record.server;
	return task->result;
}
