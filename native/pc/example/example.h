// A small program that uses the base library and the network library on the kernel of a PC. docs/NATIVE_PC.md says how to run it.
//
//   example.cpp    the program itself, and all that the base library does for it: begin there, with title_main
//   talk.cpp       the network library
//
// Each of the two reads the headers of only one library, because these do not go together.
#pragma once
#include <stdio.h>
#include "pc.h"

bool talk();                                            // tells the other console something, and waits until it has answered
