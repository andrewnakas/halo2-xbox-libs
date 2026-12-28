// The copy of a picture to a surface: convert_picture copies a part of it, convert_blocks only the blocks that changed. Both
// take the converters for their pixel format from the caller (convert_rgb32.c and the others); convert_prepare chooses among
// them by the size, the colors and the processor. Two choices are made by measuring with the processor's time stamp counter:
// how the height is doubled (choose_height), and up to where the pixels in front of the MMX converters go (compare_starts).
// @flags /O2
#include "convert_tables.c"

void *__cdecl memcpy(void *, const void *, unsigned int);

typedef void (__stdcall *convert_fast)(u32 count);

static u32 g_row_buffer_size;              // bytes
static u8 *g_row_buffer;                   // room for two converted rows
static u8 *g_row_buffer_2;                 // the second one
static s32 g_red_blue_swapped;             // red and blue have changed places in the tables of color differences

// What convert_prepare has chosen. "Fast" are the MMX converters, for two rows of count * 4 pixels; "even" and "odd" say
// with which pixel of a pair the rows begin
static u32 g_fast_shift;                   // the fast converters do 1 << shift pixels at a time
static convert_fast g_fast_odd;
static convert_fast g_single_odd;          // for the functions that double the height: the converter that they use
static u32 g_fast_pixels;                  // 1 << g_fast_shift
static convert_fast g_trial_even;          // the way to double the height that is measured now
static convert_rows g_slow_rows;           // two rows, any number of pixels
static convert_fast g_single_even;
static convert_fast g_trial_odd;
static u32 g_start_ticks;                  // when the two rows were begun, then how long they took
static s32 g_height_measuring;             // the ways to double the height are being measured
static u32 *g_start_times;                 // what was measured for the start of the rows, see compare_starts
static convert_fast g_fast_even;
static u32 g_fast_mask;                    // g_fast_pixels - 1
static convert_row g_slow_row;             // one row, any number of pixels
static u32 *g_height_times;                // what was measured for the height, see compare_heights

// Notes the time stamp counter of the processor (its low half).
static __inline void start_time(u32 *time)
{
	__asm
	{
		mov ecx, [time]
		rdtsc
		mov [ecx], eax
	}
}

// Turns that note into how far the counter went since then.
static __inline void stop_time(u32 *time)
{
	__asm
	{
		rdtsc
		mov ecx, [time]
		mov edx, eax
		sub eax, [ecx]
		mov [ecx], eax
	}
}

// Makes sure that the row buffer has room for two rows of `size` bytes. As in the original nobody checks whether there was
// memory.
// @retail 0x3e9250
static void convert_need_rows(u32 size)
{
	size = (size + 31) & ~31;
	if (size * 2 > g_row_buffer_size)
	{
		if (g_row_buffer != 0)
		{
			movie_memory_free(g_row_buffer);
			g_row_buffer = 0;
		}
		g_row_buffer = (u8 *)movie_memory_allocate(size * 2);
		g_row_buffer_size = size * 2;
	}
	g_row_buffer_2 = g_row_buffer + size;
}

// Frees the row buffer.
// @retail 0x3e92a0
void __stdcall convert_free_rows(void)
{
	if (g_row_buffer != 0)
	{
		movie_memory_free(g_row_buffer);
		g_row_buffer = 0;
		g_row_buffer_size = 0;
	}
}

// doubles the height by converting everything twice
#define CONVERT_TWICE(convert) \
	u8 *to = TO; \
	u8 *to_2 = TO_2; \
	u8 *from = FROM; \
	u8 *from_2 = FROM_2; \
	u8 *alpha = ALPHA; \
	u8 *alpha_2 = ALPHA_2; \
	u8 *from_u = FROM_U; \
	u8 *from_v = FROM_V; \
	s32 size; \
\
	convert(count); \
	size = TO_2 - to_2; \
	TO = to + PITCH; \
	TO_2 = to_2 + PITCH; \
	FROM = from; \
	FROM_2 = from_2; \
	ALPHA = alpha; \
	ALPHA_2 = alpha_2; \
	FROM_U = from_u; \
	FROM_V = from_v; \
	convert(count); \
	TO = to + size; \
	TO_2 = to_2 + size;

// Doubles the height by converting two rows twice.
// @retail 0x3e92d0
static void __stdcall convert_twice(u32 count)
{
	CONVERT_TWICE(g_single_even)
}

// The same for rows that begin with an odd pixel.
// @retail 0x3e93a0
static void __stdcall convert_twice_odd(u32 count)
{
	CONVERT_TWICE(g_single_odd)
}

// doubles the height by copying the converted rows
#define CONVERT_AND_COPY(convert) \
	u8 *to = TO; \
	u8 *to_2 = TO_2; \
	u32 size; \
\
	TO = g_row_buffer; \
	TO_2 = g_row_buffer_2; \
	convert(count); \
	size = TO - g_row_buffer; \
	memcpy(to, g_row_buffer, size); \
	memcpy(to + PITCH, g_row_buffer, size); \
	memcpy(to_2, g_row_buffer_2, size); \
	memcpy(to_2 + PITCH, g_row_buffer_2, size); \
	TO = to + size; \
	TO_2 = to_2 + size;

// Doubles the height by converting two rows into the row buffer, and copying each of them twice.
// @retail 0x3e9470
static void __stdcall convert_and_copy(u32 count)
{
	CONVERT_AND_COPY(g_single_even)
}

// The same for rows that begin with an odd pixel.
// @retail 0x3e9530
static void __stdcall convert_and_copy_odd(u32 count)
{
	CONVERT_AND_COPY(g_single_odd)
}

#define k_rows_until_measured 2048           // so many rows are converted with a choice, then it is measured anew

// What was measured for the two ways to double the height, a number in s_converter::times
#define k_height_chosen   1                  // the choice is made; the bits from 2 on count the rows since then
#define k_height_copy     2                  // the choice: copy, else convert twice. Before: converting twice is measured now
#define HEIGHT_WINS(state) (((state) >> 2) & 63)      // where the comparison stands: 32 at first, 0 or 63 ends it
#define HEIGHT_TIME(state) ((state) >> 8)             // how long convert_twice took

// Takes in how long one way to double the height took, and chooses the way for the next two rows. The two take turns; the
// one that is ahead by about half of 64 comparisons is used from then on.
// @retail 0x3e95f0
static void compare_heights(u32 time)
{
	u32 state = *g_height_times;
	u32 wins, other;

	if (!(state & k_height_copy))
	{
		wins = HEIGHT_WINS(state);
		other = HEIGHT_TIME(state);
		if (time < other)
		{
			if (wins == 0)
			{
				*g_height_times = k_height_chosen | k_height_copy;
				g_height_measuring = 0;
				g_fast_even = convert_and_copy;
				g_fast_odd = convert_and_copy_odd;
			}
			else
			{
				*g_height_times = (((wins - 1) & 63) << 2) | k_height_copy;
				g_trial_even = convert_twice;
				g_trial_odd = convert_twice_odd;
			}
		}
		else
		{
			if (wins == 63)
			{
				*g_height_times = k_height_chosen;
				g_height_measuring = 0;
				g_fast_even = convert_twice;
				g_fast_odd = convert_twice_odd;
			}
			else
			{
				*g_height_times = (((wins + 1) & 63) << 2) | k_height_copy;
				g_trial_even = convert_twice;
				g_trial_odd = convert_twice_odd;
			}
		}
	}
	else
	{
		*g_height_times = (state & 0xfd) | (time << 8);
		g_trial_even = convert_and_copy;
		g_trial_odd = convert_and_copy_odd;
	}
}

// Converts two rows with the way whose turn it is, and measures the time.
// @retail 0x3e96d0
static void __stdcall measure_height(u32 count)
{
	u32 time;

	start_time(&time);
	g_trial_even(count);
	stop_time(&time);
	compare_heights(time);
}

// The same for rows that begin with an odd pixel.
// @retail 0x3e9710
static void __stdcall measure_height_odd(u32 count)
{
	u32 time;

	start_time(&time);
	g_trial_odd(count);
	stop_time(&time);
	compare_heights(time);
}

// Chooses how the height is doubled: the way that has won, or measuring. After 2,048 rows the choice is measured anew.
// Without a time stamp counter the rows are copied.
// @retail 0x3e9750
static void choose_height(u32 *times, u32 height)
{
	if (g_has_time_stamp != 1)
	{
		g_fast_even = convert_and_copy;
		g_fast_odd = convert_and_copy_odd;
	}
	else if ((*times & k_height_chosen) && *times <= k_rows_until_measured * 4)
	{
		*times += height * 4;
		if (*times & k_height_copy)
		{
			g_fast_even = convert_and_copy;
			g_fast_odd = convert_and_copy_odd;
		}
		else
		{
			g_fast_even = convert_twice;
			g_fast_odd = convert_twice_odd;
		}
	}
	else
	{
		g_fast_even = measure_height;
		g_fast_odd = measure_height_odd;
		g_height_times = times;
		*times = 32 << 2 | k_height_copy;
		g_trial_even = convert_twice;
		g_trial_odd = convert_twice_odd;
		g_height_measuring = 1;
	}
}

// Exchanges two tables of 256 values.
static __inline void swap_tables(s32 *a, s32 *b)
{
	s32 i, old;

	for (i = 0; i < 256; i++)
	{
		old = *b;
		*b = *a;
		*a = old;
		a++;
		b++;
	}
}

// Returns the larger of two numbers.
static __inline u32 most(u32 a, u32 b)
{
	return a > b ? a : b;
}

// Chooses the converters for rows of `width` pixels. `pitch` becomes the step between two rows of the picture, `rest` what
// is left of it behind them; both in bytes. As in the original nothing is chosen without MMX, also not the slow converters: those
// of the last time stay, and `rest` is not set.
// @retail 0x3e97e0
static void convert_prepare(u32 width, u32 height, u32 flags, s_converter *converter, s32 *pitch, s32 *rest)
{
	u32 mode;
	s32 again;

	g_height_measuring = 0;
	PITCH = *pitch;
	if (flags & k_movie_swap_red_blue)
	{
		if (g_red_blue_swapped != 1)
		{
			g_red_blue_swapped = 1;
			swap_tables(TABLE(0), TABLE(3));
			swap_tables(TABLE(2), TABLE(1));
			swap_tables(TABLE(4), TABLE(7));
			swap_tables(TABLE(6), TABLE(5));
		}
	}
	else if (g_red_blue_swapped != 0)
	{
		// as in the original the tables for MMX (4 to 7) are not swapped back
		g_red_blue_swapped = 0;
		swap_tables(TABLE(0), TABLE(3));
		swap_tables(TABLE(2), TABLE(1));
	}
	// this loop runs once: only for the compiler
	do
	{
		again = 0;
		movie_choose_mmx(flags);
	} while (again);
	if (g_movie_uses_mmx)
	{
		mode = flags & k_movie_size;
		if (mode == k_size_high)
		{
			convert_need_rows(converter->pixel_size * width);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width;
			if (flags & k_movie_gray)
			{
				g_start_times = &converter->times[11];
				choose_height(&converter->times[3], height);
				g_slow_row = converter->twice_high.gray_row;
				g_slow_rows = converter->twice_high.gray_rows;
				g_single_even = converter->gray.convert;
				g_single_odd = converter->gray.convert;
				g_fast_shift = converter->gray.shift;
			}
			else
			{
				g_start_times = &converter->times[9];
				choose_height(&converter->times[1], height);
				g_slow_row = converter->twice_high.color_row;
				g_slow_rows = converter->twice_high.color_rows;
				g_single_even = converter->color.convert;
				g_single_odd = converter->color_odd.convert;
				g_fast_shift = most(converter->color.shift, converter->color_odd.shift);
			}
		}
		else if (mode == k_size_wide || mode == k_size_wide_gaps)
		{
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & k_movie_gray)
			{
				g_start_times = &converter->times[15];
				g_slow_row = converter->twice_wide.gray_row;
				g_slow_rows = converter->twice_wide.gray_rows;
				g_fast_even = converter->wide_gray.convert;
				g_fast_odd = converter->wide_gray.convert;
				g_fast_shift = converter->wide_gray.shift;
			}
			else
			{
				g_start_times = &converter->times[13];
				g_slow_row = converter->twice_wide.color_row;
				g_slow_rows = converter->twice_wide.color_rows;
				g_fast_even = converter->wide.convert;
				g_fast_odd = converter->wide_odd.convert;
				g_fast_shift = most(converter->wide.shift, converter->wide_odd.shift);
			}
		}
		else if (mode == k_size_both)
		{
			convert_need_rows(converter->pixel_size * width * 2);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & k_movie_gray)
			{
				g_start_times = &converter->times[15];
				choose_height(&converter->times[7], height);
				g_slow_row = converter->twice_both.gray_row;
				g_slow_rows = converter->twice_both.gray_rows;
				g_single_even = converter->wide_gray.convert;
				g_single_odd = converter->wide_gray.convert;
				g_fast_shift = converter->wide_gray.shift;
			}
			else
			{
				g_start_times = &converter->times[13];
				choose_height(&converter->times[5], height);
				g_slow_row = converter->twice_both.color_row;
				g_slow_rows = converter->twice_both.color_rows;
				g_single_even = converter->wide.convert;
				g_single_odd = converter->wide_odd.convert;
				g_fast_shift = most(converter->wide.shift, converter->wide_odd.shift);
			}
		}
		else
		{
			*rest = *pitch - converter->pixel_size * width;
			if (flags & k_movie_gray)
			{
				g_start_times = &converter->times[11];
				g_slow_row = converter->plain.gray_row;
				g_slow_rows = converter->plain.gray_rows;
				g_fast_even = converter->gray.convert;
				g_fast_odd = converter->gray.convert;
				g_fast_shift = converter->gray.shift;
			}
			else
			{
				g_start_times = &converter->times[9];
				g_slow_row = converter->plain.color_row;
				g_slow_rows = converter->plain.color_rows;
				g_fast_even = converter->color.convert;
				g_fast_odd = converter->color_odd.convert;
				g_fast_shift = most(converter->color.shift, converter->color_odd.shift);
			}
		}
	}
	g_fast_pixels = 1 << g_fast_shift;
	g_fast_mask = g_fast_pixels - 1;
}

// What was measured for the two places where the slow pixels in front of a row can end, a number in s_converter::times
#define k_start_chosen    1                  // the choice is made; the bits from 2 on count the rows since then
#define k_start_odd       2                  // the choice: up to an even pixel of the picture. Before: that place is measured now
#define k_start_running   4                  // the time of these two rows is taken
#define START_WINS(state) (((state) >> 3) & 31)       // where the comparison stands: 16 at first, 0 or 31 ends it
#define START_TIME(state) ((state) >> 8)              // how long the other place took

// The same comparison for the pixels in front of the fast converter: they go up to an even pixel of the picture, or up to an
// address that is a multiple of four pixels.
// @retail 0x3e9be0
static void compare_starts(void)
{
	u32 state = *g_start_times;
	u32 wins;

	if (state & k_start_running)
	{
		stop_time(&g_start_ticks);
		if (state & k_start_odd)
		{
			wins = START_WINS(state);
			if (g_start_ticks < START_TIME(state))
			{
				if (wins == 0)
					*g_start_times = k_start_chosen | k_start_odd;
				else
					*g_start_times = ((wins - 1) & 31) << 3;
			}
			else
			{
				if (wins == 31)
					*g_start_times = k_start_chosen;
				else
					*g_start_times = ((wins + 1) & 31) << 3;
			}
		}
		else
			*g_start_times = (g_start_ticks << 8) | (state & 0xfd) | k_start_odd;
	}
}

// Copies a part of a picture to a surface, two rows at a time. In a row the pixels before and behind the groups of 4 or 8 go
// through the slow converters.
// @retail 0x3e9c70
static void convert_picture(u8 *to, u32 x, u32 y, s32 pitch, u8 *planes, u32 from_x, s32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, u8 *alpha, s_converter *converter)
{
	u8 *swapped;
	u32 mode, state, start, odd, even, part, at, left;
	s32 row_y, last, step, color_step, rest, row;

	mode = flags & k_movie_size;
	row = pitch;
	if (mode == k_size_half_rows)
	{
		from_y = (u32)from_y >> 1;
		height >>= 1;
		plane_height >>= 1;
		pitch *= 2;
		plane_width *= 2;
	}
	// a surface that does not begin at a whole group of four bytes begins some pixels earlier
	g_place.surface = to;
	if (converter->pixel_size == 2)
	{
		if (((u32)to & 3) == 2)
		{
			x++;
			to = (u8 *)((u32)to & ~3);
		}
	}
	else if (converter->pixel_size == 3)
	{
		if ((((u32)to + 1) & 3) == 0)
		{
			x++;
			to -= 3;
		}
		else if ((((u32)to - 2) & 3) == 0)
		{
			x += 2;
			to -= 6;
		}
		else if ((((u32)to - 1) & 3) == 0)
		{
			x += 3;
			to -= 9;
		}
	}
	TO = to + x * converter->pixel_size + row * y;
	if (mode == k_size_high_gaps || mode == k_size_wide_gaps)
		pitch *= 2;
	convert_prepare(width, height, flags, converter, &pitch, &rest);
	TO_2 = TO + pitch;
	FROM = planes + from_y * plane_width + from_x;
	FROM_2 = FROM + plane_width;
	ALPHA = alpha + from_y * plane_width + from_x;
	ALPHA_2 = ALPHA + plane_width;
	step = plane_width - width;
	color_step = (plane_width >> 1) - (width >> 1);
	if ((width & 1) && (from_x & 1))
		color_step--;
	if (flags & k_movie_swap_red_blue)
	{
		FROM_U = planes + plane_width * plane_height;
		FROM_V = FROM_U + (plane_width >> 1) * (plane_height >> 1);
	}
	else
	{
		FROM_V = planes + plane_width * plane_height;
		FROM_U = FROM_V + (plane_width >> 1) * (plane_height >> 1);
	}
	FROM_U += (plane_width >> 1) * ((u32)from_y >> 1) + (from_x >> 1);
	FROM_V += (plane_width >> 1) * ((u32)from_y >> 1) + (from_x >> 1);
	if (flags & k_movie_show_alpha)
	{
		swapped = FROM;
		FROM = ALPHA;
		ALPHA = swapped;
		swapped = FROM_2;
		FROM_2 = ALPHA_2;
		ALPHA_2 = swapped;
	}
	row_y = from_y;
	last = row_y + height - 1;
	// an odd first row alone: the rows of a pair share their colors
	if ((row_y & 1) && row_y <= last)
	{
		g_slow_row(from_x, width);
		FROM += step;
		FROM_2 = FROM + plane_width;
		ALPHA += step;
		ALPHA_2 = ALPHA + plane_width;
		FROM_U += color_step;
		FROM_V += color_step;
		TO += rest;
		TO_2 = TO + pitch;
		row_y++;
	}
	// pixels up to a multiple of four on the surface, or up to an even one of the picture
	start = -(s32)x & 3;
	if (start > width)
		start = width;
	odd = from_x & 1;
	if (odd > width)
		odd = width;
	state = *g_start_times;
	if (state & k_start_chosen)
	{
		if (state > k_rows_until_measured * 4)
			*g_start_times = 16 << 3;
		else
			*g_start_times = state + height * 4;
	}
	else if (state == 0)
		*g_start_times = 16 << 3;
	for (; row_y < last; row_y += 2)
	{
		at = from_x;
		left = width;
		state = *g_start_times;
		if (g_height_measuring == 0 && start != odd)
		{
			if (g_has_time_stamp != 1)
			{
				part = start;
				goto chosen;
			}
			if (!(state & k_start_chosen))
			{
				*g_start_times = state | k_start_running;
				start_time(&g_start_ticks);
			}
		}
		part = state & k_start_odd ? odd : start;
chosen:
		if (part != 0)
		{
			at = g_slow_rows(part, from_x);
			left -= part;
		}
		even = left;
		left = (left >> 2) & (~g_fast_mask >> 2);
		even -= left << 2;
		if (left != 0)
		{
			if (at & 1)
				g_fast_odd(left);
			else
				g_fast_even(left);
		}
		if (even != 0)
			g_slow_rows(even, at + left * 4);
		compare_starts();
		FROM = FROM_2 + step;
		FROM_2 = FROM + plane_width;
		ALPHA = ALPHA_2 + step;
		ALPHA_2 = ALPHA + plane_width;
		FROM_U += color_step;
		FROM_V += color_step;
		TO = TO_2 + rest;
		TO_2 = TO + pitch;
	}
	if (row_y <= last)
		g_slow_row(from_x, width);
	if (g_movie_uses_mmx)
		__asm emms
}

// Eight times two rows, `size` pixels wide: a block, or two side by side.
#define COPY_BLOCK(count, size, color_step, rest) \
	for (i = 0; i < 8; i++) \
	{ \
		g_fast_even(count); \
		FROM = FROM_2 + plane_width - (size); \
		FROM_2 = FROM + plane_width; \
		ALPHA = ALPHA_2 + plane_width - (size); \
		ALPHA_2 = ALPHA + plane_width; \
		FROM_U += color_step; \
		FROM_V += color_step; \
		TO = TO_2 + rest; \
		TO_2 = TO + pitch; \
	}

// moves all pointers to the right
#define FORWARD(pixels, bytes) \
	FROM += pixels; \
	FROM_2 += pixels; \
	ALPHA += pixels; \
	ALPHA_2 += pixels; \
	FROM_U += pixels / 2; \
	FROM_V += pixels / 2; \
	TO += bytes; \
	TO_2 += bytes;

// The same as `test`. Only for the compiler: `other` leaves no code, but decides which registers the values in it get in the
// function below, `mode` before the plane's height, and the row before the column.
#define EITHER_WAY(other, test) (((other) || (test)) && (!(other) || (test)))

// Copies the blocks of 16x16 pixels that are marked in the mask, two neighbors at once where it can. What the blocks do not
// cover at the right and at the bottom is always copied. As in the original these two edges come from a wrong row with
// k_size_half_rows if from_y is not 0: it is halved here, and once more in convert_picture.
// @retail 0x3ea0f0
void __cdecl convert_blocks(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
	u32 width, u32 height, u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter)
{
	s_convert_place saved;
	u32 mode, old_height, old_plane_width, old_plane_height, mask_2, times, edge, block, bits, i, mask_step, whole, rows;
	s32 old_pitch, rest_16, rest_32, pitch_16, color_step_16, color_step_32, row_step, color_row_step, to_step, last_x, last_y, at_x, at_y;
	u8 *swapped, *block_mask;

	old_height = height;
	old_plane_height = plane_height;
	old_plane_width = plane_width;
	old_pitch = pitch;
	mode = flags & k_movie_size;
	if (mode == k_size_half_rows)
	{
		from_y >>= 1;
		height >>= 1;
		plane_height >>= 1;
		pitch *= 2;
		plane_width *= 2;
		mask_2 = mask_pitch;
		mask_pitch *= 2;
	}
	else
		mask_2 = 0;
	g_place.surface = to;
	TO = to + x * converter->pixel_size + old_pitch * y;
	if (EITHER_WAY(mode == k_size_half_rows || mode == k_size_as_it_is, mode == k_size_high_gaps || mode == k_size_wide_gaps))
		pitch *= 2;
	mask_step = mask_pitch - (width >> 4);
	pitch_16 = pitch;
	convert_prepare(16, height, flags, converter, &pitch_16, &rest_16);
	convert_prepare(32, height, flags, converter, &pitch, &rest_32);
	if (mode == k_size_wide || mode == k_size_wide_gaps || mode == k_size_both)
		times = 2;
	else
		times = 1;
	block = converter->pixel_size * times * 16;
	TO_2 = TO + pitch;
	FROM = (u8 *)planes + from_y * plane_width + from_x;
	FROM_2 = FROM + plane_width;
	ALPHA = (u8 *)alpha + from_y * plane_width + from_x;
	ALPHA_2 = ALPHA + plane_width;
	color_step_16 = (plane_width >> 1) - 8;
	color_step_32 = (plane_width >> 1) - 16;
	edge = width & 15;
	row_step = plane_width * 15 - width + edge;
	color_row_step = (plane_width >> 1) * 8 + ((width >> 1) & 7) - (width >> 1);
	to_step = (edge - width) * (block >> 4) + pitch * 15;
	if (flags & k_movie_swap_red_blue)
	{
		FROM_U = (u8 *)planes + plane_width * plane_height;
		FROM_V = FROM_U + (plane_width >> 1) * (plane_height >> 1);
	}
	else
	{
		FROM_V = (u8 *)planes + plane_width * plane_height;
		FROM_U = FROM_V + (plane_width >> 1) * (plane_height >> 1);
	}
	FROM_U += (plane_width >> 1) * (from_y >> 1) + (from_x >> 1);
	FROM_V += (plane_width >> 1) * (from_y >> 1) + (from_x >> 1);
	if (EITHER_WAY(from_y, flags & k_movie_show_alpha))
	{
		swapped = FROM;
		FROM = ALPHA;
		ALPHA = swapped;
		swapped = FROM_2;
		FROM_2 = ALPHA_2;
		ALPHA_2 = swapped;
	}
	last_y = from_y + height - 1;
	last_x = width + from_x - 1;
	block_mask = mask + (from_y >> 4) * mask_pitch + (s32)from_x / 16;
	for (at_y = from_y; at_y + 15 <= last_y; at_y += 16)
	{
		for (at_x = from_x; at_x + 31 <= last_x; at_x += 32)
		{
			bits = (block_mask[0] != 0) + (block_mask[1] != 0) * 2;
			if (mask_2)
				bits |= (block_mask[mask_2] != 0) + (block_mask[mask_2 + 1] != 0) * 2;
			switch (bits)
			{
			case 1:                // only the left one
				saved = g_place;
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				g_place = saved;
				break;
			case 2:                // only the right one
				saved = g_place;
				FORWARD(16, block)
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				g_place = saved;
				break;
			case 3:                // both
				saved = g_place;
				COPY_BLOCK(8, 32, color_step_32, rest_32)
				g_place = saved;
				break;
			}
			FORWARD(32, block * 2)
			block_mask += 2;
		}
		if (at_x + 15 <= last_x)
		{
			bits = block_mask[0];
			if (mask_2)
				bits |= block_mask[mask_2];
			block_mask++;
			if (bits)
			{
				saved = g_place;
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				g_place = saved;
			}
			FORWARD(16, block)
		}
		FROM = FROM_2 + row_step;
		FROM_2 = FROM + plane_width;
		ALPHA = ALPHA_2 + row_step;
		ALPHA_2 = ALPHA + plane_width;
		FROM_U += color_row_step;
		FROM_V += color_row_step;
		TO = TO_2 + to_step;
		TO_2 = TO + pitch;
		block_mask += mask_step;
	}
	// the rest at the right, and at the bottom
	if (edge)
	{
		whole = width & ~15;
		convert_picture(to, x + whole * times, y, old_pitch, (u8 *)planes, from_x + whole, from_y, width - whole, old_height,
			old_plane_width, old_plane_height, flags, (u8 *)alpha, converter);
	}
	if (height & 15)
	{
		rows = multiply_divide(height & ~15, old_height, height);
		y += multiply_divide(rows, old_plane_width * pitch, old_pitch * plane_width);
		old_height -= rows;
		convert_picture(to, x, y, old_pitch, (u8 *)planes, from_x,
			from_y + rows, width, old_height, old_plane_width, old_plane_height, flags, (u8 *)alpha, converter);
	}
	if (g_movie_uses_mmx)
		__asm emms
}
