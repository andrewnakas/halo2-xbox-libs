// Two entries of the chat codec; the others are in chat_codec.c.
// @flags /O2
#include "xhv_lib.h"

// Makes a voice effect from the mask of the title, see voice_effect_from_mask.
// @retail 0x337550
extern "C" int __stdcall chat_codec_make_voice_effect(s_voice_effect_block *effect, const _XHV_VOICE_MASK *mask)
{
	return voice_effect_from_mask(effect, mask);
}

// Opens an encoder, see chat_encoder_create.
// @retail 0x337570
int __stdcall chat_encoder_open(s_chat_codec **codec, DWORD mode)
{
	return chat_encoder_create(codec, mode);
}
