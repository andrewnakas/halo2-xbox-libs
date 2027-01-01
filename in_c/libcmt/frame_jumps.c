// How the code for C++ exceptions calls a block of another function.
//
// The C version of the assembly in src/libcmt/frame_jumps.cpp. Two of its functions only move arguments: _CallMemberFunction0 (0x32203a) calls a
// member function, that is function(object) in C, and __CxxFrameHandler (0x322093) calls __InternalCxxFrameHandler with four arguments more: the
// address of the function's tables, which its caller has left in a register, and three times 0.
#include "frames.h"

// Calls a catch block or destructor with the enclosing function's locals. Notify the debugger before and after the call.
// Return the block's result, which for a catch is the address where execution resumes.
// Stands for _CallSettingFrame (0x3274c0).
const void *call_frame_block(frame_block block, void *locals, uint32_t code)
{
	const void *go_on;

	notify_unwind((uintptr_t)block, code, locals);
	go_on = block(locals);
	notify_unwind((uintptr_t)go_on, code == _notice_catch ? _notice_after_catch : code, locals);
	return go_on;
}
