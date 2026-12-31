//== in front
// Copies a block of 8x8 pixels. The pitches are the bytes from row to row.
static inline void copy_rows(unsigned char *to, unsigned int to_pitch, const unsigned char *from, unsigned int from_pitch)
{
	int row;

	for (row = 0; row < 8; row++, to += to_pitch, from += from_pitch)
		__builtin_memcpy(to, from, 8);
}
//== copy_block
	int row;

	// the two can overlap, so the order counts: two rows are read, then written
	for (row = 0; row < 8; row += 2, to += pitch * 2, from += pitch * 2)
	{
		u32 four[4];

		__builtin_memcpy(four, from, 8);
		__builtin_memcpy(four + 2, from + pitch, 8);
		__builtin_memcpy(to, four, 8);
		__builtin_memcpy(to + pitch, four + 2, 8);
	}
//== #define PUT_BLOCK
#define PUT_BLOCK(to, from, pitch) copy_rows(to, pitch, from, 8)
//== #define PUT_PIXELS
#define PUT_PIXELS(to, pitch) copy_rows(to, pitch, pixels, 8)
//== #define GET_PIXELS
#define GET_PIXELS(from, pitch) copy_rows(pixels, 8, from, pitch)
