// A small made-up title that uses the graphics, the sound, the network and the online library at the same time. Two copies of it run on two consoles. Each
// shows its own triangle, which moves in a circle, and that of the other one, tells the other one where its own is, and hears a tone from where the other
// one is. docs/NATIVE_TITLE.md goes through it step by step.
//
//   title.cpp      the title itself: begin there, with run_program
//   picture.cpp    everything that calls the graphics library
//   tone.cpp       the sound library
//   address.cpp    the network library, until the console has an address
//   online.cpp     the online library, and the packets from console to console
//
// Each of these files reads the headers of only one library, because these do not go together: two of them have a class c_client, for instance.
//
// All numbers that the title calculates are whole ones, or such divided by 64, which a float holds exactly. So they are the same on every processor.
#pragma once
#include "basics.h"

enum { k_picture_count = 600, k_width = 640, k_height = 480 };

struct s_place { short x, y; };                        // on the screen, in pixels from the upper left corner

// ---- picture.cpp

bool graphics_begin();                                 // makes the device
void graphics_wait();                                  // until the display has shown a picture and goes back to the top: about 59.94 times a second
void graphics_draw(const s_place *own, const s_place *other);         // one picture. other: 0 = nobody is there yet
void graphics_end();

// ---- tone.cpp

bool sound_begin();
void sound_step(const s_place *from);                  // once for each picture. from: where the tone comes from, 0 = there is none
void sound_end();

// ---- address.cpp

bool network_begin();
bool network_has_address();                            // asks once; the search goes on by itself
void network_end();

// ---- online.cpp

bool online_begin(bool offers);                        // offers: this console offers a match, the other one looks for it
void online_step(dword picture, const s_place *own);   // once for each picture: goes on with whatever is under way
const s_place *online_other();                         // where the triangle of the other console is, 0 = not heard yet
void online_end();
