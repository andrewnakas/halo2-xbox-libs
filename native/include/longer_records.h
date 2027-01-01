// Which records may be longer with 64 bits than on the console: all of them, for a library that has no list of its own in its folder `include`, as the
// network has in native/xnet/include/longer_records.h.
#pragma once
#ifndef IS_LONGER              // native/addresses.py says 0, so that the compiler names each of them
#define IS_LONGER(type) 1
#endif
