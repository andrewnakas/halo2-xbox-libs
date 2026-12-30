// The memory of the C versions of the voice library in the tests, which are compiled with -Dmalloc=counted_malloc -Dfree=counted_free: it counts
// what is allocated, refuses an allocation if a test wants that, and looks at the bytes right behind a block when it is freed.
#undef malloc
#undef free
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define k_head 16            // bytes in front of a block, for its size
#define k_guard 16           // bytes behind it
#define k_new 0xcd           // what is in new memory, so that a value that was never set shows

int g_memory_blocks;         // how many are allocated now
int g_memory_refuse;         // which allocation is refused: 1 is the next one, 0 none
int g_memory_spoiled;        // how many blocks had other bytes than k_new there when they were freed

void *counted_malloc(size_t size)
{
	unsigned char *block;

	if (g_memory_refuse > 0 && --g_memory_refuse == 0)
	{
		return 0;
	}
	block = malloc(k_head + size + k_guard);
	memcpy(block, &size, sizeof size);
	memset(block + k_head, k_new, size + k_guard);
	g_memory_blocks++;
	return block + k_head;
}

void counted_free(void *memory)
{
	unsigned char *block = (unsigned char *)memory - k_head;
	size_t size;
	int i;

	if (memory == 0)
	{
		return;
	}
	memcpy(&size, block, sizeof size);
	for (i = 0; i < k_guard; i++)
	{
		if (block[k_head + size + i] != k_new)
		{
			g_memory_spoiled++;
			break;
		}
	}
	g_memory_blocks--;
	free(block);
}
