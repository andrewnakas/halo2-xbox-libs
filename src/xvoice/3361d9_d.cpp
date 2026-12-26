// Chat codec: stdcall entries around its C functions.
// @flags /O2
#include "xhv_lib.h"

extern "C" int __stdcall nciCreateVoiceFont(tagVoicePropertiesBlock *font, const _XHV_VOICE_MASK *mask)
{
	return nciCreateVoiceFontSCMR3200(font, mask);
}

int __stdcall function_337570(tagNciCodecBlock **codec, DWORD mode)
{
	return nciInitEncodeSCMR3200(codec, mode);
}
