// The stack of its own on which the codecs run in a deferred call, because they need more than such a call has. Begin with
// codec_stack_create; then the functions call_.. run a function of a codec there.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Frees the stack of the codecs.
// @retail 0x33560e
void __stdcall codec_stack_free()
{
	if (g_codec_stack)
	{
		void *stack = (void *)exchange((LONG *)&g_codec_stack, 0);
		if (stack)
			MmDeleteKernelStack(stack, (byte *)stack - k_codec_stack_size);
	}
}

// Creates the shared 24 KB stack for the codecs if it is missing. If another caller installs a stack first, this caller
// frees its own copy. Returns 0 on success or E_OUTOFMEMORY if allocation fails.
// @retail 0x33563b
HRESULT __stdcall codec_stack_create()
{
	if (g_codec_stack == 0)
	{
		void *stack = MmCreateKernelStack(k_codec_stack_size, 0);
		if (stack == 0)
			return E_OUTOFMEMORY;
		if (set_if_empty(&g_codec_stack, stack))
			MmDeleteKernelStack(stack, (byte *)stack - k_codec_stack_size);
	}
	return 0;
}

// Calls the encoder or the decoder of the chat codec with another stack. `stack` is the upper end of its memory. ebp keeps
// the old one. Returns what the codec returns.
// @asm 0x336d39
// @retail 0x336d39
int __stdcall call_chat_codec_on_stack(void *stack, int (__cdecl *function)(void *, s_chat_codec_io *, s_voice_effect_block *),
	s_chat_codec *codec, s_chat_codec_io *block, s_voice_effect_block *effect)
{
	__asm
	{
		mov esp, stack
		push effect
		push block
		push codec
		call function
		mov esp, ebp
	}
}

// Calls the decoder of the mail codec with another stack, as call_chat_codec_on_stack does. Returns what the decoder returns,
// see speech_decoder_decode.
// @asm 0x33721a
// @retail 0x33721a
int __stdcall call_mail_decode_on_stack(void *stack, HRESULT (__stdcall *function)(void *, byte *, DWORD, DWORD *, int, __int64, DWORD *),
	void *codec, byte *data, DWORD bytes, DWORD *used, int is_new_block, __int64 time, DWORD *samples)
{
	__asm
	{
		mov esp, stack
		push samples
		push dword ptr time + 4
		push dword ptr time
		push is_new_block
		push used
		push bytes
		push data
		push codec
		call function
		mov esp, ebp
	}
}

// Has the decoder of the mail codec give out samples, with another stack, as call_chat_codec_on_stack does. Returns what
// speech_decoder_get_samples returns.
// @asm 0x337241
// @retail 0x337241
int __stdcall call_mail_take_samples_on_stack(void *stack, int (__stdcall *function)(void *, DWORD *, byte *, DWORD, DWORD *, __int64 *),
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
