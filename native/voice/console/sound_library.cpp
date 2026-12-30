// What the voice engine calls of the sound library and of the base library. Each asks the test, see native/voice/tests/sound_library.py.
#include "console.h"

// Six arguments are the most that one of them has; the test knows how many count.
#define ASK(name) extern "C" dword name(dword a, dword b, dword c, dword d, dword e, dword f) { return ask(#name, a, b, c, d, e, f); }

ASK(DirectSoundCreate)
ASK(DirectSoundDoWork)
ASK(IDirectSound_Release)
ASK(IDirectSound_SetEffectData)
ASK(IDirectSound_SetMixBinHeadroom)
ASK(IDirectSoundStream_FlushEx)
ASK(IDirectSoundStream_SetHeadroom)
ASK(IDirectSoundStream_SetMixBins)
ASK(IDirectSoundStream_SetMixBinVolumes)
ASK(sound_create_stream)
ASK(QueryPerformanceCounter)
ASK(QueryPerformanceFrequency)
ASK(GetLastError)
ASK(XMemAlloc)
ASK(XMemFree)
