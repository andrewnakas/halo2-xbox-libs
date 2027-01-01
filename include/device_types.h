// The kinds of USB devices as a title names them: by the address of a record. The USB library (src/xpp) has the records; the voice library and the
// online library use some of them.
#pragma once
#include "layout_checks.h"

// The slots that have a device of a type, one bit for each slot. The title looks at them with XGetDeviceChanges. The address of this
// record stands for the type in the title's calls.
struct s_device_type
{
	unsigned long current;        // 0x0: the slots that have a device now
	unsigned long changed;        // 0x4: insertions and removals since XGetDeviceChanges, including exchanges
	unsigned long previous;       // 0x8: slots occupied at the last XGetDeviceChanges
};
CHECK_SIZE(s_device_type, 0xc);

extern "C" s_device_type XDEVICE_TYPE_MEMORY_UNIT_TABLE;
extern "C" s_device_type XDEVICE_TYPE_VOICE_MICROPHONE_TABLE, XDEVICE_TYPE_VOICE_HEADPHONE_TABLE;
extern s_device_type g_wide_microphone_type;       // microphones that can have other sample rates
