// Voice engine: calls of the codec functions on the separate stack.
// @flags /O1 /Oi
#include "xhv_lib.h"

namespace XHVNamespace
{
// @asm 0x336d39
int __stdcall CallDecoderWithStack(void *stack, int (__cdecl *function)(void *, NCI_CODEC_IO_BLOCK *, tagVoicePropertiesBlock *),
	tagNciCodecBlock *codec, NCI_CODEC_IO_BLOCK *block, tagVoicePropertiesBlock *font)
{
	__asm
	{
		mov esp, stack
		push font
		push block
		push codec
		call function
		mov esp, ebp
	}
}

// @asm 0x33721a
int __stdcall CallWMAVoiceDecodeWithStack(void *stack, int (__stdcall *function)(void *, byte *, DWORD, DWORD *, DWORD, __int64, DWORD *),
	void *codec, byte *data, DWORD bytes, DWORD *used, DWORD more, __int64 time, DWORD *samples)
{
	__asm
	{
		mov esp, stack
		push samples
		push dword ptr time + 4
		push dword ptr time
		push more
		push used
		push bytes
		push data
		push codec
		call function
		mov esp, ebp
	}
}

// @asm 0x337241
int __stdcall CallWMAVoiceGetPCMWithStack(void *stack, int (__stdcall *function)(void *, DWORD *, byte *, DWORD, DWORD *, __int64 *),
	void *codec, DWORD *samples, byte *buffer, DWORD bytes, DWORD *written, __int64 *time)
{
	__asm
	{
		mov esp, stack
		push time
		push written
		push bytes
		push buffer
		push samples
		push codec
		call function
		mov esp, ebp
	}
}
}
