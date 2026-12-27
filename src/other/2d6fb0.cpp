// Two forwarding functions between the libraries: one into the game, one from the online library to its security part.
// @flags /O1
void function_1edf40();
void function_2d6fb0()
{
	function_1edf40();
}

extern "C" void __stdcall signature_file_reset();
// Gives up the signature file and all that was entered.
// @retail 0x36d1d7
void signature_file_give_up()
{
	signature_file_reset();
}
