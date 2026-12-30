// Packs or unpacks what the test sends, with the two entries of src/zlib/one_call.cpp. A case: 1 to pack or 0 to unpack, the level, the room for the
// result in bytes, whether the library gets functions for its memory (else it calls calloc and free), and the data. The answer: the result, what
// the library has left in the place for the length, and all of the room.
#include "message.h"
#include "one_call.h"

// The two functions for memory. Fresh memory is full of the byte cd, as the test has it for the original: so both see the same if they read what they
// have not written.
static voidpf allocate(voidpf, uInt count, uInt size)
{
	void *block = malloc((size_t)count * size);

	if (block != NULL)
		memset(block, 0xcd, (size_t)count * size);
	return block;
}

static void release(voidpf, voidpf block)
{
	free(block);
}

int main()
{
	uint32_t pack;

	while (read_number(&pack))
	{
		int level = (int)take_number();
		uint32_t room = take_number();
		int own_memory = (int)take_number();
		uint32_t size;
		unsigned char *data = take_block(&size);
		unsigned char *result = (unsigned char *)malloc(room ? room : 1);
		uLongf length = room;
		alloc_func give = own_memory ? allocate : NULL;
		free_func take_back = own_memory ? release : NULL;
		int status;

		if (result == NULL)
			give_up("no memory");
		memset(result, 0xee, room);
		status = pack ? compress2(result, &length, data, size, level, give, take_back, NULL)
			: uncompress(result, &length, data, size, give, take_back, NULL);
		put_number((uint32_t)status);
		put_number((uint32_t)length);
		put_block(result, room);
		free(result);
		free(data);
	}
	return 0;
}
