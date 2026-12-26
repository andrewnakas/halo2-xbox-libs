// Voice engine: the small parts of the packet queue (list element, spare copy of the last packet).
// @flags /O1 /Oi
#include "xhv_lib.h"

namespace XHVNamespace
{
DLBufferList::DLBufferList() : time(0), data(0), previous(0), next(0)
{
}

void CMicrophoneProxy::function_3361a4()
{
}

void BackupBuffer::Shutdown()
{
	if (data)
	{
		XHVSysFree(data, 0x21);
		data = 0;
	}
}

BOOL BackupBuffer::Initialize(DWORD size)
{
	data = (byte *)XHVSysAlloc(size, 0x21);
	if (data == 0)
		return 0;
	used = 1;
	return 1;
}
}
