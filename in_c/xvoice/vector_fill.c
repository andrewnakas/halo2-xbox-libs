// Copies, clears and fills vectors. src/xvoice/vector_fill.asm has ordinary and streaming stores for the same operations.
// Both versions write the same bytes. These C functions accept any alignment and write nothing for nonpositive counts.
// Pass nonnegative byte counts to the original copies.
//
// prefetch_for_one_use (0x35c4a0) and prefetch_to_all_caches (0x35c4f0) only read a vector ahead into the cache. They change nothing that a
// program can see, so there is nothing to write in C.
#include <string.h>
#include "signal.h"

// Copies bytes; the areas must not overlap. The original returns the number of bytes, which nothing uses.
// Stands for copy_bytes (0x35bb50) and stream_copy_bytes (0x35c540).
void copy_bytes(const void *source, void *dest, int bytes)
{
	if (bytes > 0)
	{
		memcpy(dest, source, (size_t)bytes);
	}
}

// Clears bytes and returns `dest`.
// Stands for clear_bytes (0x35bd62) and stream_clear_bytes (0x35c682).
void *clear_bytes(void *dest, int bytes)
{
	if (bytes > 0)
	{
		memset(dest, 0, (size_t)bytes);
	}
	return dest;
}

// Repeats a separate `size`-byte value `count` times and returns `dest`. The first column gives the element size in bytes.
//    1    fill_bytes (0x35be95), stream_fill_bytes (0x35c7b3)
//    2    fill_words (0x35bfd3), stream_fill_words (0x35c8f1)
//    4    fill_dwords (0x35c140), stream_fill_dwords (0x35ca60)
//    8    fill_qwords (0x35c290), stream_fill_qwords (0x35cbc0)
//   16    fill_qword_pairs (0x35c3a0), stream_fill_qword_pairs (0x35ccd0)
void *fill_elements(const void *value, unsigned int size, void *dest, int count)
{
	unsigned char *element = (unsigned char *)dest;

	for (; count > 0; count--)
	{
		memcpy(element, value, size);
		element += size;
	}
	return dest;
}
