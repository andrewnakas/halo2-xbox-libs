// Two forwarding functions between the libraries: one into the game, one from the online library to its security part.
// @flags /O1
void function_1edf40();
void function_2d6fb0()
{
	function_1edf40();
}

extern "C" void __stdcall signature_file_reset();
void function_36d1d7()
{
	signature_file_reset();
}
