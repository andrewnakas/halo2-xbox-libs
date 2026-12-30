// The two entries of src/zlib/one_call.cpp, for a program that calls them. zlib.h declares two functions of zlib itself under the same names, with
// fewer parameters; they are not built here. So this header gives those two other names, and a program includes it in place of zlib.h.
#pragma once
#define compress2 zlib_compress2
#define uncompress zlib_uncompress
#include "../../src/zlib/orig/zlib.h"
#undef compress2
#undef uncompress

#ifdef __cplusplus
extern "C" {
#endif
// Both return Z_OK or an error of zlib.h. *target_length is the room at `target`, and becomes the length of the result. `allocate` and `release` may
// be null: then zlib calls calloc and free. See one_call.cpp.
int compress2(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, int level, alloc_func allocate, free_func release,
	voidpf opaque);
int uncompress(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, alloc_func allocate, free_func release, voidpf opaque);
#ifdef __cplusplus
}
#endif
