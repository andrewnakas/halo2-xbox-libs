// Read in front of the files of this folder when they are built around the original library, for the emulator (build.py, for_the_original). The
// compiler then has the calling conventions, the names and the pointers to methods of the old compiler by itself.
#pragma once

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
