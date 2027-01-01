// The zlib test driver reads one request at a time from standard input. See tests/test_zlib.py and message.h.
// For 0 (unpack) or 1 (pack), main writes status, length, the whole output buffer and the allocation balance.
// For 2, run_pieces reports each deflate and inflate step as well as the packed and unpacked bytes.
// For 3, run_reset reports the counters and checksum before and after resetting an unfinished stream.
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

// Offer up to count unread bytes and room bytes of output. The caller chooses where output begins.
static void give_piece(z_stream *stream, unsigned char *data, uint32_t size, uint32_t count, unsigned char *to, uint32_t room)
{
	stream->next_in = data + stream->total_in;
	stream->avail_in = count < size - stream->total_in ? count : size - stream->total_in;
	stream->next_out = to;
	stream->avail_out = room;
}

// Each step gives input bytes, flush mode and output space. Unpacking swaps the last two fields.
// After the requested steps, try up to five times to finish with all remaining input and space.
static void run_steps(z_stream *stream, bool packing, unsigned char *data, uint32_t size, unsigned char *out, uint32_t room,
	const uint32_t *steps, uint32_t count)
{
	for (uint32_t i = 0; i < count + 5; i++)
	{
		uint32_t input = size, space = room - stream->total_out;
		int flush = Z_FINISH;

		if (i < count)
		{
			const uint32_t *step = steps + 3 * i;
			uint32_t limit = step[packing ? 2 : 1];

			input = step[0];
			flush = (int)step[packing ? 1 : 2];
			if (space > limit)
				space = limit;
		}
		give_piece(stream, data, size, input, out + stream->total_out, space);
		int status = packing ? deflate(stream, flush) : inflate(stream, flush);
		put_number(status);
		put_number(stream->avail_in);
		put_number(stream->avail_out);
		// Stop at stream end. Only unpacking stops on errors other than Z_BUF_ERROR.
		if (status == Z_STREAM_END || (!packing && status < 0 && status != Z_BUF_ERROR))
			break;
	}
}

// If deflate rejects the settings, try the same window with a stream that requests a preset dictionary.
static void try_dictionary(z_stream *stream, unsigned char *out)
{
	// RFC 1950 header with FDICT set and dictionary checksum 0x81726354. Feed one byte per call.
	static unsigned char header[] = { 0x78, 0xbb, 0x81, 0x72, 0x63, 0x54, 0, 0 };

	for (uint32_t i = 0; i < sizeof(header); i++)
	{
		give_piece(stream, header, sizeof(header), 1, out, 1);
		put_number(inflate(stream, Z_SYNC_FLUSH));
		put_number(stream->adler);
	}
	inflateEnd(stream);
}

// Read the deflate settings and type detection flag, then three blocks of data, packing steps and unpacking steps.
// A negative window size selects a raw stream without a header or checksum.
static void run_pieces(void)
{
	int level = (int)take_number(), window_bits = (int)take_number(), memory_level = (int)take_number(), strategy = (int)take_number();
	uint32_t detect_type = take_number(), size, step_count, unpack_count, packed_size = 0;
	unsigned char *data = take_block(&size), *packed, *unpacked;
	uint32_t *steps = (uint32_t *)take_block(&step_count), *unpack_steps = (uint32_t *)take_block(&unpack_count);
	z_stream stream = {};

	step_count /= 3 * sizeof(uint32_t);
	unpack_count /= 3 * sizeof(uint32_t);
	uint32_t room = 2 * size + 1000 + 20 * step_count;
	packed = (unsigned char *)calloc(room, 1);
	unpacked = (unsigned char *)calloc(size + 1, 1);
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = k_owner;

	int pack_status = deflateInit2_(&stream, level, Z_DEFLATED, window_bits, memory_level, strategy, ZLIB_VERSION, sizeof(stream));
	put_number(pack_status);
	if (pack_status == Z_OK)
	{
		if (detect_type)
			((deflate_state *)stream.state)->data_type = Z_UNKNOWN;
		run_steps(&stream, true, data, size, packed, room, steps, step_count);
		put_number(((deflate_state *)stream.state)->data_type);
		packed_size = stream.total_out;
		put_number(deflateEnd(&stream));
		put_block(packed, packed_size);
	}

	int unpack_status = inflateInit2_(&stream, window_bits, ZLIB_VERSION, sizeof(stream));
	put_number(unpack_status);
	if (pack_status == Z_OK)
	{
		if (unpack_status >= 0 && unpack_status != Z_STREAM_END)
			run_steps(&stream, false, packed, packed_size, unpacked, size + 1, unpack_steps, unpack_count);
		put_block(unpacked, stream.total_out);
		put_number(inflateEnd(&stream));
	}
	else if (unpack_status == Z_OK)
		try_dictionary(&stream, unpacked);
	put_number(g_left_behind);
	free(data);
	free(steps);
	free(unpack_steps);
	free(packed);
	free(unpacked);
}

// inflateReset must start a fresh checksum even if the previous block was incomplete.
static void run_reset()
{
	uint32_t size;
	unsigned char *data = take_block(&size), out[16];
	z_stream stream = {};
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = k_owner;
	int status = inflateInit(&stream);
	put_number(status);
	if (status == Z_OK)
	{
		give_piece(&stream, data, size, size, out, sizeof(out));
		put_number(inflate(&stream, Z_NO_FLUSH));
		put_number(stream.total_in);
		put_number(stream.total_out);
		put_number(stream.adler);
		put_number(inflateReset(&stream));
		put_number(stream.total_in);
		put_number(stream.total_out);
		put_number(stream.adler);
		put_number(inflateEnd(&stream));
	}
	put_number(g_left_behind);
	free(data);
}

int main()
{
	uint32_t pack;

	while (read_number(&pack))
	{
		g_left_behind = 0;
		if (pack == 3)
		{
			run_reset();
			continue;
		}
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
