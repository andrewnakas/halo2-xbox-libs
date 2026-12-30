// The ports of the console for controllers, and the sockets of a gamepad for memory units and headsets, by number: for USB (src/xpp), the
// voice engine (src/xvoice) and the search for accounts on memory units (src/xonline). Only macros, which declare nothing: the number of
// declarations in front of a class can change its code.
#pragma once

#define k_port_count 4
#define k_sockets_per_port 2           // each gamepad has two

// The slot of a device is its place as one number: 0..3 = in a port of the console, or in the first socket of the gamepad there; 16..19 = in
// the second socket of the gamepad there. Where the devices of a kind are given as bits, the slot is the number of the bit.
#define k_slot_second_socket 16
