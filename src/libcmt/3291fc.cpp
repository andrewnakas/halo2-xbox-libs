// C runtime: tests of addresses.
// @flags /O1
extern "C"
{
	int __stdcall IsBadReadPtr(const void *, unsigned int);
	int __stdcall IsBadWritePtr(void *, unsigned int);
	int __stdcall IsBadCodePtr(int (__stdcall *)());
}

extern "C" int __cdecl function_3291fc(const void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadReadPtr(memory, size))
		valid = 0;
	return valid;
}

extern "C" int __cdecl function_329217(void *memory, unsigned int size)
{
	int valid = 1;
	if (IsBadWritePtr(memory, size))
		valid = 0;
	return valid;
}

int __cdecl _ValidateExecute(int (__stdcall *code)())
{
	int valid = 1;
	if (IsBadCodePtr(code))
		valid = 0;
	return valid;
}
