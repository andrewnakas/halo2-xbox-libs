// The two functions of a game from which all libraries take their memory (include/title_memory.h). These hand over to those that the base library has for a
// game without any of its own, and count. A program that has functions with these names replaces both.
#include "parts.h"
#include "title_memory.h"

dword g_game_blocks;

extern "C"
{
	void *__stdcall XMemAlloc(unsigned long size, unsigned long attributes)
	{
		void *memory = XMemAllocDefault(size, attributes);
		g_game_blocks += memory != 0;
		return memory;
	}

	void __stdcall XMemFree(void *memory, unsigned long attributes)
	{
		g_game_blocks -= memory != 0;
		XMemFreeDefault(memory, attributes);
	}
}
