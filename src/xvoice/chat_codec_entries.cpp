// Two entries of the chat codec; the others are in chat_codec.c.
// @flags /O2
#include "xhv_lib.h"

// Makes a voice effect from the title's voice mask. Returns 0 on success, k_chat_codec_error_effect if `effect` is null,
// or k_chat_codec_error_mask if `mask` is null. See voice_effect_from_mask.
// @retail 0x337550
extern "C" int __stdcall chat_codec_make_voice_effect(s_voice_effect_block *effect, const _XHV_VOICE_MASK *mask)
{
	return voice_effect_from_mask(effect, mask);
}

// Opens a chat encoder. Returns 0 on success, k_chat_codec_error_pointer if `codec` is null, or
// k_chat_codec_error_memory if there is no memory or the codec cannot run on this processor. Three of the allocations are not
// checked, see encoder_state_create.
// @retail 0x337570
int __stdcall chat_encoder_open(s_chat_codec **codec, DWORD mode)
{
	return chat_encoder_create(codec, mode);
}
