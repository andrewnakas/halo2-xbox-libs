// Two functions that only hand over: one from the physics library to a breakpoint in the game, one from the online library to
// its signature file (src/xonlines). They stand alone because the compiler would put the body of a function that it sees in
// place of the call.
// @flags /O1
// @symbol ?breakpoint@@YAXXZ 0x1edf40
void breakpoint();                     // in the game: the instruction `int 3` and nothing else

// Stops in the debugger. The physics library's pool of memory blocks (0x22ca00) calls this, through the pointer at 0x461ddc,
// when it gets a block back that is longer than its pages of 0x2000 bytes. The pointer in front of that one, at 0x461dd8, leads
// here too, but nothing reads it.
// @retail 0x2d6fb0
void stop_in_debugger()
{
	breakpoint();
}

extern "C" void __stdcall signature_file_reset();    // src/xonlines/signature_file.cpp

// Gives up what was entered for the signature file, and empties and closes the file if it is still open. The comment on
// signature_file_reset, which it calls, says what is not freed.
// @retail 0x36d1d7
void signature_file_give_up()
{
	signature_file_reset();
}
