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
	uint32_t file_trouble;                        // what goes wrong with it, one of the numbers below
};
enum e_file_trouble { _file_is_well, _file_is_missing, _file_is_empty, _file_cannot_be_read };
extern s_system g_system;

void system_start();                              // as after the console was switched on
