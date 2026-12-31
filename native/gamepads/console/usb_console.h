// The console around the USB library for a program that has threads, a clock and memory of its own, such as a port of a game. It stands on the kernel of
// native/console and has one chip, the made-up USB controller with four gamepads (native/xpp/chip/usb_chip.h). Begin with gamepads_start.
//
// All of these are for one thread at a time: native/gamepads/program.cpp shows the lock that a program puts around them and around the calls of the library.
// Two calls of the library, XInputOpen and XInputClose, wait until the gamepad has answered. Only a thread of the console can do that: gamepads_wait_for.
#pragma once
#include "xl.h"

struct s_gamepad_data                                  // what a player does, as the gamepad reports it
{
	byte digital;                                      // a bit for each of the eight digital buttons
	byte unused;
	byte analog[8];                                    // how far each of the others is pressed, up to 255
	short sticks[4];                                   // left x and y, right x and y
};

void gamepads_start();                                 // switches the console on. Then the program calls XInitDevices
void gamepads_pass_time(dword milliseconds);           // the console goes on. A program that has a real clock calls it with what has gone by since the last time
void gamepads_wait_for(void (*work)(void *), void *argument);          // calls the function on a thread of the console, which goes on until it is over
void gamepad_plug(dword slot, bool is_there);          // puts a gamepad into the port of a player, 0 to 3, or takes it out
void gamepad_press(dword slot, const s_gamepad_data *data);            // the gamepad reports it, if it is not what it has reported last
void gamepad_motors(dword slot, word *left, word *right);              // how fast the motors shall run, 0 to 65535
