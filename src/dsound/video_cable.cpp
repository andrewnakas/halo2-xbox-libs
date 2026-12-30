// The kind of video cable, for XGetAudioFlags (src/libcmt) and XGetVideoFlags (src/xapilib). In the executable this function is
// beside the sound library.
// @flags /O1 /Oi /Ob1
#include "xl.h"

extern "C" __declspec(dllimport) dword HalBootSMCVideoMode;

// Returns the kind of video cable, as the system controller found it when the console started. The two callers name the numbers
// that matter to them: src/libcmt/audio_flags.cpp and src/xapilib/settings.cpp.
// @retail 0x3321bd
extern "C" dword __stdcall video_cable_kind()
{
	return HalBootSMCVideoMode;
}
