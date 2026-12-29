// The kinds of USB devices as a title names them: by the address of a record. The USB library (src/xpp) has the records; the voice library and the
// online library use some of them.
#pragma once
#include "layout_checks.h"

// The slots that have a device of a type, one bit for each slot. The title looks at them with input_get_device_changes. The address of this
// record stands for the type in the title's calls.
struct s_device_type
{
	unsigned long current;        // 0x0: the slots that have a device now
	unsigned long changed;        // 0x4: those in which one was put in or taken out since the title has looked
	unsigned long previous;       // 0x8: those that had one when it looked
};
CHECK_SIZE(s_device_type, 0xc);

extern s_device_type g_memory_unit_type;
extern s_device_type g_microphone_type, g_headphone_type;
extern s_device_type g_wide_microphone_type;       // microphones that can have other sample rates
