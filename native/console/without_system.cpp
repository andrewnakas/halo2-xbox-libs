// The functions of the C library that compilers call by themselves, for the console around the original, which has no other one.
#ifdef k_around_the_original
extern "C"
{
	int _fltused;                 // a program for Windows that calculates with floats asks for this name; nobody reads it

	void *memmove(void *to, const void *from, unsigned int size)
	{
		char *out = (char *)to;
		const char *in = (const char *)from;
		if (out <= in || out >= in + size)
			while (size-- > 0)
				*out++ = *in++;
		else
			while (size-- > 0)
				out[size] = in[size];
		return to;
	}

	void *memcpy(void *to, const void *from, unsigned int size)
	{
		return memmove(to, from, size);
	}

	void *memset(void *to, int value, unsigned int size)
	{
		for (char *out = (char *)to; size > 0; size--)
			*out++ = (char)value;
		return to;
	}

	int memcmp(const void *a, const void *b, unsigned int size)
	{
		const unsigned char *left = (const unsigned char *)a, *right = (const unsigned char *)b;
		for (; size > 0; size--, left++, right++)
			if (*left != *right)
				return *left - *right;
		return 0;
	}

	char *strcpy(char *to, const char *from)
	{
		for (unsigned int i = 0; (to[i] = from[i]) != 0; i++)
			;
		return to;
	}

	unsigned int strlen(const char *text)
	{
		unsigned int length = 0;
		while (text[length] != 0)
			length++;
		return length;
	}
}
#endif
