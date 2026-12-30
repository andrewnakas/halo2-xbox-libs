// How the code for C++ exceptions calls a block of another function.
//
// The C version of the assembly in src/libcmt/frame_jumps.cpp. Two of its functions only move arguments: _CallMemberFunction0 (0x32203a) calls a
// member function, that is function(object) in C, and __CxxFrameHandler (0x322093) calls __InternalCxxFrameHandler with four arguments more: the
// address of the function's tables, which its caller has left in a register, and three times 0.
#include "frames.h"

// Calls a block of a function, a catch block or the call of a destructor, with the variables of that function. code: _notice_catch or _notice_unwind,
// for the debugger, which is told before and after the call. Returns what the block returns: a catch block gives the address where the function goes
// on.
// Stands for _CallSettingFrame (0x3274c0).
const void *call_frame_block(frame_block block, void *locals, uint32_t code)
{
	const void *go_on;

	notify_unwind((uintptr_t)block, code, locals);
	go_on = block(locals);
	notify_unwind((uintptr_t)go_on, code == _notice_catch ? _notice_after_catch : code, locals);
	return go_on;
}
