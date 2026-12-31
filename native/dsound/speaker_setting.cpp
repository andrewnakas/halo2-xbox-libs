// The question for the speakers that are connected. src/libcmt/audio_flags.cpp knows this function of the kernel by the name of the jump that leads there. A
// console that has the network, too, has it already (native/xnet/console/system.cpp); then the linker leaves this file in the library.
#include "dsound_lib.h"

extern "C" long __stdcall ExQueryNonVolatileSetting_2d6f9c(unsigned long index, unsigned long *type, void *data, unsigned long size, unsigned long *result_size)
{
	return ExQueryNonVolatileSetting(index, type, data, size, result_size);
}
