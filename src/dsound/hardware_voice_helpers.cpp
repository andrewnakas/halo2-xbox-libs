// Looks at notifications and packets, and turns bytes into samples and back. These small functions are in a file of their own
// because the compiler must not see them when it compiles their callers.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Returns true if the notification has been written. The processor does that. The one for the end is also written by
// c_hardware_voice::unlink, when it takes out a voice that was not stopped before.
// @retail 0x37f407
long c_notifier::is_done(dword index)
{
	switch (entries[index].state)          // in this form for the compiler only
	{
	case _notification_written:
		return 1;
	case _notification_pending:
		return 0;
	default:
		return 0;
	}
}

// Returns how many samples of each channel these bytes hold. A block that is not complete does not count.
// @retail 0x37f425
dword c_hardware_voice::bytes_to_samples(dword bytes)
{
	dword samples = bytes / settings->format.block_size;
	if (settings->format.tag == WAVE_FORMAT_PACKED)
		samples *= k_packed_block_samples;
	return samples;
}

// Returns how many bytes a number of samples of each channel takes. Of compressed data only whole blocks of 64 samples count: less
// than 64 give 0.
// @retail 0x37f43e
dword c_hardware_voice::samples_to_bytes(dword samples)
{
	if (settings->format.tag == WAVE_FORMAT_PACKED)
		return samples / k_packed_block_samples * settings->format.block_size;
	return settings->format.block_size * samples;
}

// Returns true if packets wait or are in a part, whether it plays or is paused. Those that only wait to be given back do not count.
// @retail 0x37f460
long c_hardware_stream::has_packets()
{
	return waiting.next != &waiting || parts_filled;
}
