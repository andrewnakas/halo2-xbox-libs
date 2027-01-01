// The search for a character in a text.
//
// The C version of src/libcmt/strchr.asm.
#include "crt.h"

// Returns the address of the first byte equal to (char)c in the text, or null if there is none. With 0 for `c` it finds the end.
// Stands for strchr_and_exit (0x3219e0). The entry for strchr is at 3219f0.
//
// The original checks four bytes at once. Adding 0x7efefeff propagates a carry through each nonzero low byte until a zero breaks the chain.
// It tests bits 8, 16, 24 and 31 for a missing change, then checks candidates byte by byte. A high byte of 0x80 can mimic zero.
// XOR with four copies of `c` turns matches into zeros for the same test.
char *crt_strchr(const char *text, int c)
{
	for (; *text != (char)c; text++)
	{
		if (*text == 0)
		{
			return 0;
		}
	}
	return (char *)text;
}
