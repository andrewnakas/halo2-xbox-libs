// The decoder of a plane: puts the blocks of 8x8 pixels together from the lists (lists.c), the packed coefficients and
// differences (block_reader.c), and the last picture. Included by picture_decoder.c.
// @flags /O2
#include "lists.c"

// The types of a block. The numbers in the lists are these.
#define k_block_same              0          // as in the last picture
#define k_block_doubled           1          // 16x16 pixels: an enlarged block of one of the types 3, 5, 6, 8, 9
#define k_block_moved             2          // from another place of the last picture
#define k_block_runs              3          // runs of colors, along one of 16 orders
#define k_block_moved_changed     4          // moved, and differences added to a few pixels
#define k_block_transformed       5          // cosine transform
#define k_block_one_color         6
#define k_block_moved_transformed 7          // moved, and a transformed difference added
#define k_block_two_colors        8          // a pattern of two colors
#define k_block_raw               9          // 64 colors

// how many bits a number up to x takes; as in the original the table is never used, x is always larger
extern const u8 g_bit_counts[129];
#define BITS_OF(x) \
	((x) <= 128 ? g_bit_counts[x] : \
	(x) >= 2048 ? ((x) >= 8192 ? ((x) >= 16384 ? 15 : 14) : ((x) >= 4096 ? 13 : 12)) : \
	(x) >= 512 ? ((x) >= 1024 ? 11 : 10) : ((x) >= 256 ? 9 : 8))

// Prepares a list for a plane that is `width` pixels wide, with at most `values` values for each block.
static __forceinline void start_list(s_list *list, u32 width, u32 values, u32 bits, u32 has_sign, void *data)
{
	list->count_bits = BITS_OF(width / 8 * values + 511);
	list->read = 0;
	list->end = 0;
	list->bits = bits;
	list->has_sign = has_sign;
	list->data = (u8 *)data;
}

#define READ_TABLE(list) symbols_read(&stream, &(list).table, &(list).table_bits, (list).symbols)

extern const u8 g_pixel_orders[16][64];          // orders in which the pixels of a block are filled by runs
extern const u32 g_second_color_masks[16];       // for four pixels of a pattern: where the second color stands
extern const u32 g_first_color_masks[16];        // and the first
extern const u32 g_second_color_masks_wide[4];   // the same for two pixels of double width
extern const u32 g_first_color_masks_wide[4];

// Copies a block from one picture to another.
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

// 64 colors in a row become a block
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

// the same with the local array `pixels`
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

// a block of a picture becomes the local array `pixels`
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

// two bytes become four, each twice
#define TWICE(word) (((((word) & ~0xff) << 8 | (word)) << 8) | ((word) & 0xff))

// the same with bytes that do not stand at an even address
#define GET_TWICE(value, in, at) \
	second_byte = (in)[(at) + 1]; \
	value = (in)[at]; \
	value = (((((second_byte << 8) | second_byte) << 8) | value) << 8) | value

// one byte becomes four
#define FOUR_TIMES(value) \
	value |= value << 8; \
	value |= value << 16

// 8 or 16 pixels of one color
#define FILL_8(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value

#define FILL_16(to, value) \
	((u32 *)(to))[0] = value; \
	((u32 *)(to))[1] = value; \
	((u32 *)(to))[2] = value; \
	((u32 *)(to))[3] = value

// a line of a two-colored block; `next` is set to the line below
#define PATTERN_8(line, next) \
	bits = *patterns.read++; \
	next = line + pitch; \
	((u32 *)(line))[0] = (g_second_color_masks[bits & 15] & second) | (g_first_color_masks[bits & 15] & first); \
	((u32 *)(line))[1] = (g_second_color_masks[bits >> 4] & second) | (g_first_color_masks[bits >> 4] & first)

// fills the local array `pixels` along one of the orders: runs of one color, or that many different ones
#define READ_RUNS \
	{ \
		s32 i; \
 \
		i = 0; \
		do \
		{ \
			BITS_GET_1(value); \
			if (value) \
			{ \
				u8 color = *colors.read++; \
				for (count = *runs.read++ + 1; count != 0; count--) \
					pixels[order[i++]] = color; \
			} \
			else \
			{ \
				for (count = *runs.read++ + 1; count != 0; count--) \
					pixels[order[i++]] = *colors.read++; \
			} \
		} while (i < 63); \
		if (i == 63) \
			pixels[order[63]] = *colors.read++; \
	}

// where a moved block stands in the last picture
#define MOVED(from) ((from) + *(s8 *)motion_y.read++ * pitch + *(s8 *)motion_x.read++)

// Decodes one plane, block by block: `to` is the new picture, `from` the last one. Sets the mask for each block that changes.
// `step` is 1 for the brightness and the transparency, 2 for a color plane. `unchanged_out` gets the number of blocks of 8x8
// that did not change and whose place in the mask was not marked before. Returns the end of the plane's data. As in the
// original nothing checks the data: runs, motion and lists can lead out of their memory.
// @retail 0x3e6ae0
static const u8 *plane_decode(u8 *to_start, const u8 *from_start, u8 *mask_start, u32 width, u32 height, u32 pitch, u32 step,
	void *const *lists, const u8 *data, u32 flags, u32 *unchanged_out)
{
	s_color_tables color_tables;
	s16 block[64];
	s_list difference_values, first_values, sub_types, types, motion_x, motion_y, runs, patterns, colors;
	u8 pixels[64];
	s_bits stream;
	read_colors read_color_row;
	u32 row_end, mask_pitch, x, y, left, unchanged, value;
	s32 j, count;
	const u8 *moved, *from;
	u8 *to, *mask;

	row_end = pitch * 8 - width;
	to = to_start;
	mask = mask_start;
	from = from_start;
	x = 0;
	mask_pitch = pitch / (16 / step);
	BITS_START(stream, data);
	unchanged = 0;
	read_color_row = list_read_signed_colors;
	if (!(flags & k_movie_old))
		read_color_row = list_read_colors;
	start_list(&types, width, 1, 4, 0, lists[0]);
	start_list(&sub_types, width / 2, 1, 4, 0, lists[1]);
	start_list(&colors, width, 64, 8, 0, lists[2]);
	start_list(&patterns, width, 8, 8, 0, lists[3]);
	start_list(&motion_x, width, 1, 5, 16, lists[4]);
	start_list(&motion_y, width, 1, 5, 16, lists[5]);
	start_list(&first_values, width, 1, 11, 0, lists[6]);
	start_list(&difference_values, width, 1, 11, 1024, lists[7]);
	start_list(&runs, width, 48, 4, 0, lists[8]);
	READ_TABLE(types);
	READ_TABLE(sub_types);
	list_read_color_symbols(&colors, &stream, &color_tables);
	READ_TABLE(patterns);
	READ_TABLE(motion_x);
	READ_TABLE(motion_y);
	READ_TABLE(runs);
	for (y = 0; y < height; y += 8)
	{
		list_read_types(&types, &stream);
		list_read_types(&sub_types, &stream);
		read_color_row(&colors, &stream, &color_tables);
		list_read_patterns(&patterns, &stream);
		list_read_motion(&motion_x, &stream);
		list_read_motion(&motion_y, &stream);
		list_read_first_values(&first_values, &stream);
		list_read_first_values(&difference_values, &stream);
		list_read_runs(&runs, &stream);
		for (left = width; left != 0; left -= 8)
		{
			switch (*types.read++)
			{
			case k_block_same:
				moved = from;
				copy_block(to, moved, pitch);
				if (mask[x >> 1] == 0)
					unchanged++;
				break;
			case k_block_doubled:
				// its two rows of blocks are written with the first one; the second one only passes over them
				if (!(y & 8))
				{
					switch (*sub_types.read++)
					{
					case k_block_runs:
					{
						u8 *line, *line_2;
						const u16 *in;
						const u8 *order;
						BITS_LOCALS;

						BITS_LOAD(&stream);
						BITS_GET(value, u32, 4, 15);
						order = g_pixel_orders[value];
						READ_RUNS;
						line = to;
						line_2 = to + pitch;
						in = (const u16 *)pixels;
						for (j = 0; j < 8; j++)
						{
							value = in[0];
							value = TWICE(value);
							*(u32 *)line = value;
							*(u32 *)line_2 = value;
							value = in[1];
							value = TWICE(value);
							*(u32 *)(line + 4) = value;
							*(u32 *)(line_2 + 4) = value;
							value = in[2];
							value = TWICE(value);
							*(u32 *)(line + 8) = value;
							*(u32 *)(line_2 + 8) = value;
							value = in[3];
							value = TWICE(value);
							*(u32 *)(line + 12) = value;
							*(u32 *)(line_2 + 12) = value;
							in += 4;
							line = line_2 + pitch;
							line_2 = line + pitch;
						}
						BITS_STORE(&stream);
						break;
					}
					case k_block_transformed:
						block[0] = *(s16 *)first_values.read;
						first_values.read += 2;
						block_read_coefficients(block, &stream);
						BITS_GET_FROM(stream, value, u32, 4, 15);
						block_transform_doubled(to, pitch, block, value);
						break;
					case k_block_one_color:
					{
						u8 *line, *line_2;

						value = *colors.read++;
						FOUR_TIMES(value);
						line = to;
						for (j = 0; j < 8; j++)
						{
							line_2 = line + pitch;
							FILL_16(line, value);
							line = line_2 + pitch;
							FILL_16(line_2, value);
						}
						break;
					}
					case k_block_two_colors:
					{
						u32 first, second, bits;
						u8 *line, *line_2;

						first = *colors.read++;
						second = *colors.read++;
						first |= first << 8;
						second |= second << 8;
						first |= first << 16;
						second |= second << 16;
						line = to;
						line_2 = line + pitch;
						for (j = 0; j < 8; j++)
						{
							bits = *patterns.read++;
							value = (g_second_color_masks_wide[bits & 3] & second) | (g_first_color_masks_wide[bits & 3] & first);
							((u32 *)line)[0] = value;
							((u32 *)line_2)[0] = value;
							value = (g_second_color_masks_wide[(bits >> 2) & 3] & second) | (g_first_color_masks_wide[(bits >> 2) & 3] & first);
							((u32 *)line)[1] = value;
							((u32 *)line_2)[1] = value;
							value = (g_second_color_masks_wide[(bits >> 4) & 3] & second) | (g_first_color_masks_wide[(bits >> 4) & 3] & first);
							((u32 *)line)[2] = value;
							((u32 *)line_2)[2] = value;
							value = (g_second_color_masks_wide[bits >> 6] & second) | (g_first_color_masks_wide[bits >> 6] & first);
							((u32 *)line)[3] = value;
							((u32 *)line_2)[3] = value;
							line = line_2 + pitch;
							line_2 = line + pitch;
						}
						break;
					}
					case k_block_raw:
					{
						u8 *line = to;
						u8 *line_2 = to + pitch;
						u32 second_byte;

						// colors that do not stand at a multiple of 4 are read byte by byte
						if ((u32)colors.read & 3)
						{
							for (j = 0; j < 8; j++)
							{
								GET_TWICE(value, colors.read, 0);
								((u32 *)line)[0] = value;
								((u32 *)line_2)[0] = value;
								GET_TWICE(value, colors.read, 2);
								((u32 *)line)[1] = value;
								((u32 *)line_2)[1] = value;
								GET_TWICE(value, colors.read, 4);
								((u32 *)line)[2] = value;
								((u32 *)line_2)[2] = value;
								GET_TWICE(value, colors.read, 6);
								((u32 *)line)[3] = value;
								((u32 *)line_2)[3] = value;
								colors.read += 8;
								line += pitch * 2;
								line_2 += pitch * 2;
							}
						}
						else
						{
							for (j = 0; j < 8; j++)
							{
								value = ((u16 *)colors.read)[0];
								value = TWICE(value);
								((u32 *)line)[0] = value;
								((u32 *)line_2)[0] = value;
								value = ((u16 *)colors.read)[1];
								value = TWICE(value);
								((u32 *)line)[1] = value;
								((u32 *)line_2)[1] = value;
								value = ((u16 *)colors.read)[2];
								value = TWICE(value);
								((u32 *)line)[2] = value;
								((u32 *)line_2)[2] = value;
								value = ((u16 *)colors.read)[3];
								value = TWICE(value);
								((u32 *)line)[3] = value;
								((u32 *)line_2)[3] = value;
								colors.read += 8;
								line += pitch * 2;
								line_2 += pitch * 2;
							}
						}
						break;
					}
					}
				}
				to += 8;
				from += 8;
				left -= 8;
				mask[x >> 1] = 1;
				x += step;
				mask[x >> 1] = 1;
				break;
			case k_block_moved:
				mask[x >> 1] = 1;
				moved = MOVED(from);
				copy_block(to, moved, pitch);
				break;
			case k_block_runs:
			{
				const u8 *order;
				BITS_LOCALS;

				BITS_LOAD(&stream);
				BITS_GET(value, u32, 4, 15);
				order = g_pixel_orders[value];
				mask[x >> 1] = 1;
				READ_RUNS;
				PUT_PIXELS(to, pitch);
				BITS_STORE(&stream);
				break;
			}
			case k_block_moved_changed:
				mask[x >> 1] = 1;
				moved = MOVED(from);
				GET_PIXELS(moved, pitch);
				BITS_GET_FROM(stream, value, u32, 7, 127);
				block_add_differences(to, pitch, &stream, value, pixels);
				break;
			case k_block_transformed:
				mask[x >> 1] = 1;
				block[0] = *(s16 *)first_values.read;
				first_values.read += 2;
				block_read_coefficients(block, &stream);
				BITS_GET_FROM(stream, value, u32, 4, 15);
				block_transform(to, pitch, block, value);
				break;
			case k_block_one_color:
			{
				u8 *line, *line_2;

				value = *colors.read++;
				mask[x >> 1] = 1;
				FOUR_TIMES(value);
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
				mask[x >> 1] = 1;
				moved = MOVED(from);
				GET_PIXELS(moved, pitch);
				block[0] = *(s16 *)difference_values.read;
				difference_values.read += 2;
				block_read_coefficients(block, &stream);
				BITS_GET_FROM(stream, value, u32, 4, 15);
				block_transform_add(to, pitch, block, value, pixels);
				break;
			case k_block_two_colors:
			{
				u32 first, second, bits;
				u8 *line, *line_2;

				first = *colors.read++;
				second = *colors.read++;
				mask[x >> 1] = 1;
				FOUR_TIMES(first);
				FOUR_TIMES(second);
				line = to;
				for (j = 0; j < 4; j++)
				{
					PATTERN_8(line, line_2);
					PATTERN_8(line_2, line);
				}
				break;
			}
			case k_block_raw:
				mask[x >> 1] = 1;
				PUT_BLOCK(to, colors.read, pitch);
				colors.read += 64;
				break;
			}
			x += step;
			to += 8;
			from += 8;
		}
		// a row of the mask is 16 pixels high: two rows of blocks of the brightness, one of the colors
		if (step == 1)
		{
			if (y & 8)
				mask += mask_pitch;
		}
		else
			mask += mask_pitch;
		x = 0;
		to += row_end;
		from += row_end;
	}
	*unchanged_out = unchanged;
	return (const u8 *)stream.from;
}

// Only for the compiler: calls the plane decoder when this file is compiled by itself. Without a call that it can see the
// compiler would drop the static function, or not give it arguments in registers.
const u8 *__stdcall stand_in_for_the_frame_decoder(const u8 *data, u8 *to, const u8 *from, u32 width, u32 height, u32 pitch, u8 *mask,
	void *const *lists, u32 flags, u32 *count)
{
	data = plane_decode(to, from, mask, width, height, pitch, 2, lists, data, flags, count);
	return plane_decode(to, from, mask, width, height, pitch, 1, lists, data, flags, count);
}
