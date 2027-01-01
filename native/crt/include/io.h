// The header of the old compiler with this name declares calls for files by number. Of these src/libcmt/streams.cpp needs only this one. Files that are no
// sources of src/libcmt get the header of the system: on Windows some headers there read it. crt_system_names.h, which is read in front of those sources
// only, makes a macro of fopen.
#pragma once
#ifdef fopen
extern "C" int _sopen(const char *name, int flags, int sharing, int mode);
#else
#include_next <io.h>
#endif
