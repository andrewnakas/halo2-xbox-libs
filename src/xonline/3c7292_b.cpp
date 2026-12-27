// Online library: the server that a name stands for, once the look-up is done.
// @flags /O1 /Oi
#include "xl.h"

#define ONLINE_E_NO_CLIENT 0x80150005        // the library is not started
#define LOOKUP_DONE 9                        // s_lookup_task.state

#pragma pack(push, 4)
struct s_server { dword address; word port; word unknown_6; dword unknown_8; };

struct s_lookup_task
{
	byte unknown_000[0x10];
	dword state;                  // 0x10
	HRESULT result;               // 0x14
	byte unknown_018[0x57c - 0x18];
	s_server server;              // 0x57c
};
#pragma pack(pop)

struct c_client { HRESULT storage_lookup_get_result(s_lookup_task *task, s_server *out); };

// The server that was found.
// @retail 0x3c850a
HRESULT c_client::storage_lookup_get_result(s_lookup_task *task, s_server *out)
{
	if (this == 0)
		return ONLINE_E_NO_CLIENT;
	if (task->state == LOOKUP_DONE)
		*out = task->server;
	return task->result;
}
