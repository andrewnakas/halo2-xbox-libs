// Voice engine, packet queue: the start time that all queues share.
// @flags /O1 /Oi
#include "xhv_lib.h"

namespace XHVNamespace
{
void __stdcall CNetworkQueue::SetActivationTime(ULONGLONG time, DWORD period)
{
	if (0 == data_484398)
	{
		data_484398 = time;
		data_4843a0 = period;
	}
}
}
