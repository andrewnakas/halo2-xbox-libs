// What the online library asks for and no source gives that is built here.
extern "C" void __stdcall signature_file_reset();      // src/xonlines/signature_file.cpp

// src/other/forwarding.cpp has it, together with a function of the game's debugger.
void signature_file_give_up() { signature_file_reset(); }
