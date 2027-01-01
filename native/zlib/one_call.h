// Use -I native/zlib and include "one_call.h" for the game's compress2 and uncompress. See docs/examples/file.cpp.
// Rename the shorter declarations while reading zlib.h. The build links only the wrappers in src/zlib/one_call.cpp.
#pragma once
#define compress2 zlib_compress2
#define uncompress zlib_uncompress
#include "../../src/zlib/orig/zlib.h"
#undef compress2
#undef uncompress

#ifdef __cplusplus
extern "C" {
#endif
// Pass the capacity in bytes in *target_length. On Z_OK it holds the result size. On error it stays unchanged.
// Keep both lengths within UINT_MAX. Pass null callbacks for calloc and free.
int compress2(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, int level, alloc_func allocate, free_func release,
	voidpf opaque);
int uncompress(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, alloc_func allocate, free_func release, voidpf opaque);
#ifdef __cplusplus
}
#endif
