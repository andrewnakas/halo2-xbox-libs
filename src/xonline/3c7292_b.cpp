// Online library: the server that a name stands for, once the look-up is done.
// @flags /O1 /Oi
#include "xl.h"

#pragma pack(push, 4)
struct s_server { dword address; word port; word unknown_6; dword unknown_8; };

struct s_resolve_task
{
	byte unknown_000[0x10];
	dword state;                  // 0x10
	HRESULT result;               // 0x14
	byte unknown_018[0x57c - 0x18];
	s_server server;              // 0x57c
};
#pragma pack(pop)

struct c_client { HRESULT function_3c850a(s_resolve_task *task, s_server *out); };

HRESULT c_client::function_3c850a(s_resolve_task *task, s_server *out)
{
	if (this == 0)
		return 0x80150005;
	if (task->state == 9)
		*out = task->server;
	return task->result;
}
