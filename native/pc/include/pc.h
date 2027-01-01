// The console's kernel on a PC, for a program that uses the libraries of src/: what the program gives, what it may ask, and how it ends. docs/NATIVE_PC.md
// says how to build such a program, and native/pc/example is one. The files of the kernel are in parts.h.
//
// The program has a function title_main, as a game has a `main`. When it begins the base library is ready: the drives are connected and there is a heap.
// Everything else it calls by the names that the functions have on the console, such as CreateFileA (include/win32_functions.h).
#pragma once
#include "xl.h"

extern "C" int title_main(int, char **, char **);       // of the program. The library gives it nothing

struct s_own_title { dword number; const char *name; };
extern s_own_title g_own_title;                         // of the program: the number names the folders of its drives T: and U:. title_header.cpp has one, too

// ---- start.cpp

extern dword g_console_number;                          // 1 or 2 for one of two consoles with a cable between them, 0 = this console has no cable

// Switches the console on. `folder` has its drives. The thread that calls this, the first one of the PC, is the first thread of the console from here on.
void kernel_start_here(const char *folder, dword console_number);

// Runs title_main, on a thread of its own, and never comes back. A main function calls these two (native/pc/main.cpp).
void program_starts();

// Ends the program with this exit code. What title_main returns the base library ignores: it would restart the console.
void program_ends(int exit_code);

struct s_left                     // what the program has at the moment. A look at the start and one at the end show what it has not given back
{
	dword handles, objects, threads;                    // an object is what a handle stands for: a file, an event, a thread
	dword blocks, pages;                                // memory for the kernel and for the chips: of the pool, and whole pages
	dword ranges;                                       // of VirtualAlloc; a heap has at least one
	dword game_blocks;                                  // of XMemAlloc
};
s_left what_is_left();

// ---- log.cpp

void kernel_log(const char *format, ...);               // writes a line, as printf does, to the standard error output, with the time in front

// ---- sound_output.cpp

// Gets what the sound chip has played, 32 samples for each speaker, 1,500 frames per second, sometimes several in one call to devices_work: 16 bits,
// left and right in turn, 48,000 a second. It goes on until the program ends, also when no sound is left. The one in the library does nothing; a
// program that has a function with this name replaces it. Here a sound device goes in: native/pc/duet has one for Linux and one for Windows.
void sound_goes_out(const short *samples, dword count);
