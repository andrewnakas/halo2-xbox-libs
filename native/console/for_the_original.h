// Read in front of the files of a console when they are built around the original library, for the emulator (native/tests/around_the_original.py).
// The compiler then has the calling conventions, the names and the pointers to methods of the old compiler by itself.
#pragma once
#define k_around_the_original        // for files that also belong to the consoles of programs: there is no system here, no input and no output

// The kernel's functions are not imported, but written here.
#define __declspec(what)

extern "C"
{
	void *memcpy(void *to, const void *from, unsigned int size);
	void *memset(void *to, int value, unsigned int size);
	int memcmp(const void *a, const void *b, unsigned int size);
	void *memmove(void *to, const void *from, unsigned int size);
	unsigned int strlen(const char *text);
}
