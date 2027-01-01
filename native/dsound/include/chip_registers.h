// The registers of the sound chip as the sources write them. On the console APU(VOICE) is a place in memory; here it is an object that hands each
// write to chip_write and each read to chip_read (chip.h, or what a port has in place of it). Read in front of
// include/dsound_registers.h, whose macros APU_AT, CODEC, CODEC_WORD and CODEC_BYTE make these objects (native/dsound/instead).
#pragma once
#include "chip.h"

template <class number> struct s_chip_register
{
	dword address;

	s_chip_register(dword in_address) : address(in_address) {}
	operator number() const { return (number)chip_read(address, sizeof(number)); }
	number operator=(number value) const { chip_write(address, value, sizeof(number)); return value; }
	number operator=(const s_chip_register &other) const { return *this = (number)other; }

	// The address of a register is only taken to reach those after it: (&APU(MIXBIN_HEADROOM))[mixbin].
	s_chip_register operator&() const { return *this; }
	s_chip_register operator[](dword index) const { return s_chip_register(address + index * sizeof(number)); }
};
