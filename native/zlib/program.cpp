// Packs or unpacks what the test sends, with the two entries of src/zlib/one_call.cpp. A case: 1 to pack or 0 to unpack, the level, the room for the
// result in bytes, whether the library gets functions for its memory (else it calls calloc and free), and the data. The answer: the result, what
// the library has left in the place for the length, all of the room, and g_left_behind. A case that begins with 2 goes piece by piece, see run_pieces.
#include "message.h"
#define NO_DUMMY_DECL                     // zlib.h leaves it to deflate.h to say what is in the state
#include "one_call.h"
#include "../../src/zlib/orig/deflate.h"

// Blocks that the library has got and not given back. A call without the word of the owner, k_owner, counts as 1,000 of them.
static uint32_t g_left_behind;
#define k_owner ((voidpf)&g_left_behind)

// The two functions for memory. Fresh memory is full of the byte cd, as the test has it for the original: so both see the same if they read what they
// have not written.
static voidpf allocate(voidpf owner, uInt count, uInt size)
{
	void *block = malloc((size_t)count * size);

	g_left_behind += owner == k_owner ? 1 : 1000;
	if (block != NULL)
		memset(block, 0xcd, (size_t)count * size);
	return block;
}

static void release(voidpf owner, voidpf block)
{
	if (owner != k_owner)
	{
		g_left_behind += 1000;
		return;
	}
	g_left_behind--;
	free(block);
}

// Gives the stream the next piece: so many bytes of `data`, of which `taken` have been used, but no more than there are, and room for so many bytes at `to`.
static void give_piece(z_stream *stream, unsigned char *data, uint32_t size, uint32_t taken, uint32_t count, unsigned char *to, uint32_t room)
{
	stream->next_in = data + taken;
	stream->avail_in = count < size - taken ? count : size - taken;
	stream->next_out = to;
	stream->avail_out = room;
}

// Packs data piece by piece with the functions of zlib itself, and unpacks the result piece by piece. The message: the level, the bits of the window
// (negative: without header and checksum), how much memory the state gets, the strategy, whether zlib is to find out what kind of data it is, the data, for
// each step of packing the bytes of input, the flush and the room for output, and for each step of unpacking the input, the room and the flush. After the last step the
// rest comes with much room. If zlib refuses to pack with such numbers, it is asked whether it would unpack with this window, and then gets a stream for which it
// needs a dictionary.
static void run_pieces(void)
{
	int level = (int)take_number(), window_bits = (int)take_number(), memory_level = (int)take_number(), strategy = (int)take_number();
	uint32_t is_unknown = take_number(), size, step_count, unpack_count, room, packed_size, i;
	unsigned char *data = take_block(&size), *packed, *unpacked;
	uint32_t *steps = (uint32_t *)take_block(&step_count), *unpack_steps = (uint32_t *)take_block(&unpack_count);
	z_stream stream;
	int result;

	step_count /= 3 * sizeof(uint32_t);
	unpack_count /= 3 * sizeof(uint32_t);
	room = 2 * size + 1000 + 20 * step_count;
	packed = (unsigned char *)calloc(room, 1);
	unpacked = (unsigned char *)calloc(size + 1, 1);
	memset(&stream, 0, sizeof(stream));
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = k_owner;
	// packing
	result = deflateInit2_(&stream, level, Z_DEFLATED, window_bits, memory_level, strategy, ZLIB_VERSION, sizeof(stream));
	put_number(result);
	if (result == Z_OK)
	{
		if (is_unknown)
			((deflate_state *)stream.state)->data_type = Z_UNKNOWN;
		for (i = 0; result != Z_STREAM_END && i < step_count + 5; i++)
		{
			uint32_t left = room - stream.total_out;

			if (i < step_count)
				give_piece(&stream, data, size, stream.total_in, steps[3 * i], packed + stream.total_out, steps[3 * i + 2] < left ? steps[3 * i + 2] : left);
			else
				give_piece(&stream, data, size, stream.total_in, size, packed + stream.total_out, left);
			result = deflate(&stream, i < step_count ? (int)steps[3 * i + 1] : Z_FINISH);
			put_number(result);
			put_number(stream.avail_in);
			put_number(stream.avail_out);
		}
		put_number(((deflate_state *)stream.state)->data_type);
		packed_size = stream.total_out;
		put_number(deflateEnd(&stream));
		put_block(packed, packed_size);

		// unpacking
		put_number(result = inflateInit2_(&stream, window_bits, ZLIB_VERSION, sizeof(stream)));
		for (i = 0; result >= 0 && result != Z_STREAM_END && i < unpack_count + 5; i++)
		{
			uint32_t left = size + 1 - stream.total_out;

			if (i < unpack_count)
				give_piece(&stream, packed, packed_size, stream.total_in, unpack_steps[3 * i], unpacked + stream.total_out,
					unpack_steps[3 * i + 1] < left ? unpack_steps[3 * i + 1] : left);
			else
				give_piece(&stream, packed, packed_size, stream.total_in, packed_size, unpacked + stream.total_out, left);
			result = inflate(&stream, i < unpack_count ? (int)unpack_steps[3 * i + 2] : Z_FINISH);
			put_number(result);
			if (result == Z_BUF_ERROR)
				result = Z_OK;                // no more input or no more room than before: the next step brings some
			put_number(stream.avail_in);
			put_number(stream.avail_out);
		}
		put_block(unpacked, stream.total_out);
		put_number(inflateEnd(&stream));
	}
	else
	{
		// the head of a stream that asks for a dictionary with this checksum
		static unsigned char s_wants_dictionary[] = { 0x78, 0xbb, 0x81, 0x72, 0x63, 0x54, 0, 0 };

		put_number(result = inflateInit2_(&stream, window_bits, ZLIB_VERSION, sizeof(stream)));
		for (i = 0; result == Z_OK && i < sizeof(s_wants_dictionary); i++)
		{
			give_piece(&stream, s_wants_dictionary, sizeof(s_wants_dictionary), stream.total_in, 1, unpacked, 1);
			put_number(inflate(&stream, Z_SYNC_FLUSH));
			put_number(stream.adler);
		}
		if (result == Z_OK)
			inflateEnd(&stream);
	}
	put_number(g_left_behind);
	free(data);
	free(steps);
	free(unpack_steps);
	free(packed);
	free(unpacked);
}

int main()
{
	uint32_t pack;

	while (read_number(&pack))
	{
		g_left_behind = 0;
		if (pack == 2)
		{
			run_pieces();
			continue;
		}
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
		status = pack ? compress2(result, &length, data, size, level, give, take_back, k_owner)
			: uncompress(result, &length, data, size, give, take_back, k_owner);
		put_number((uint32_t)status);
		put_number((uint32_t)length);
		put_block(result, room);
		put_number(g_left_behind);
		free(result);
		free(data);
	}
	return 0;
}
