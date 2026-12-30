// The search for a character in a text.
//
// The C version of src/libcmt/strchr.asm.
#include "crt.h"

// Returns the address of the first `c` in the text, or null if there is none; with 0 for `c` it finds the end.
// Stands for strchr (0x3219e0).
//
// The original looks at four characters at a time, once the text is aligned: it can tell with a few additions on the whole word whether one of
// them is zero. For that it adds 7efefeffh. The lowest byte passes a carry on to the next one unless it is zero, and so do the two after it if they
// got one. A carry changes the lowest bit of the byte that gets it, so the first change that is missing shows a zero. (The highest byte shows its
// carry in its own highest bit; 80h looks like a zero there, and is looked at once more.) The characters equal to `c` become zeros by an exclusive or
// with `c` in all four places, and the same test finds them.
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
