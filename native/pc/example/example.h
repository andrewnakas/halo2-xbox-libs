// A small program that uses the base library, the sound library and the network library on the kernel of a PC. docs/NATIVE_PC.md says how to run it.
//
//   example.cpp    the program itself, and all that the base library does for it: begin there, with title_main
//   tone.cpp       the sound library
//   talk.cpp       the network library
//
// Each file reads the headers of only one library, because these do not go together.
#pragma once
#include <stdio.h>
#include "pc.h"

const dword k_tone_hertz = 440, k_tone_milliseconds = 500;

bool play_tone(const char *path);                       // plays a tone, and writes what comes out of the sound chip into a WAV file
bool talk();                                            // tells the other console something, and waits for an answer up to the retry limit
