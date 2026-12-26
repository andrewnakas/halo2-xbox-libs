// The video mode of the system controller, which stands beside the thunks of the sound library's destructors.
// @flags /O1 /Oi /Ob1
#include "xl.h"

extern "C" __declspec(dllimport) dword HalBootSMCVideoMode;

dword function_3321bd()
{
	return HalBootSMCVideoMode;
}
