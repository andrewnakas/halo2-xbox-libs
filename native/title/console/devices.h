// The devices of the title's console: what lies behind the libraries here, and has to be a real thing in a port. Three of them work side by side: the end of
// the network cable (native/xnet/console/cable_driver.cpp), the sound chip (native/dsound/include/chip.h) and the graphics chip
// (native/d3d8/chip/graphics_chip.h).
//
//   devices.cpp           brings them together: the memory that they share, when each has something to do, what they were told
//   graphics.cpp          the graphics chip: its registers, and when the display goes back to the top
//   graphics_log.c        writes down what the graphics chip is told
//   graphics_kernel.cpp   what only the graphics library asks of the kernel
//   memory_places.h       the addresses of the memory; the linker has the first one from native/build.py
//   memory_on_linux.cpp, memory_on_windows.cpp   put it there
#pragma once
#include "xl.h"
#include "kernel.h"
#include "memory_places.h"

// ---- devices.cpp

void devices_tell();                                   // tells the test what both chips were told since the last time

// ---- graphics.cpp

void graphics_start();
void graphics_work();                                  // lets the display go back to the top if it is time for it
int64 graphics_next_time();                            // when that is
void graphics_wait_for_display();                      // for a loop that waits for the chip: time goes by until then
bool graphics_wants_processor();
bool graphics_shows_second_half();                     // which half of its lines the display draws, for a television
const dword k_graphics_line = 3;                       // on which the chip interrupts

// ---- graphics_log.c

extern "C"
{
	void graphics_log_tell(unsigned int news, unsigned int a, unsigned int b, unsigned int c);         // for s_gpu::tell
	// Moves the log to `to`, and empties it. Returns its size in bytes; if that is more than `room`, nothing was moved.
	unsigned int graphics_log_take(void *to, unsigned int room);
}
