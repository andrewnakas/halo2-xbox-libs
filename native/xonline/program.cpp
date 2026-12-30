// Unpacks files with the unpacker of the online library, block by block, as the installation of a download does with the blocks of a cabinet.
#include "message.h"
#include "xonline_lib.h"

// The message: the size of the window, how many blocks there are, and for each its size when it is unpacked and the packed bytes. The answer: whether the
// unpacker is ready, and for each block whether that went well, how many bytes were written, and these.
int main()
{
	static s_unpacker unpacker;
	c_client *const client = 0;      // the functions are methods, but they do not look at their object
	uint32_t window_size;

	while (read_number(&window_size))
	{
		unsigned char *window = (unsigned char *)malloc(window_size);
		uint32_t count = take_number();

		put_number(client->lzx_init(window, window_size, &unpacker));
		for (; count != 0; count--)
		{
			uint32_t size = take_number(), packed_size;
			unsigned char *data = take_block(&packed_size), *out = (unsigned char *)malloc(size);
			unsigned char *packed = (unsigned char *)calloc(packed_size + 4, 1);      // the unpacker reads ahead
			dword written;

			memcpy(packed, data, packed_size);
			put_number(client->lzx_unpack(&unpacker, size, packed, packed_size, out, &written));
			put_number(written);
			put_block(out, size);
			free(packed);
			free(out);
			free(data);
		}
		free(window);
	}
	return 0;
}
