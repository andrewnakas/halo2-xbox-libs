// Copying bytes, also between ranges that overlap.
//
// The C version of src/libcmt/memcpy.asm.
#include "crt.h"

// Copies `count` bytes and returns `to`. The ranges may overlap, so it is memmove, too: if `to` lies inside of the source, the last byte goes
// first, so that none is overwritten before it was copied.
// Stands for memcpy (0x320890), which copies four bytes at a time.
void *crt_memcpy(void *to, const void *from, size_t count)
{
	unsigned char *dest = (unsigned char *)to;
	const unsigned char *source = (const unsigned char *)from;

	// As numbers, because C does not say how addresses in separate ranges compare. If `to` lies below the source, the difference is very large.
	if ((uintptr_t)to - (uintptr_t)from < count)
	{
		while (count > 0)
		{
			count--;
			dest[count] = source[count];
		}
	}
	else
	{
		size_t i;

		for (i = 0; i < count; i++)
		{
			dest[i] = source[i];
		}
	}
	return to;
}
