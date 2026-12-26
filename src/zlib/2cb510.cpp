// zlib 1.1.4 (Jean-loup Gailly, Mark Adler; zlib licence, see orig/README), which D3DX brings along. The version is in retail's own strings.
// The sources stand unchanged in orig/; this file links them and calls the two entries the game uses.
// @flags /O2 /Gz /arch:SSE /d2inlT40
// @ltcg
// @nopin
// @with orig/deflate.c
// @with orig/inflate.c
// @with orig/trees.c
// @with orig/zutil.c
// @with orig/adler32.c
// @with orig/infblock.c
// @with orig/inftrees.c
// @with orig/infcodes.c
// @with orig/infutil.c
// @with orig/inffast.c
// @symbol _z_errmsg 0x475dc0
// @symbol compress2 0x2cb510
// @symbol uncompress 0x2cb5b0
// @symbol deflateInit2_ 0x2cb640
// @symbol deflateReset 0x2cb850
// @symbol putShortMSB 0x2cb8c0
// @symbol flush_pending 0x2cb8f0
// @symbol deflate 0x2cb960
// @symbol deflateEnd 0x2cbbf0
// @symbol read_buf 0x2cbc90
// @symbol lm_init 0x2cbd00
// @symbol longest_match 0x2cbd90
// @symbol fill_window 0x2cbf00
// @symbol deflate_stored 0x2cc020
// @symbol deflate_fast 0x2cc170
// @symbol deflate_slow 0x2cc470
// @symbol inflateReset 0x2cc850
// @symbol inflateEnd 0x2cc890
// @symbol inflateInit2_ 0x2cc8d0
// @symbol inflate 0x2cc9d0
// @symbol _tr_init 0x2ccdc0
// @symbol init_block 0x2cce20
// @symbol pqdownheap 0x2cce90
// @symbol gen_bitlen 0x2ccf60
// @symbol gen_codes 0x2cd1a0
// @symbol build_tree 0x2cd220
// @symbol scan_tree 0x2cd410
// @symbol send_tree 0x2cd4f0
// @symbol build_bl_tree 0x2cda00
// @symbol send_all_trees 0x2cda70
// @symbol _tr_stored_block 0x2cdce0
// @symbol _tr_align 0x2cdd80
// @symbol _tr_flush_block 0x2cdf70
// @symbol compress_block 0x2ce140
// @symbol set_data_type 0x2ce570
// @symbol bi_flush 0x2ce600
// @symbol bi_windup 0x2ce680
// @symbol copy_block 0x2ce6f0
// @symbol zcalloc 0x2ce780
// @symbol zcfree 0x2ce7a0
// @symbol adler32 0x2ce7b0
// @symbol inflate_blocks_reset 0x2ce8e0
// @symbol inflate_blocks_new 0x2ce950
// @symbol inflate_blocks 0x2ce9e0
// @symbol inflate_blocks_free 0x2cf480
// @symbol huft_build 0x2cf4f0
// @symbol inflate_trees_bits 0x2cf9e0
// @symbol inflate_trees_dynamic 0x2cfa80
// @symbol inflate_flush 0x2cfbf0
// @symbol inflate_codes_new 0x2cfd30
// @symbol inflate_codes 0x2cfd70
// @symbol inflate_fast 0x2d0460
extern "C" {
// the header declares the original two with fewer parameters
#define compress2 zlib_compress2
#define uncompress zlib_uncompress
#include "orig/zlib.h"
#undef compress2
#undef uncompress

// D3DX's versions of zlib's two one-call entries: the caller also gives the allocator
int compress2(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, int level,
	alloc_func allocate, free_func release, voidpf opaque)
{
	z_stream stream;
	int result;

	stream.next_in = (Bytef *)source;
	stream.avail_in = (uInt)source_length;
	stream.next_out = target;
	stream.avail_out = (uInt)*target_length;
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = opaque;
	result = deflateInit(&stream, level);
	if (result != Z_OK)
		return result;
	result = deflate(&stream, Z_FINISH);
	if (result != Z_STREAM_END)
	{
		deflateEnd(&stream);
		return result == Z_OK ? Z_BUF_ERROR : result;
	}
	*target_length = stream.total_out;
	result = deflateEnd(&stream);
	return result;
}

int uncompress(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length,
	alloc_func allocate, free_func release, voidpf opaque)
{
	z_stream stream;
	int result;

	stream.next_in = (Bytef *)source;
	stream.avail_in = (uInt)source_length;
	stream.next_out = target;
	stream.avail_out = (uInt)*target_length;
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = opaque;
	result = inflateInit(&stream);
	if (result != Z_OK)
		return result;
	result = inflate(&stream, Z_FINISH);
	if (result != Z_STREAM_END)
	{
		inflateEnd(&stream);
		return result == Z_OK ? Z_BUF_ERROR : result;
	}
	*target_length = stream.total_out;
	result = inflateEnd(&stream);
	return result;
}
}

extern Bytef *source_a, *target_a;
extern uLongf length_a;
extern uLong source_length_a;
extern int level_a, result_a;
extern alloc_func allocate_a;
extern free_func release_a;
extern voidpf opaque_a;
// stand-ins for the game's callers
void call_compress() { result_a = compress2(target_a, &length_a, source_a, source_length_a, level_a, allocate_a, release_a, opaque_a); }
void call_uncompress() { result_a = uncompress(target_a, &length_a, source_a, source_length_a, allocate_a, release_a, opaque_a); }
