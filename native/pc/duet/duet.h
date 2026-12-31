// Two copies of this program play for each other: each tells the other one through the network library which note comes next, and plays through the sound
// library what it is told. docs/NATIVE_PC.md says how to start them. For a program of your own copy this folder, and begin with title_main in duet.cpp. The
// headers of the two libraries do not go together: so only duet.cpp calls the network library, and only sound.cpp the sound library.
#pragma once
#include <stdio.h>
#include "pc.h"

bool sound_start();
void sound_step(dword hertz);     // plays this note from now on, 0 = none. To be called again and again: the library has no thread of its own
void sound_end();
void loudspeaker_start();         // from now on the sound device of the PC plays what the kernel hands to sound_goes_out (pc.h)
void loudspeaker_end();           // comes back when all has been heard
