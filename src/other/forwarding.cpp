// Two functions that only hand over: one to a function of the game, one from the online library to its security part
// (src/xonlines). They stand alone because the compiler would put the body of a function that it sees in place of the call.
// @flags /O1
// @symbol ?breakpoint@@YAXXZ 0x1edf40
void breakpoint();                     // in the game: `int 3` and nothing else

// Stops in the debugger: what it hands over to is a single instruction, a breakpoint, and stands in the game. Two entries of a
// table at 0x461dd8 point to this; nothing in the executable refers to the table, so its purpose is unknown.
// @retail 0x2d6fb0
void stop_in_debugger()
{
	breakpoint();
}

extern "C" void __stdcall signature_file_reset();
// Gives up the signature file and all that was entered.
// @retail 0x36d1d7
void signature_file_give_up()
{
	signature_file_reset();
}
