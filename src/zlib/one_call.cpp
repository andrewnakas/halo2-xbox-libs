// Packs and unpacks a piece of memory in one call, with zlib. Begin with compress2 and uncompress; the functions of the game at 1995a0
// and 199740 call them. zlib has two functions with the same names that do the same (orig/compress.c, orig/uncompr.c; not linked here),
// but these take three parameters more: with them the caller says where zlib gets its working memory. All the work is done by the other
// sources in orig/, zlib 1.1.4 by Jean-loup Gailly and Mark Adler, unchanged (license in orig/README; the executable holds this version
// number as a text). The list below says where each of their functions is in the executable and what it does.
//
// The words of that list: the packed data consists of blocks in the deflate format (RFC 1951), with a header of two bytes in front and a checksum
// after them (RFC 1950). A match is a string of bytes that has been in the data before; only its length and its distance are written. It may
// begin so near that it overlaps itself: a distance of 1 repeats one byte.
// The window is the memory with the last 32 KB of the data, where matches are looked for. Matches and single bytes are written in Huffman
// codes, where frequent values take few bits. A tree says which code each value has; to unpack it becomes a look-up table. A block with
// its own codes has three trees: one for single bytes and the lengths of matches, one for the distances, and one that packs the code
// lengths of these two. A block with the fixed codes of the format comes without trees, because both sides know these codes.
//
// Game and zlib were built in one link with link-time code generation, so even the functions that the game calls take arguments in
// registers (@nopin). /d2inlT40 is an undocumented option: it limits which functions the linker puts in place of their calls. Without it
// seven functions here contain others that the executable calls. All values from 30 to 40 give the same code.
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
// ---- deflate.c
// @symbol deflateInit2_ 0x2cb640         begins packing: checks the settings, allocates the state and its buffers
// @symbol deflateReset 0x2cb850          sets the state back to the beginning of a stream
// @symbol putShortMSB 0x2cb8c0           writes 16 bits, the high byte first
// @symbol flush_pending 0x2cb8f0         copies finished bytes to the caller, as many as there is room for
// @symbol deflate 0x2cb960               packs until the input or the room for the result ends
// @symbol deflateEnd 0x2cbbf0            frees the packing state and buffers if it recognizes the state
// @symbol read_buf 0x2cbc90              copies input for every stream. Only streams with a zlib header update the checksum.
// @symbol lm_init 0x2cbd00               empties the hash table and sets how long to search at this level
// @symbol longest_match 0x2cbd90         looks for the longest match, within the limits of the level
// @symbol fill_window 0x2cbf00           moves the window on and fills it with input
// @symbol deflate_stored 0x2cc020        level 0: writes the data as they are
// @symbol deflate_fast 0x2cc170          levels 1 to 3: takes the longest match that it finds at a place, without a look one byte further on
// @symbol deflate_slow 0x2cc470          levels 4 to 9: looks one byte ahead for a better match if the current one is short
// ---- inflate.c
// @symbol inflateReset 0x2cc850          sets the state back to the beginning of a stream
// @symbol inflateEnd 0x2cc890            frees all memory of the unpacking
// @symbol inflateInit2_ 0x2cc8d0         begins unpacking: allocates the state and the window
// @symbol inflate 0x2cc9d0               unpacks until the data or the room for the result ends
// ---- trees.c
// @symbol _tr_init 0x2ccdc0              prepares the three trees of a block and begins the first block
// @symbol init_block 0x2cce20            begins a block: sets the counts of all values back
// @symbol pqdownheap 0x2cce90            moves a node down in the heap that finds the rarest values
// @symbol gen_bitlen 0x2ccf60            decides how many bits each value of a tree gets
// @symbol gen_codes 0x2cd1a0             makes the codes from the numbers of bits
// @symbol build_tree 0x2cd220            makes a Huffman tree from the counts of its values
// @symbol scan_tree 0x2cd410             counts the symbols for code lengths and runs of repeated lengths
// @symbol send_tree 0x2cd4f0             writes the code lengths of a tree, packed
// @symbol build_bl_tree 0x2cda00         makes the tree that packs the code lengths of the other two
// @symbol send_all_trees 0x2cda70        writes the three trees in front of their block
// @symbol _tr_stored_block 0x2cdce0      writes a block as it is
// @symbol _tr_align 0x2cdd80             writes one or two empty blocks so a partial flush can be decoded
// @symbol _tr_flush_block 0x2cdf70       ends a block and writes it: as it is, with the fixed codes or with its own
// @symbol compress_block 0x2ce140        writes the matches and single bytes of a block in its codes
// @symbol set_data_type 0x2ce570         guesses from the counts whether the data are text
// @symbol bi_flush 0x2ce600              writes the whole bytes that wait in the bit buffer
// @symbol bi_windup 0x2ce680             writes all of the bit buffer, filled up to a whole byte
// @symbol copy_block 0x2ce6f0            copies bytes, optionally preceded by their length and its complement
// ---- zutil.c
// @symbol zcalloc 0x2ce780               allocates with calloc, if the caller has no function for it
// @symbol zcfree 0x2ce7a0                frees with free, if the caller has no function for it
// @symbol _z_errmsg 0x475dc0             the texts for the error numbers, from Z_NEED_DICT down
// ---- adler32.c
// @symbol adler32 0x2ce7b0               adds bytes to the checksum of the unpacked data
// ---- infblock.c
// @symbol inflate_blocks_reset 0x2ce8e0  frees what an unfinished block has allocated and empties the window
// @symbol inflate_blocks_new 0x2ce950    allocates the state of the blocks, room for the tables, and the window
// @symbol inflate_blocks 0x2ce9e0        unpacks block after block, up to the last one
// @symbol inflate_blocks_free 0x2cf480   frees what inflate_blocks_new has allocated
// ---- inftrees.c
// @symbol huft_build 0x2cf4f0            makes the look-up tables of a code from its numbers of bits
// @symbol inflate_trees_bits 0x2cf9e0    makes the table that unpacks the code lengths
// @symbol inflate_trees_dynamic 0x2cfa80 makes the two tables of a block that has its own codes
// ---- infutil.c
// @symbol inflate_flush 0x2cfbf0         copies finished bytes to the caller, as many as there is room for
// ---- infcodes.c
// @symbol inflate_codes_new 0x2cfd30     allocates the state for the matches and single bytes of a block
// @symbol inflate_codes 0x2cfd70         unpacks the matches and single bytes of a block
// ---- inffast.c
// @symbol inflate_fast 0x2d0460          decodes literals and matches while input and window space suffice
extern "C" {
// zlib.h declares zlib's own two under these names, with fewer parameters: here they get other names, which nothing uses
#define compress2 zlib_compress2
#define uncompress zlib_uncompress
#include "orig/zlib.h"
#undef compress2
#undef uncompress

// Sets the buffers and memory functions. Keep the input length and output capacity within UINT_MAX. Both become uInt even on a 64-bit host.
static __forceinline void stream_prepare(z_stream &stream, Bytef *target, uLong target_size, const Bytef *source, uLong source_length,
	alloc_func allocate, free_func release, voidpf opaque)
{
	stream.next_in = (Bytef *)source;       // zlib only reads there
	stream.avail_in = (uInt)source_length;
	stream.next_out = target;
	stream.avail_out = (uInt)target_size;
	stream.zalloc = allocate;
	stream.zfree = release;
	stream.opaque = opaque;
}

// Packs a buffer. *target_length gives the room at `target` in bytes. On success it holds the packed byte count and the call returns Z_OK.
// Level 0 stores the bytes in blocks. Level 9 allows the longest search for a match. Z_DEFAULT_COMPRESSION selects level 6.
// zlib calls allocate(opaque, count, size of one) and release(opaque, address). A null function selects calloc or free respectively.
// If `allocate` is null, `release` gets null for `opaque` too. Returns Z_BUF_ERROR for too little room and Z_MEM_ERROR if allocation fails.
// An invalid level, a null target or a null source with nonzero length gives Z_STREAM_ERROR. A null source is valid for empty input.
// On failure *target_length stays unchanged, but `target` may hold part of the result.
// As in the original, if a later allocation fails, earlier allocations usually remain. deflateEnd checks a status that has yet to be set
// and frees memory only if that status happens to have a value it recognizes.
// @retail 0x2cb510
int compress2(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length, int level,
	alloc_func allocate, free_func release, voidpf opaque)
{
	z_stream stream;
	int result;

	stream_prepare(stream, target, *target_length, source, source_length, allocate, release, opaque);
	// deflateInit2_ checks the format and level before allocating the window and the chains used to find matches.
	// Pending output shares storage with the distances and literals. deflateReset prepares the first block.
	result = deflateInit(&stream, level);
	if (result != Z_OK)
		return result;
	result = deflate(&stream, Z_FINISH);    // Z_FINISH: this is all of the input
	if (result != Z_STREAM_END)
	{
		deflateEnd(&stream);
		return result == Z_OK ? Z_BUF_ERROR : result;   // Z_OK: deflate would go on if it got more room
	}
	*target_length = stream.total_out;
	result = deflateEnd(&stream);
	return result;
}

// Unpacks what compress2 has packed. *target_length gives the room at `target` in bytes. On success it holds the unpacked byte count.
// The comments in orig/zlib.h and orig/uncompr.c call it the compressed size by mistake. source_length may include readable trailing bytes.
// The three memory arguments work as in compress2. Returns Z_OK on success, Z_BUF_ERROR if the room or the packed data ended too early,
// Z_DATA_ERROR for invalid data, Z_MEM_ERROR if allocation fails, or Z_STREAM_ERROR for a null source.
// Data from elsewhere may need a shared dictionary. That gives Z_NEED_DICT, a positive result, so test for Z_OK.
// On failure *target_length stays unchanged, but `target` may hold part of the result.
// @retail 0x2cb5b0
int uncompress(Bytef *target, uLongf *target_length, const Bytef *source, uLong source_length,
	alloc_func allocate, free_func release, voidpf opaque)
{
	z_stream stream;
	int result;

	stream_prepare(stream, target, *target_length, source, source_length, allocate, release, opaque);
	result = inflateInit(&stream);         // DEF_WBITS defaults to MAX_WBITS for unpacking too (15 here, a 32 KB window).
	if (result != Z_OK)
		return result;
	// In inflate, METHOD and FLAG check the header. The DICT states read a dictionary checksum if present.
	// BLOCKS calls inflate_blocks for the block sequence. Stored blocks copy bytes straight into the window.
	// Fixed blocks share tables. For dynamic blocks, BTREE builds the table that DTREE uses to read both sets of code lengths.
	// CODES reads literals and matches until the block ends. DRY flushes the window after the last block.
	// Back in inflate, the CHECK states compare the checksum of the unpacked bytes with the trailer.
	result = inflate(&stream, Z_FINISH);    // Z_FINISH: all of the result must fit into `target`
	if (result != Z_STREAM_END)
	{
		inflateEnd(&stream);
		return result == Z_OK ? Z_BUF_ERROR : result;   // with Z_FINISH inflate returns Z_BUF_ERROR itself, never Z_OK
	}
	*target_length = stream.total_out;
	result = inflateEnd(&stream);
	return result;
}
}
