// The console for the sound library: the sound chip (chip.h), the kernel (native/console/kernel.h), and what system.cpp and one_file.cpp have.
#pragma once
#include "kernel.h"
#include "chip.h"

// What a program may set after system_start
struct s_system
{
	dword speakers;                               // the sound setting of the console, as k_speakers_ bits
	const byte *file;                             // what is in the file, or null: there is none
	uint32_t file_size;
};
extern s_system g_system;

void system_start();                              // as after the console was switched on
