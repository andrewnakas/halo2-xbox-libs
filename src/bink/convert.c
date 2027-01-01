// The copy of a picture to a surface. Begin with convert_picture, which copies a part of the picture, and convert_blocks, which
// copies only the blocks of it that changed, and the edges that whole blocks do not cover. Both take the converters for their
// pixel format from the caller (convert_rgb32.c and the others), and convert_prepare chooses among these by the size and the
// colors. The converters are of two kinds: the fast ones use MMX and take two rows in groups of four or eight pixels; the slow
// ones, in C, take the pixels in front of and after these groups, and single rows at the top and at the bottom.
//
// Two choices are made by measuring with the processor's time stamp counter, because they depend on the machine: how the height
// is doubled (choose_height), and where the slow pixels in front of a row end (compare_starts).
// @flags /O2
#include "convert_tables.c"

void *__cdecl memcpy(void *, const void *, unsigned int);

static u32 g_row_buffer_size;              // bytes
static u8 *g_row_buffer;                   // room for two converted rows, for convert_and_copy
static u8 *g_row_buffer_2;                 // the second one
static s32 g_red_blue_swapped;             // red and blue have changed places in the tables of color differences

// What convert_prepare has chosen. Each fast converter is there twice: for rows that begin with an even column of the picture and
// for rows that begin with an odd one, that is with the second pixel of a pair that shares U and V.
static u32 g_fast_shift;                   // the fast converters take 1 << shift pixels at a time
static convert_fast g_fast_odd;            // the fast converter; if the height is doubled, a function that calls the single one
static convert_fast g_single_odd;          // the converter that the functions call that double the height
static u32 g_fast_pixels;                  // 1 << g_fast_shift
static convert_fast g_trial_even;          // the way to double the height that is measured next
static convert_rows g_slow_rows;           // the slow converter for two rows
static convert_fast g_single_even;
static convert_fast g_trial_odd;
static u32 g_start_ticks;                  // when the two rows were begun, then how many ticks they took
static s32 g_height_measuring;             // the two ways to double the height are being compared
static u32 *g_start_trial;                 // the entry of s_converter::trials for compare_starts
static convert_fast g_fast_even;
static u32 g_fast_mask;                    // g_fast_pixels - 1
static convert_row g_slow_row;             // the slow converter for one row
static u32 *g_height_trial;                // the entry of s_converter::trials for compare_heights

// Notes how many ticks the processor has counted up to now (the lower half of its time stamp counter).
static __inline void start_time(u32 *time)
{
	__asm
	{
		mov ecx, [time]
		rdtsc
		mov [ecx], eax
	}
}

// Turns that note into the number of ticks since then.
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

// Makes sure that the row buffer has room for two rows of `size` bytes, and sets where the second one begins. As in the original
// it is not checked whether there was memory: then the converters write from address 0 on, and because the size is noted all the
// same, only a call for more room tries again.
// @retail 0x3e9250
static void convert_need_rows(u32 size)
{
	size = ROUND_UP(size, 32);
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

// Frees the row buffer, if there is one.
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

// Doubles the height by converting everything twice: the second time all pointers begin again, and write one row further down.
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
	convert(fours); \
	size = TO_2 - to_2; \
	TO = to + PITCH; \
	TO_2 = to_2 + PITCH; \
	FROM = from; \
	FROM_2 = from_2; \
	ALPHA = alpha; \
	ALPHA_2 = alpha_2; \
	FROM_U = from_u; \
	FROM_V = from_v; \
	convert(fours); \
	TO = to + size; \
	TO_2 = to_2 + size;

// Converts two rows and doubles the height: the converter runs twice.
// @retail 0x3e92d0
static void __stdcall convert_twice(u32 fours)
{
	CONVERT_TWICE(g_single_even)
}

// Converts two rows that begin with an odd column, and doubles the height: the converter runs twice.
// @retail 0x3e93a0
static void __stdcall convert_twice_odd(u32 fours)
{
	CONVERT_TWICE(g_single_odd)
}

// Doubles the height by converting into the row buffer and copying from there twice.
#define CONVERT_AND_COPY(convert) \
	u8 *to = TO; \
	u8 *to_2 = TO_2; \
	u32 size; \
\
	TO = g_row_buffer; \
	TO_2 = g_row_buffer_2; \
	convert(fours); \
	size = TO - g_row_buffer; \
	memcpy(to, g_row_buffer, size); \
	memcpy(to + PITCH, g_row_buffer, size); \
	memcpy(to_2, g_row_buffer_2, size); \
	memcpy(to_2 + PITCH, g_row_buffer_2, size); \
	TO = to + size; \
	TO_2 = to_2 + size;

// Converts two rows and doubles the height: the converter writes into the row buffer, and each row is copied twice from there.
// @retail 0x3e9470
static void __stdcall convert_and_copy(u32 fours)
{
	CONVERT_AND_COPY(g_single_even)
}

// Converts two rows that begin with an odd column, and doubles the height in the same way, by copies from the row buffer.
// @retail 0x3e9530
static void __stdcall convert_and_copy_odd(u32 fours)
{
	CONVERT_AND_COPY(g_single_odd)
}

#define k_rows_until_measured 2048           // once this many rows were converted with a choice, the next call begins a new trial

// The trial of the two ways to double the height: one number in s_converter::trials.
#define k_height_chosen   1                  // the choice is made; then the bits from 2 on count the rows since that
#define k_height_copy     2                  // once chosen: the choice is to copy, else to convert twice. Before: the time of
                                             // converting twice comes next, else that of copying
#define k_height_most     63                 // the highest score
#define HEIGHT_SCORE(state) (((state) >> 2) & k_height_most)     // falls when copying was faster, rises when converting twice was
#define HEIGHT_TIME(state) ((state) >> 8)             // ticks that converting twice took
#define HEIGHT_NEW_PAIR(score) (((score) & k_height_most) << 2 | k_height_copy)     // the state in front of the next two times

// Gives what stays of the state of either trial when the first of two times comes in: all but an older time and bit 1.
#define WITHOUT_TIME(state) ((state) & 0xfd)

// Takes in how many ticks one way to double the height took, and chooses the way for the next two rows. The two take turns, and
// after each pair of times the score goes one down or up. The way that wins when the score has reached its end, 0 or 63, is
// chosen.
// @retail 0x3e95f0
static void compare_heights(u32 time)
{
	u32 state = *g_height_trial;
	u32 score, other;

	// both ways have been timed: who wins this pair?
	if (!(state & k_height_copy))
	{
		score = HEIGHT_SCORE(state);
		other = HEIGHT_TIME(state);
		if (time < other)
		{
			if (score == 0)
			{
				*g_height_trial = k_height_chosen | k_height_copy;
				g_height_measuring = 0;
				g_fast_even = convert_and_copy;
				g_fast_odd = convert_and_copy_odd;
			}
			else
			{
				*g_height_trial = HEIGHT_NEW_PAIR(score - 1);
				g_trial_even = convert_twice;
				g_trial_odd = convert_twice_odd;
			}
		}
		else
		{
			if (score == k_height_most)
			{
				*g_height_trial = k_height_chosen;
				g_height_measuring = 0;
				g_fast_even = convert_twice;
				g_fast_odd = convert_twice_odd;
			}
			else
			{
				*g_height_trial = HEIGHT_NEW_PAIR(score + 1);
				g_trial_even = convert_twice;
				g_trial_odd = convert_twice_odd;
			}
		}
	}
	else
	{
		// only the first way: note its time, the other one is next
		*g_height_trial = WITHOUT_TIME(state) | (time << 8);
		g_trial_even = convert_and_copy;
		g_trial_odd = convert_and_copy_odd;
	}
}

// Converts two rows with `convert` and takes in the time.
#define MEASURE_HEIGHT(convert) \
	u32 time; \
\
	start_time(&time); \
	convert(fours); \
	stop_time(&time); \
	compare_heights(time);

// Converts two rows with the way to double the height whose turn it is, and measures the time.
// @retail 0x3e96d0
static void __stdcall measure_height(u32 fours)
{
	MEASURE_HEIGHT(g_trial_even)
}

// Converts two rows that begin with an odd column with the way to double the height whose turn it is, and measures the time.
// @retail 0x3e9710
static void __stdcall measure_height_odd(u32 fours)
{
	MEASURE_HEIGHT(g_trial_odd)
}

// Sets how the height is doubled for the next `height` rows: in the way that is chosen, or in turns, so that both are measured.
// The first call after 2,048 rows or more with one choice begins a new trial. Without a time stamp counter the rows are always
// copied.
// @retail 0x3e9750
static void choose_height(u32 *trial, u32 height)
{
	if (g_has_time_stamp != 1)
	{
		g_fast_even = convert_and_copy;
		g_fast_odd = convert_and_copy_odd;
	}
	else if ((*trial & k_height_chosen) && *trial <= k_rows_until_measured * 4)
	{
		*trial += height * 4;
		if (*trial & k_height_copy)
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
		g_height_trial = trial;
		*trial = HEIGHT_NEW_PAIR(32);          // the middle of the scores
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

// Exchanges red and blue in the four tables of color differences for the slow converters.
#define SWAP_SLOW_TABLES \
	swap_tables(TABLE(_table_u_blue), TABLE(_table_v_red)); \
	swap_tables(TABLE(_table_u_green), TABLE(_table_v_green));

// Returns the larger of two numbers.
static __inline u32 larger(u32 a, u32 b)
{
	return a > b ? a : b;
}

// Choose the fast converters for rows that begin with an even and with an odd column, and set how many pixels they take at a time.
// Without colors one converter serves for both (TAKE_FAST). With colors there are two (TAKE_FAST_PAIR); YUY2 names the same one twice.
// `kind` is `fast`, or `single` if the height is doubled: then choose_height sets g_fast_even and g_fast_odd to functions that call
// g_single_even and g_single_odd.
#define TAKE_FAST(kind, name) \
	g_##kind##_even = converter->name.convert; \
	g_##kind##_odd = converter->name.convert; \
	g_fast_shift = converter->name.shift;
#define TAKE_FAST_PAIR(kind, name) \
	g_##kind##_even = converter->name.convert; \
	g_##kind##_odd = converter->name##_odd.convert; \
	g_fast_shift = larger(converter->name.shift, converter->name##_odd.shift);

// Chooses the converters for `height` rows of `width` pixels of the picture. `pitch` holds the bytes from one row of the
// surface that is written to the next, rows that are left out counted in; it becomes twice as many if the height is doubled,
// so that the copy of each row has its place in between. `rest` gets what is left of these after the pixels of a row. As in
// the original nothing is chosen without MMX (k_movie_no_mmx), not even the slow converters, which do not need it: those of
// the last copy stay, and `rest` is not set.
// @retail 0x3e97e0
static void convert_prepare(u32 width, u32 height, u32 flags, s_converter *converter, s32 *pitch, s32 *rest)
{
	u32 mode;
	s32 again;

	g_height_measuring = 0;
	PITCH = *pitch;
	// red and blue in the tables of color differences
	if (flags & k_movie_swap_red_blue)
	{
		if (g_red_blue_swapped != 1)
		{
			g_red_blue_swapped = 1;
			SWAP_SLOW_TABLES
			swap_tables(TABLE(_table_mmx_u_blue), TABLE(_table_mmx_v_red));
			swap_tables(TABLE(_table_mmx_u_green), TABLE(_table_mmx_v_green));
		}
	}
	else if (g_red_blue_swapped != 0)
	{
		// as in the original the four tables for MMX are not swapped back: after a movie with k_movie_swap_red_blue, reds are too
		// strong and blues too weak in the next one without it, and the next one with it swaps them again, so that its colors are
		// wrong in turn
		g_red_blue_swapped = 0;
		SWAP_SLOW_TABLES
	}
	// This loop runs once. Testing `again` keeps the compiler's padding before the loop body (docs/IDIOMS.md, 3e97e0).
	do
	{
		again = 0;
		movie_choose_mmx(flags);
	} while (again);
	if (g_movie_uses_mmx)
	{
		// for each size, with and without colors: the steps on the surface, the trial of compare_starts, the slow converters and
		// the fast ones
		mode = flags & k_movie_size;
		if (mode == k_size_high)
		{
			// twice as high
			convert_need_rows(converter->pixel_size * width);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width;
			if (flags & k_movie_gray)
			{
				g_start_trial = &converter->trials[_trial_start_gray];
				choose_height(&converter->trials[_trial_height_gray], height);
				g_slow_row = converter->twice_high.gray_row;
				g_slow_rows = converter->twice_high.gray_rows;
				TAKE_FAST(single, gray)
			}
			else
			{
				g_start_trial = &converter->trials[_trial_start_color];
				choose_height(&converter->trials[_trial_height_color], height);
				g_slow_row = converter->twice_high.color_row;
				g_slow_rows = converter->twice_high.color_rows;
				TAKE_FAST_PAIR(single, color)
			}
		}
		else if (mode == k_size_wide || mode == k_size_wide_gaps)
		{
			// twice as wide
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & k_movie_gray)
			{
				g_start_trial = &converter->trials[_trial_start_wide_gray];
				g_slow_row = converter->twice_wide.gray_row;
				g_slow_rows = converter->twice_wide.gray_rows;
				TAKE_FAST(fast, wide_gray)
			}
			else
			{
				g_start_trial = &converter->trials[_trial_start_wide_color];
				g_slow_row = converter->twice_wide.color_row;
				g_slow_rows = converter->twice_wide.color_rows;
				TAKE_FAST_PAIR(fast, wide)
			}
		}
		else if (mode == k_size_both)
		{
			// both
			convert_need_rows(converter->pixel_size * width * 2);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & k_movie_gray)
			{
				g_start_trial = &converter->trials[_trial_start_wide_gray];
				choose_height(&converter->trials[_trial_height_wide_gray], height);
				g_slow_row = converter->twice_both.gray_row;
				g_slow_rows = converter->twice_both.gray_rows;
				TAKE_FAST(single, wide_gray)
			}
			else
			{
				g_start_trial = &converter->trials[_trial_start_wide_color];
				choose_height(&converter->trials[_trial_height_wide_color], height);
				g_slow_row = converter->twice_both.color_row;
				g_slow_rows = converter->twice_both.color_rows;
				TAKE_FAST_PAIR(single, wide)
			}
		}
		else
		{
			// each pixel once
			*rest = *pitch - converter->pixel_size * width;
			if (flags & k_movie_gray)
			{
				g_start_trial = &converter->trials[_trial_start_gray];
				g_slow_row = converter->plain.gray_row;
				g_slow_rows = converter->plain.gray_rows;
				TAKE_FAST(fast, gray)
			}
			else
			{
				g_start_trial = &converter->trials[_trial_start_color];
				g_slow_row = converter->plain.color_row;
				g_slow_rows = converter->plain.color_rows;
				TAKE_FAST_PAIR(fast, color)
			}
		}
	}
	g_fast_pixels = 1 << g_fast_shift;
	g_fast_mask = g_fast_pixels - 1;
}

// The trial of the two places where the slow pixels in front of a row can end: one number in s_converter::trials. "The place of the
// picture" is an even column of the picture, so that the fast converter for even columns can go on. "The place of the surface" is
// where `x` would be a multiple of four, so that the fast converter writes to better addresses. Both are counted in pixels of the
// picture. If the width is doubled, each of these is two on the surface, and the place need not be a multiple of four there.
#define k_start_chosen    1                  // the choice is made; then the bits from 2 on count the rows since that
#define k_start_at_picture 2                 // once chosen: the choice is the place of the picture, else that of the surface. Before:
                                             // that place is timed next, else that of the surface, which comes first
#define k_start_running   4                  // the time of two rows is being taken; once chosen the bit belongs to the count
#define k_start_most      31                 // the highest score
#define START_SCORE(state) (((state) >> 3) & k_start_most)      // falls when the place of the picture was faster, else rises
#define START_TIME(state) ((state) >> 8)              // ticks that the place of the surface took
#define START_NEW_PAIR(score) (((score) & k_start_most) << 3)      // the state in front of the next two times

// Ends the measuring of two rows, if it is under way, and takes in the time, in the same way as compare_heights. The place that
// wins when the score has reached its end, 0 or 31, is chosen. As in the original it tests k_start_running even after a choice,
// when the bit belongs to the count of rows: once an odd number of rows was copied, the choice is lost and a new trial begins.
// @retail 0x3e9be0
static void compare_starts(void)
{
	u32 state = *g_start_trial;
	u32 score;

	if (state & k_start_running)
	{
		stop_time(&g_start_ticks);
		if (state & k_start_at_picture)
		{
			score = START_SCORE(state);
			if (g_start_ticks < START_TIME(state))
			{
				if (score == 0)
					*g_start_trial = k_start_chosen | k_start_at_picture;
				else
					*g_start_trial = START_NEW_PAIR(score - 1);
			}
			else
			{
				if (score == k_start_most)
					*g_start_trial = k_start_chosen;
				else
					*g_start_trial = START_NEW_PAIR(score + 1);
			}
		}
		else
			*g_start_trial = (g_start_ticks << 8) | WITHOUT_TIME(state) | k_start_at_picture;
	}
}

// Sets where the first two rows are read and written. TO is set already; the others are counted from the place from_x, from_y of the
// picture.
#define FIND_FIRST_ROWS \
	TO_2 = TO + pitch; \
	FROM = (u8 *)planes + from_y * plane_width + from_x; \
	FROM_2 = FROM + plane_width; \
	ALPHA = (u8 *)alpha + from_y * plane_width + from_x; \
	ALPHA_2 = ALPHA + plane_width;

// Sets FROM_U and FROM_V to the place from_x, from_y of the two color planes, which are after the brightness, V first. If red
// and blue change places, so do the tables of U and V; to exchange the planes, too, leaves each plane with its own factors.
#define FIND_COLOR_PLANES \
	if (flags & k_movie_swap_red_blue) \
	{ \
		FROM_U = (u8 *)planes + plane_width * plane_height; \
		FROM_V = FROM_U + (plane_width >> 1) * (plane_height >> 1); \
	} \
	else \
	{ \
		FROM_V = (u8 *)planes + plane_width * plane_height; \
		FROM_U = FROM_V + (plane_width >> 1) * (plane_height >> 1); \
	} \
	FROM_U += (plane_width >> 1) * ((u32)from_y >> 1) + (from_x >> 1); \
	FROM_V += (plane_width >> 1) * ((u32)from_y >> 1) + (from_x >> 1);

// For k_size_half_rows: half as many rows of the picture, twice as far apart.
#define TAKE_EVERY_OTHER_ROW \
	from_y = (u32)from_y >> 1; \
	height >>= 1; \
	plane_height >>= 1; \
	pitch *= 2; \
	plane_width *= 2;

// For k_movie_show_alpha: the transparency is read as brightness, and the other way round.
#define EXCHANGE_ALPHA \
	swapped = FROM; \
	FROM = ALPHA; \
	ALPHA = swapped; \
	swapped = FROM_2; \
	FROM_2 = ALPHA_2; \
	ALPHA_2 = swapped;

// Moves all pointers from the end of two rows to the start of the next two.
#define NEXT_TWO_ROWS(step, color_step, surface_step) \
	FROM = FROM_2 + step; \
	FROM_2 = FROM + plane_width; \
	ALPHA = ALPHA_2 + step; \
	ALPHA_2 = ALPHA + plane_width; \
	FROM_U += color_step; \
	FROM_V += color_step; \
	TO = TO_2 + surface_step; \
	TO_2 = TO + pitch;

// Moves the start of the surface back to a multiple of four bytes, and x forward by as many pixels: then x tells how a pixel lies in
// memory. As in the original there is a branch for 3 bytes for a pixel, though all formats here have 2 or 4.
static __forceinline void align_surface(u8 **to, u32 *x, u32 pixel_size)
{
	if (pixel_size == 2)
	{
		if (ADDRESS_BITS(*to, 3) == 2)
		{
			(*x)++;
			*to = (u8 *)((size_t)*to & ~(size_t)3);
		}
	}
	else if (pixel_size == 3)
	{
		if (ADDRESS_BITS(*to + 1, 3) == 0)
		{
			(*x)++;
			*to -= 3;
		}
		else if (ADDRESS_BITS(*to - 2, 3) == 0)
		{
			*x += 2;
			*to -= 6;
		}
		else if (ADDRESS_BITS(*to - 1, 3) == 0)
		{
			*x += 3;
			*to -= 9;
		}
	}
}

// Converts a first row that has no partner, and moves all pointers to the next two rows. `step`, `color_step` and `rest` lead from
// the end of a row to the start of the next one: in the picture, in its U and V, and in the surface.
static __forceinline void copy_first_row(u32 from_x, u32 width, u32 plane_width, s32 pitch, s32 step, s32 color_step, s32 rest)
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
}

// Counts the next `height` rows if one of the two places for the slow pixels in front of a row is chosen. Begins a new trial, from the
// middle of the scores, if there was none yet or enough rows were converted with the last choice.
static __forceinline void count_start_rows(u32 height)
{
	u32 state = *g_start_trial;

	if (state & k_start_chosen)
	{
		if (state > k_rows_until_measured * 4)
			*g_start_trial = START_NEW_PAIR(16);
		else
			*g_start_trial = state + height * 4;
	}
	else if (state == 0)
		*g_start_trial = START_NEW_PAIR(16);
}

// Returns how many slow pixels the next two rows begin with: `lead_surface` or `lead_picture`, the numbers for the two places. While
// the trial runs, the time of these two rows begins here, and compare_starts ends it; it waits while the ways to double the height
// are measured. Without a time stamp counter the number is always `lead_surface`.
static __forceinline u32 choose_lead(u32 lead_surface, u32 lead_picture)
{
	u32 state = *g_start_trial;

	if (g_height_measuring == 0 && lead_surface != lead_picture)
	{
		if (g_has_time_stamp != 1)
			return lead_surface;
		if (!(state & k_start_chosen))
		{
			*g_start_trial = state | k_start_running;
			start_time(&g_start_ticks);
		}
	}
	return state & k_start_at_picture ? lead_picture : lead_surface;
}

// Converts two rows of `width` pixels from the column from_x of the picture on: the slow pixels in front, the fast ones in groups of
// four, and the slow ones after them.
static __forceinline void convert_two_rows(u32 from_x, u32 width, u32 lead_surface, u32 lead_picture)
{
	u32 lead, tail;
	u32 column = from_x;
	u32 left = width;

	lead = choose_lead(lead_surface, lead_picture);
	if (lead != 0)
	{
		column = g_slow_rows(lead, from_x);
		left -= lead;
	}
	tail = left;
	left = (left >> 2) & (~g_fast_mask >> 2);          // from here on groups of four pixels
	tail -= left << 2;
	if (left != 0)
	{
		if (column & 1)
			g_fast_odd(left);
		else
			g_fast_even(left);
	}
	if (tail != 0)
		g_slow_rows(tail, column + left * 4);
}

// Copies a part of a picture to a surface, two rows at a time. The parameters are those of PICTURE_PARAMETERS in bink_lib.h, with
// `flags` in front of `alpha`, and the converters of the pixel format.
// @retail 0x3e9c70
static void convert_picture(u8 *to, u32 x, u32 y, s32 pitch, u8 *planes, u32 from_x, s32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, u8 *alpha, s_converter *converter)
{
	u8 *swapped;
	u32 mode, lead_surface, lead_picture;
	s32 row_y, last_y, step, color_step, rest, surface_pitch;

	mode = flags & k_movie_size;
	surface_pitch = pitch;
	if (mode == k_size_half_rows)
	{
		TAKE_EVERY_OTHER_ROW
	}
	g_place.surface = to;
	align_surface(&to, &x, converter->pixel_size);
	TO = to + x * converter->pixel_size + (s32)(surface_pitch * y);
	if (mode == k_size_high_gaps || mode == k_size_wide_gaps)
		pitch *= 2;
	convert_prepare(width, height, flags, converter, &pitch, &rest);
	// where to read and write, and the steps from the end of a row to the start of the next one
	FIND_FIRST_ROWS
	step = plane_width - width;
	color_step = (plane_width >> 1) - (width >> 1);
	if ((width & 1) && (from_x & 1))
		color_step--;          // such a row ends with an odd column, too, and so passes one byte of U and V more
	FIND_COLOR_PLANES
	if (flags & k_movie_show_alpha)
	{
		EXCHANGE_ALPHA
	}
	row_y = from_y;
	last_y = row_y + height - 1;
	// a first row with an odd number goes alone, because rows are taken in pairs that share their colors
	if ((row_y & 1) && row_y <= last_y)
	{
		copy_first_row(from_x, width, plane_width, pitch, step, color_step, rest);
		row_y++;
	}
	// the slow pixels in front of a row for either place, in pixels of the picture: see the two places above k_start_chosen
	lead_surface = -(s32)x & 3;
	if (lead_surface > width)
		lead_surface = width;
	lead_picture = from_x & 1;
	if (lead_picture > width)
		lead_picture = width;
	count_start_rows(height);
	for (; row_y < last_y; row_y += 2)
	{
		convert_two_rows(from_x, width, lead_surface, lead_picture);
		compare_starts();
		NEXT_TWO_ROWS(step, color_step, rest)
	}
	// a last row without a partner
	if (row_y <= last_y)
		g_slow_row(from_x, width);
	if (g_movie_uses_mmx)
		__asm emms
}

// Copies eight times two rows, `size` pixels wide: a block, or two side by side. `fours` is size / 4.
#define COPY_BLOCK(fours, size, color_step, rest) \
	for (i = 0; i < 8; i++) \
	{ \
		g_fast_even(fours); \
		NEXT_TWO_ROWS(plane_width - (size), color_step, rest) \
	}

// Does the same and puts the pointers back afterward: copying moves them down by a block.
#define COPY_BLOCK_AND_RETURN(fours, size, color_step, rest) \
	saved = g_place; \
	COPY_BLOCK(fours, size, color_step, rest) \
	g_place = saved;

// Moves all pointers to the right: by a number of pixels in the picture, and of bytes in the surface.
#define FORWARD(pixels, bytes) \
	FROM += pixels; \
	FROM_2 += pixels; \
	ALPHA += pixels; \
	ALPHA_2 += pixels; \
	FROM_U += pixels / 2; \
	FROM_V += pixels / 2; \
	TO += bytes; \
	TO_2 += bytes;

// The same as `test`. Only for the compiler: `other` has no meaning at its place and leaves no code, but decides which values get
// registers first in the function below: `mode` before the plane's height, and from_y before from_x.
#define EITHER_WAY(other, test) (((other) || (test)) && (!(other) || (test)))

// Copies the blocks of 16x16 pixels that are marked in the mask, two neighbors at once where it can. What whole blocks do not
// cover at the right and at the bottom of the part is always copied (convert_picture). The parameters are those of
// BLOCKS_PARAMETERS in bink_lib.h, with `flags` in front of `alpha`, and the converters of the pixel format. The part should
// begin at multiples of 16, and with k_size_half_rows at a row that is a multiple of 32, because the mask is only asked for the
// place where a block begins. As in the original the edges at the right and at the bottom come from a wrong row with
// k_size_half_rows if from_y is not 0: it is halved here, and once more in convert_picture. The game always copies from row 0 on.
// @retail 0x3ea0f0
void __cdecl convert_blocks(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
	u32 width, u32 height, u32 plane_width, u32 plane_height, u32 flags, void *alpha, s_converter *converter)
{
	s_convert_place saved;
	u32 mode;                                       // k_size_.., out of `flags`
	u32 given_height, given_plane_width, given_plane_height;
	u32 mask_below;                                 // bytes from a row of the mask to the next one that belongs to the same blocks, or 0
	u32 width_factor;                               // pixels of the surface for one of the picture, in a row
	u32 edge_width;                                 // pixels at the right that whole blocks do not cover
	u32 block_bytes, marked, i;
	u32 mask_step, whole_width, rows;
	s32 given_pitch;
	// for one block (_16) and for two at once (_32): from the end of a row inside of them to the next row, on the surface (rest) and in the two
	// planes of color (color_step)
	s32 rest_16, rest_32;
	s32 pitch_16;                                   // `pitch` for one block; `pitch` itself is that for two
	s32 color_step_16, color_step_32;
	s32 row_step, color_row_step, to_step;          // from the end of a row of blocks to the next one: in the picture, in its colors, on the surface
	s32 last_x, last_y;                             // the last pixel of the part
	s32 at_x, at_y;
	u8 *swapped, *block_mask;

	// the sizes as they were given: convert_picture changes them once more
	given_height = height;
	given_plane_height = plane_height;
	given_plane_width = plane_width;
	given_pitch = pitch;
	// with every other row, 16 of them belong to two rows of the mask: mask_below is the way from the first of these to the second
	mode = flags & k_movie_size;
	if (mode == k_size_half_rows)
	{
		TAKE_EVERY_OTHER_ROW
		mask_below = mask_pitch;
		mask_pitch *= 2;
	}
	else
		mask_below = 0;
	g_place.surface = to;
	TO = to + x * converter->pixel_size + (s32)(given_pitch * y);
	if (EITHER_WAY(mode == k_size_half_rows || mode == k_size_as_it_is, mode == k_size_high_gaps || mode == k_size_wide_gaps))
		pitch *= 2;
	mask_step = mask_pitch - (width >> 4);
	// the converters are the same for both widths, but not the steps
	pitch_16 = pitch;
	convert_prepare(16, height, flags, converter, &pitch_16, &rest_16);
	convert_prepare(32, height, flags, converter, &pitch, &rest_32);
	if (mode == k_size_wide || mode == k_size_wide_gaps || mode == k_size_both)
		width_factor = 2;
	else
		width_factor = 1;
	block_bytes = converter->pixel_size * width_factor * 16;          // of a row of a block on the surface
	// where to read and write; the steps inside a block, and from the end of a row of blocks to the start of the next one
	FIND_FIRST_ROWS
	color_step_16 = (plane_width >> 1) - 8;
	color_step_32 = (plane_width >> 1) - 16;
	edge_width = width & 15;
	row_step = plane_width * 15 - width + edge_width;
	color_row_step = (plane_width >> 1) * 8 + ((width >> 1) & 7) - (width >> 1);
	to_step = (edge_width - width) * (block_bytes >> 4) + pitch * 15;
	FIND_COLOR_PLANES
	if (EITHER_WAY(from_y, flags & k_movie_show_alpha))
	{
		EXCHANGE_ALPHA
	}
	last_y = from_y + height - 1;
	last_x = width + from_x - 1;
	block_mask = mask + (from_y >> 4) * mask_pitch + (s32)from_x / 16;
	// one row of blocks after the other
	for (at_y = from_y; at_y + 15 <= last_y; at_y += 16)
	{
		for (at_x = from_x; at_x + 31 <= last_x; at_x += 32)
		{
			// two blocks. Bit 0: the left one changed, bit 1: the right one
			marked = (block_mask[0] != 0) + (block_mask[1] != 0) * 2;
			if (mask_below)
				marked |= (block_mask[mask_below] != 0) + (block_mask[mask_below + 1] != 0) * 2;
			switch (marked)
			{
			case 1:                // only the left one
				COPY_BLOCK_AND_RETURN(4, 16, color_step_16, rest_16)
				break;
			case 2:                // only the right one
				saved = g_place;
				FORWARD(16, block_bytes)
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				g_place = saved;
				break;
			case 3:                // both
				COPY_BLOCK_AND_RETURN(8, 32, color_step_32, rest_32)
				break;
			}
			FORWARD(32, block_bytes * 2)
			block_mask += 2;
		}
		// a single block at the end of the row
		if (at_x + 15 <= last_x)
		{
			marked = block_mask[0];
			if (mask_below)
				marked |= block_mask[mask_below];
			block_mask++;
			if (marked)
			{
				COPY_BLOCK_AND_RETURN(4, 16, color_step_16, rest_16)
			}
			FORWARD(16, block_bytes)
		}
		NEXT_TWO_ROWS(row_step, color_row_step, to_step)
		block_mask += mask_step;
	}
	// what is left at the right
	if (edge_width)
	{
		whole_width = width & ~15;
		convert_picture(to, x + whole_width * width_factor, y, given_pitch, (u8 *)planes, from_x + whole_width, from_y,
			width - whole_width, given_height, given_plane_width, given_plane_height, flags, (u8 *)alpha, converter);
	}
	// and at the bottom: `rows` of the picture were copied, and as many of the surface, or twice as many, are filled
	if (height & 15)
	{
		rows = multiply_divide(height & ~15, given_height, height);
		y += multiply_divide(rows, given_plane_width * pitch, given_pitch * plane_width);
		given_height -= rows;
		convert_picture(to, x, y, given_pitch, (u8 *)planes, from_x,
			from_y + rows, width, given_height, given_plane_width, given_plane_height, flags, (u8 *)alpha, converter);
	}
	if (g_movie_uses_mmx)
		__asm emms
}
