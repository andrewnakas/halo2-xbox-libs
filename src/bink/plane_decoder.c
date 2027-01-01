// The decoder of a plane: puts the blocks of 8x8 pixels together from the lists (lists.c), the packed coefficients and
// differences (block_reader.c, transform.c), and the last picture. Begin with plane_decode, at the end: its large switch has a
// case for each type of a block, and in the case of an enlarged block a second switch for the type that is enlarged, with a
// function for each (put_doubled_runs and the others). What is in front of it are the pieces of these cases. Included by
// picture_decoder.c.
// @flags /O2
#include "lists.c"

// The types of a block. The numbers in the lists are these.
#define k_block_same              0          // as in the last picture
#define k_block_doubled           1          // 16x16 pixels: an enlarged block, of one of the types that are marked with *
#define k_block_moved             2          // from another place of the last picture
#define k_block_runs              3          // * runs of colors, along one of 16 ways through the block
#define k_block_moved_changed     4          // moved, and differences added to single pixels
#define k_block_transformed       5          // * packed by a cosine transform
#define k_block_one_color         6          // *
#define k_block_moved_transformed 7          // moved, and differences added that are packed by a cosine transform
#define k_block_two_colors        8          // * a pattern of two colors
#define k_block_raw               9          // * 64 colors, row by row

// How many bits it takes to write a number up to x, capped at 15. The table is unused here because x is
// never less than 511.
extern const u8 g_bit_counts[129];
#define BITS_OF(x) \
	((x) <= 128 ? g_bit_counts[x] : \
	(x) >= 2048 ? ((x) >= 8192 ? ((x) >= 16384 ? 15 : 14) : ((x) >= 4096 ? 13 : 12)) : \
	(x) >= 512 ? ((x) >= 1024 ? 11 : 10) : ((x) >= 256 ? 9 : 8))

// Prepares a list for a plane `width` pixels wide. The count width depends on `values` entries per block and k_list_extra.
// Only list_read_first_values uses `bits` and `sign_bit`. If `sign_bit` is set, it reads one fewer bit for the first value
// and a sign only if the value is nonzero. `data` holds two bytes for each first coefficient, one for any other value.
static __forceinline void start_list(s_list *list, u32 width, u32 values, u32 bits, u32 sign_bit, void *data)
{
	list->count_bits = BITS_OF(width / 8 * values + k_list_extra - 1);
	list->read = 0;
	list->end = 0;
	list->bits = bits;
	list->sign_bit = sign_bit;
	list->data = (u8 *)data;
}

#define READ_TABLE(list) symbols_read(&stream, &(list).table, &(list).table_bits, (list).symbols)

// The 16 ways on which runs fill the pixels of a block: the numbers of the pixels in the order of the way. Pixel n is in column
// n % 8 and in row n / 8.
extern const u8 g_pixel_orders[16][64];

// For blocks with two colors: for four bits of a pattern a mask with ffh for each pixel that has the second color, and one for
// the first. The wide ones are for two bits; there each pixel is two bytes.
extern const u32 g_second_color_masks[16];
extern const u32 g_first_color_masks[16];
extern const u32 g_second_color_masks_wide[4];
extern const u32 g_first_color_masks_wide[4];

// Copies a block of 8x8 pixels from one picture to another. `pitch` is the number of bytes from row to row, in both.
static __forceinline void copy_block(u8 *to, const u8 *from, u32 pitch)
{
	__asm
	{
		push esi
		push edi
		push ebp
		push ebx
		mov esi, [from]
		mov edi, [to]
		mov ebp, [pitch]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		lea esi, [esi + ebp * 2]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		lea edi, [edi + ebp * 2]
		mov eax, [esi]
		mov ebx, [esi + 4]
		mov ecx, [esi + ebp]
		mov edx, [esi + ebp + 4]
		mov [edi], eax
		mov [edi + 4], ebx
		mov [edi + ebp], ecx
		mov [edi + ebp + 4], edx
		pop ebx
		pop ebp
		pop edi
		pop esi
	}
}

// Copies 64 colors that are one after the other to a block of a picture.
#define PUT_BLOCK(to, from, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebp \
	__asm push ebx \
	__asm mov esi, [from] \
	__asm mov edi, [to] \
	__asm mov ebp, [pitch] \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + 8] \
	__asm mov edx, [esi + 12] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 16] \
	__asm mov ebx, [esi + 20] \
	__asm mov ecx, [esi + 24] \
	__asm mov edx, [esi + 28] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 32] \
	__asm mov ebx, [esi + 36] \
	__asm mov ecx, [esi + 40] \
	__asm mov edx, [esi + 44] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm lea edi, [edi + ebp * 2] \
	__asm mov eax, [esi + 48] \
	__asm mov ebx, [esi + 52] \
	__asm mov ecx, [esi + 56] \
	__asm mov edx, [esi + 60] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + ebp], ecx \
	__asm mov [edi + ebp + 4], edx \
	__asm pop ebx \
	__asm pop ebp \
	__asm pop edi \
	__asm pop esi

// Copies the 64 colors in the local array `pixels` to a block of a picture; `pitch` is the number of bytes from row to row there.
#define PUT_PIXELS(to, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebx \
	__asm mov edi, [to] \
	__asm mov esi, [pitch] \
	__asm mov eax, dword ptr pixels[0] \
	__asm mov ebx, dword ptr pixels[4] \
	__asm mov ecx, dword ptr pixels[8] \
	__asm mov edx, dword ptr pixels[12] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[16] \
	__asm mov ebx, dword ptr pixels[20] \
	__asm mov ecx, dword ptr pixels[24] \
	__asm mov edx, dword ptr pixels[28] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[32] \
	__asm mov ebx, dword ptr pixels[36] \
	__asm mov ecx, dword ptr pixels[40] \
	__asm mov edx, dword ptr pixels[44] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm lea edi, [edi + esi * 2] \
	__asm mov eax, dword ptr pixels[48] \
	__asm mov ebx, dword ptr pixels[52] \
	__asm mov ecx, dword ptr pixels[56] \
	__asm mov edx, dword ptr pixels[60] \
	__asm mov [edi], eax \
	__asm mov [edi + 4], ebx \
	__asm mov [edi + esi], ecx \
	__asm mov [edi + esi + 4], edx \
	__asm pop ebx \
	__asm pop edi \
	__asm pop esi

// Copies a block of a picture to the local array `pixels`.
#define GET_PIXELS(from, pitch) \
	__asm push esi \
	__asm push edi \
	__asm push ebx \
	__asm mov esi, [from] \
	__asm mov edi, [pitch] \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[0], eax \
	__asm mov dword ptr pixels[4], ebx \
	__asm mov dword ptr pixels[8], ecx \
	__asm mov dword ptr pixels[12], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[16], eax \
	__asm mov dword ptr pixels[20], ebx \
	__asm mov dword ptr pixels[24], ecx \
	__asm mov dword ptr pixels[28], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm lea esi, [esi + edi * 2] \
	__asm mov dword ptr pixels[32], eax \
	__asm mov dword ptr pixels[36], ebx \
	__asm mov dword ptr pixels[40], ecx \
	__asm mov dword ptr pixels[44], edx \
	__asm mov eax, [esi] \
	__asm mov ebx, [esi + 4] \
	__asm mov ecx, [esi + edi] \
	__asm mov edx, [esi + edi + 4] \
	__asm mov dword ptr pixels[48], eax \
	__asm mov dword ptr pixels[52], ebx \
	__asm mov dword ptr pixels[56], ecx \
	__asm mov dword ptr pixels[60], edx \
	__asm pop ebx \
	__asm pop edi \
	__asm pop esi

// Makes four pixels out of two, each twice.
#define PIXELS_TWICE(word) (((((word) & ~0xff) << 8 | (word)) << 8) | ((word) & 0xff))

// Does the same for two pixels that are read one by one.
#define GET_TWICE(value, in, at) \
	second_byte = (in)[(at) + 1]; \
	value = (in)[at]; \
	value = (((((second_byte << 8) | second_byte) << 8) | value) << 8) | value

// For enlarged blocks: writes two pixels, each as a square of four, to `line` and `line_2`; n = 0 to 3 is their place in the row.
// The two pixels are given together, or are read one by one from `in`, or are two bits of a pattern of two colors.
#define PUT_IN_BOTH_LINES(n) \
	((u32 *)line)[n] = value; \
	((u32 *)line_2)[n] = value

#define PUT_SQUARES(n, two_pixels) \
	value = two_pixels; \
	value = PIXELS_TWICE(value); \
	PUT_IN_BOTH_LINES(n)

#define PUT_SQUARES_BY_BYTES(n, in) \
	GET_TWICE(value, in, (n) * 2); \
	PUT_IN_BOTH_LINES(n)

#define PUT_PATTERN_SQUARES(n, two_bits) \
	value = (g_second_color_masks_wide[two_bits] & second) | (g_first_color_masks_wide[two_bits] & first); \
	PUT_IN_BOTH_LINES(n)

// Makes four pixels out of one.
#define REPEAT_PIXEL(value) \
	value |= value << 8; \
	value |= value << 16

// Write 8 or 16 pixels of one color.
#define FILL_8(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value

#define FILL_16(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value; \
	((u32 *)(to))[2] = value; \
	((u32 *)(to))[3] = value

// Writes a line of a block with two colors, and sets `next` to the line below.
#define PATTERN_8(line, next) \
	bits = *patterns.read++; \
	next = line + pitch; \
	((u32 *)(line))[0] = (g_second_color_masks[bits & 15] & second) | (g_first_color_masks[bits & 15] & first); \
	((u32 *)(line))[1] = (g_second_color_masks[bits >> 4] & second) | (g_first_color_masks[bits >> 4] & first)

// Fills the local array `pixels` along `order`, run by run. A bit says whether a run has one color, or a color of its own for each
// pixel. If one pixel is left at the end, only its color follows.
#define READ_RUNS(colors, runs) \
	{ \
		s32 i; \
 \
		i = 0; \
		do \
		{ \
			BITS_GET_1(value); \
			if (value) \
			{ \
				u8 color = *(colors).read++; \
				for (count = *(runs).read++ + 1; count != 0; count--) \
					pixels[order[i++]] = color; \
			} \
			else \
			{ \
				for (count = *(runs).read++ + 1; count != 0; count--) \
					pixels[order[i++]] = *(colors).read++; \
			} \
		} while (i < 63); \
		if (i == 63) \
			pixels[order[63]] = *(colors).read++; \
	}

// Reads the coefficients of a block from the list with the first ones and from the stream, and then its step size into `value`.
#define READ_COEFFICIENTS(list) \
	block[0] = *(s16 *)(list).read; \
	(list).read += 2; \
	block_read_coefficients(block, &stream); \
	BITS_GET_FROM(stream, value, u32, 4, 15)

// Finds where a moved block is in the last picture: the two lists have the distance in pixels.
#define MOVED(from) ((from) + (s32)(*(s8 *)motion_y.read++ * pitch) + *(s8 *)motion_x.read++)

// Writes a row of eight pixels, two at each place of `in`, each pixel as four.
#define PUT_DOUBLED_ROW(in) \
	PUT_SQUARES(0, (in)[0]); \
	PUT_SQUARES(1, (in)[1]); \
	PUT_SQUARES(2, (in)[2]); \
	PUT_SQUARES(3, (in)[3])

// The enlarged blocks: each of these four functions decodes one of 8x8 pixels and writes it to `to` as 16x16.

// Decodes a block of the type k_block_runs: fills `pixels`, which has room for 64, along the way that the stream names, then writes it.
static __forceinline void put_doubled_runs(u8 *to, u32 pitch, s_list *colors, s_list *runs, s_bits *stream, u8 *pixels)
{
	u8 *line, *line_2;
	const u16 *in;
	const u8 *order;
	u32 value;
	s32 j, count;
	BITS_LOCALS;

	BITS_LOAD(stream);
	BITS_GET(value, u32, 4, 15);
	order = g_pixel_orders[value];
	READ_RUNS(*colors, *runs);
	line = to;
	line_2 = to + pitch;
	in = (const u16 *)pixels;
	for (j = 0; j < 8; j++)
	{
		PUT_DOUBLED_ROW(in);
		in += 4;
		line = line_2 + pitch;
		line_2 = line + pitch;
	}
	BITS_STORE(stream);
}

// Decodes a block of one color.
static __forceinline void put_doubled_one_color(u8 *to, u32 pitch, s_list *colors)
{
	u8 *line, *line_2;
	u32 value;
	s32 j;

	value = *colors->read++;
	REPEAT_PIXEL(value);
	line = to;
	for (j = 0; j < 8; j++)
	{
		line_2 = line + pitch;
		FILL_16(line, value);
		line = line_2 + pitch;
		FILL_16(line_2, value);
	}
}

// Decodes a block of two colors: two bits of the pattern choose the colors of two squares.
static __forceinline void put_doubled_two_colors(u8 *to, u32 pitch, s_list *colors, s_list *patterns)
{
	u8 *line, *line_2;
	u32 first, second, bits, value;
	s32 j;

	first = *colors->read++;
	second = *colors->read++;
	first |= first << 8;
	second |= second << 8;
	first |= first << 16;
	second |= second << 16;
	line = to;
	line_2 = line + pitch;
	for (j = 0; j < 8; j++)
	{
		bits = *patterns->read++;
		PUT_PATTERN_SQUARES(0, bits & 3);
		PUT_PATTERN_SQUARES(1, (bits >> 2) & 3);
		PUT_PATTERN_SQUARES(2, (bits >> 4) & 3);
		PUT_PATTERN_SQUARES(3, bits >> 6);
		line = line_2 + pitch;
		line_2 = line + pitch;
	}
}

// Decodes a block of the type k_block_raw, which has a color for each pixel.
static __forceinline void put_doubled_raw(u8 *to, u32 pitch, s_list *colors)
{
	u8 *line = to;
	u8 *line_2 = to + pitch;
	u32 value, second_byte;
	s32 j;

	// if the colors are not at a multiple of 4 they are read one by one
	if (ADDRESS_BITS(colors->read, 3))
	{
		for (j = 0; j < 8; j++)
		{
			PUT_SQUARES_BY_BYTES(0, colors->read);
			PUT_SQUARES_BY_BYTES(1, colors->read);
			PUT_SQUARES_BY_BYTES(2, colors->read);
			PUT_SQUARES_BY_BYTES(3, colors->read);
			colors->read += 8;
			line += pitch * 2;
			line_2 += pitch * 2;
		}
	}
	else
	{
		for (j = 0; j < 8; j++)
		{
			PUT_DOUBLED_ROW((u16 *)colors->read);
			colors->read += 8;
			line += pitch * 2;
			line_2 += pitch * 2;
		}
	}
}

// Decodes one plane into the new picture using the corresponding plane
// of the previous picture for reference. Returns the end of the packed
// plane data. The change mask has one entry per 16 by 16 picture
// region. An entry covers four brightness or alpha blocks or one
// color block. The unchanged count includes a k_block_same block
// only if its mask entry is still clear when the decoder reaches it.
// @retail 0x3e6ae0
static const u8 *plane_decode(u8 *to_start, const u8 *from_start, u8 *mask_start, u32 width, u32 height, u32 pitch, u32 step,
	void *const *lists, const u8 *data, u32 flags, u32 *unchanged_out)
{
	s_color_tables color_tables;
	s16 block[64];
	s_list first_differences, first_values, doubled_types, types, motion_x, motion_y, runs, patterns, colors;
	u8 pixels[64];
	s_bits stream;
	read_colors read_color_row;
	u32 row_end, mask_pitch, y, pixels_left, unchanged, value;
	u32 column;          // in units of 8 pixels of the picture: two for each place of the mask
	s32 j, count;
	const u8 *moved, *old_block;
	u8 *to, *mask;

	// where everything begins
	row_end = pitch * 8 - width;          // from the end of a row of blocks to the start of the next one
	to = to_start;
	mask = mask_start;
	old_block = from_start;
	column = 0;
	mask_pitch = pitch / (16 / step);
	BITS_START(stream, data);
	unchanged = 0;
	read_color_row = list_read_signed_colors;
	if (!(flags & k_movie_old))
		read_color_row = list_read_colors;
	// the nine lists, and the code tables of seven of them
	start_list(&types, width, 1, 4, 0, lists[_list_types]);
	start_list(&doubled_types, width / 2, 1, 4, 0, lists[_list_doubled_types]);
	start_list(&colors, width, 64, 8, 0, lists[_list_colors]);
	start_list(&patterns, width, 8, 8, 0, lists[_list_patterns]);
	start_list(&motion_x, width, 1, 5, 1 << 4, lists[_list_motion_x]);
	start_list(&motion_y, width, 1, 5, 1 << 4, lists[_list_motion_y]);
	start_list(&first_values, width, 1, 11, 0, lists[_list_first_values]);
	start_list(&first_differences, width, 1, 11, 1 << 10, lists[_list_first_differences]);
	start_list(&runs, width, k_most_runs, 4, 0, lists[_list_runs]);
	READ_TABLE(types);
	READ_TABLE(doubled_types);
	list_read_color_symbols(&colors, &stream, &color_tables);
	READ_TABLE(patterns);
	READ_TABLE(motion_x);
	READ_TABLE(motion_y);
	READ_TABLE(runs);
	// for each row of blocks: more values for the lists that are used up, then the blocks one by one
	for (y = 0; y < height; y += 8)
	{
		list_read_types(&types, &stream);
		list_read_types(&doubled_types, &stream);
		read_color_row(&colors, &stream, &color_tables);
		list_read_patterns(&patterns, &stream);
		list_read_motion(&motion_x, &stream);
		list_read_motion(&motion_y, &stream);
		list_read_first_values(&first_values, &stream);
		list_read_first_values(&first_differences, &stream);
		list_read_runs(&runs, &stream);
		for (pixels_left = width; pixels_left != 0; pixels_left -= 8)
		{
			// The type tells how to reconstruct this block and which lists to draw from.
			switch (*types.read++)
			{
			case k_block_same:
				moved = old_block;
				copy_block(to, moved, pitch);
				if (mask[column >> 1] == 0)
					unchanged++;
				break;
			case k_block_doubled:
				// It covers two blocks in this row and two in the next. All of it is written in the first row; in the second
				// one, where the list has this type once more, it is only passed over. Either way both of its blocks in this
				// row are marked, and the first is passed over here, the second after the switch like any other block
				if (!(y & 8))
				{
					// The second type tells how to make the pixels that will be doubled.
					switch (*doubled_types.read++)
					{
					case k_block_runs:
						put_doubled_runs(to, pitch, &colors, &runs, &stream, pixels);
						break;
					case k_block_transformed:
						// `value` is the step size
						READ_COEFFICIENTS(first_values);
						block_transform_doubled(to, pitch, block, value);
						break;
					case k_block_one_color:
						put_doubled_one_color(to, pitch, &colors);
						break;
					case k_block_two_colors:
						put_doubled_two_colors(to, pitch, &colors, &patterns);
						break;
					case k_block_raw:
						put_doubled_raw(to, pitch, &colors);
						break;
					}
				}
				to += 8;
				old_block += 8;
				pixels_left -= 8;
				mask[column >> 1] = 1;
				column += step;
				mask[column >> 1] = 1;
				break;
			case k_block_moved:
				mask[column >> 1] = 1;
				moved = MOVED(old_block);
				copy_block(to, moved, pitch);
				break;
			case k_block_runs:
			{
				const u8 *order;
				BITS_LOCALS;

				// Read the path through the block before filling it with runs of color.
				BITS_LOAD(&stream);
				BITS_GET(value, u32, 4, 15);
				order = g_pixel_orders[value];
				mask[column >> 1] = 1;
				READ_RUNS(colors, runs);
				PUT_PIXELS(to, pitch);
				BITS_STORE(&stream);
				break;
			}
			case k_block_moved_changed:
				// at most `value` + 1 changes, numbered from zero in block_read_differences
				mask[column >> 1] = 1;
				moved = MOVED(old_block);
				GET_PIXELS(moved, pitch);
				BITS_GET_FROM(stream, value, u32, 7, 127);
				block_add_differences(to, pitch, &stream, value, pixels);
				break;
			case k_block_transformed:
				mask[column >> 1] = 1;
				READ_COEFFICIENTS(first_values);
				block_transform(to, pitch, block, value);
				break;
			case k_block_one_color:
			{
				u8 *line, *line_2;

				value = *colors.read++;
				mask[column >> 1] = 1;
				REPEAT_PIXEL(value);
				line = to;
				line_2 = line + pitch;
				FILL_8(line, value);
				line = line_2 + pitch;
				FILL_8(line_2, value);
				line_2 = line + pitch;
				FILL_8(line, value);
				line = line_2 + pitch;
				FILL_8(line_2, value);
				line_2 = line + pitch;
				FILL_8(line, value);
				line = line_2 + pitch;
				FILL_8(line_2, value);
				line_2 = line + pitch;
				FILL_8(line, value);
				line = line_2 + pitch;
				FILL_8(line_2, value);
				break;
			}
			case k_block_moved_transformed:
				mask[column >> 1] = 1;
				// Start from the displaced block in the old picture and add the decoded differences.
				moved = MOVED(old_block);
				GET_PIXELS(moved, pitch);
				READ_COEFFICIENTS(first_differences);
				block_transform_add(to, pitch, block, value, pixels);
				break;
			case k_block_two_colors:
			{
				u32 first, second, bits;
				u8 *line, *line_2;

				first = *colors.read++;
				second = *colors.read++;
				mask[column >> 1] = 1;
				REPEAT_PIXEL(first);
				REPEAT_PIXEL(second);
				line = to;
				// Each pattern selects between the two colors for one row. Fill rows in pairs.
				for (j = 0; j < 4; j++)
				{
					PATTERN_8(line, line_2);
					PATTERN_8(line_2, line);
				}
				break;
			}
			case k_block_raw:
				mask[column >> 1] = 1;
				PUT_BLOCK(to, colors.read, pitch);
				colors.read += 64;
				break;
			}
			// Advance both pictures together so a later motion offset starts at the matching block.
			column += step;
			to += 8;
			old_block += 8;
		}
		// a row of the mask is 16 pixels high: two rows of blocks of the brightness, one of the colors
		if (step == 1)
		{
			if (y & 8)
				mask += mask_pitch;
		}
		else
			mask += mask_pitch;
		column = 0;
		to += row_end;
		old_block += row_end;
	}
	*unchanged_out = unchanged;
	return (const u8 *)stream.from;
}
