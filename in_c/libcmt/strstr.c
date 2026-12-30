// The search for a text in another one.
//
// The C version of src/libcmt/strstr.asm.
#include "crt.h"

// Returns the address of the first place where `part` is in the text, or null if there is none. An empty part is found at the start.
// Stands for strstr (0x3217c0), which looks for the first two characters of the part and then compares the rest. It leaves a part of one
// character to strchr.
char *crt_strstr(const char *text, const char *part)
{
	for (;; text++)
	{
		size_t i = 0;

		while (part[i] != 0 && text[i] == part[i])
		{
			i++;
		}
		if (part[i] == 0)
		{
			return (char *)text;
		}
		if (*text == 0)
		{
			return 0;
		}
	}
}
