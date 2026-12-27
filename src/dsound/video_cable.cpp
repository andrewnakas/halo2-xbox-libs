// The kind of video cable, for XGetAudioFlags (src/libcmt) and XGetVideoFlags (src/xapilib). In the executable this function stands
// beside the sound library.
// @flags /O1 /Oi /Ob1
#include "xl.h"

extern "C" __declspec(dllimport) dword HalBootSMCVideoMode;

// Returns the kind of video cable, as the system controller found it when the console started.
// @retail 0x3321bd
dword video_cable_kind()
{
	return HalBootSMCVideoMode;
}
