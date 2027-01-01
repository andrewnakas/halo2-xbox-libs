// What the voice engine calls of the sound library and of the base library. Each asks the test, see native/voice/tests/sound_library.py.
#include "console.h"

// Six arguments are the most that one of them has; the test knows how many count. Each is as long as an address, as in native/system/console/kernel.cpp.
#define ASK(name) extern "C" size_t name(size_t a, size_t b, size_t c, size_t d, size_t e, size_t f) { return ask(#name, a, b, c, d, e, f); }

ASK(DirectSoundCreate)
ASK(DirectSoundDoWork)
ASK(IDirectSound_Release)
ASK(IDirectSound_SetEffectData)
ASK(IDirectSound_SetMixBinHeadroom)
// an ARM with 32 bits leaves out one place in front of the time, see KeSetTimer in native/system/console/kernel.cpp
extern "C" size_t IDirectSoundStream_FlushEx(size_t stream, qword time, size_t flags) { return ask("IDirectSoundStream_FlushEx", stream, time, flags); }
ASK(IDirectSoundStream_SetHeadroom)
ASK(IDirectSoundStream_SetMixBins)
ASK(IDirectSoundStream_SetMixBinVolumes)
ASK(sound_create_stream)
ASK(QueryPerformanceCounter)
ASK(QueryPerformanceFrequency)
ASK(GetLastError)
