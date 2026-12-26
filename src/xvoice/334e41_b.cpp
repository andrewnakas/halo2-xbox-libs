// Voice engine: the separate stack the voice codecs run on.
// @flags /O1 /Oi
#include "xhv_lib.h"

namespace XHVNamespace
{
void __stdcall ReleaseCustomStack()
{
	if (data_484394)
	{
		void *stack = (void *)exchange((LONG *)&data_484394, 0);
		if (stack)
			MmDeleteKernelStack(stack, (byte *)stack - 0x6000);
	}
}

HRESULT __stdcall InitializeCustomStack()
{
	if (data_484394 == 0)
	{
		void *stack = MmCreateKernelStack(0x6000, 0);
		if (stack == 0)
			return E_NOMEMORY_;
		if (set_if_empty(&data_484394, stack))
			MmDeleteKernelStack(stack, (byte *)stack - 0x6000);
	}
	return 0;
}
}
