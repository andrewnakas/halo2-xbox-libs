// The movie player's copy of a picture to a surface: chooses the converters for the surface's format, copies whole pictures or only
// the changed blocks, and finds out by measuring which of two ways is the faster one.
// @flags /O2
#define PIXEL u32
#include "convert_body.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
void __cdecl function_372030(u32 flags);

extern s32 data_5637dc;            // use MMX

typedef void (__stdcall *convert_fast)(u32 count);

static u32 data_57a058;            // bytes of the row buffer
static u8 *data_57a05c;            // the row buffer
static u8 *data_57a060;            // its second row
static s32 data_57a048;            // the processor has a time stamp counter; 0 = not tested, -1 = no
static s32 data_57a04c;            // red and blue are swapped

static u32 data_484afc;            // the fast converter does 1 << shift pixels at a time
static convert_fast data_484b00;   // for a row that starts with an odd pixel
static convert_fast data_484b04;   // the same, called by the ones that double the height
static u32 data_484b08;
static convert_fast data_484b0c;   // the way that is measured now
static convert_rows data_484b10;   // two rows, any number of pixels
static convert_fast data_484b14;
static convert_fast data_484b18;
static u32 data_484b1c;            // time
static s32 data_484b20;            // measuring
static u32 *data_484b24;           // what was measured for the start of the rows
static convert_fast data_484b28;
static u32 data_484b2c;
static convert_row data_484b30;    // one row
static u32 *data_484b34;           // what was measured for the two ways to double the height

static __inline void start_time(u32 *time)
{
	__asm
	{
		mov ecx, [time]
		rdtsc
		mov [ecx], eax
	}
}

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

// a * b / c with 64 bits between
static __inline u32 scale(u32 a, u32 b, u32 c)
{
	__asm
	{
		mov eax, [a]
		mov ecx, [b]
		mul ecx
		mov ecx, [c]
		div ecx
	}
}

static void need_rows_3e9250(u32 size)
{
	size = (size + 31) & ~31;
	if (size * 2 > data_57a058)
	{
		if (data_57a05c != 0)
		{
			function_36d420(data_57a05c);
			data_57a05c = 0;
		}
		data_57a05c = (u8 *)function_36d3b0(size * 2);
		data_57a058 = size * 2;
	}
	data_57a060 = data_57a05c + size;
}

void __stdcall function_3e92a0(void)
{
	if (data_57a05c != 0)
	{
		function_36d420(data_57a05c);
		data_57a05c = 0;
		data_57a058 = 0;
	}
}

// doubles the height by converting everything twice
#define CONVERT_TWICE(name, convert) \
static void __stdcall name(u32 count) \
{ \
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
	TO_2 = to_2 + size; \
}

CONVERT_TWICE(convert_twice_3e92d0, data_484b14)
CONVERT_TWICE(convert_twice_3e93a0, data_484b04)

// doubles the height by copying the converted rows
#define CONVERT_AND_COPY(name, convert) \
static void __stdcall name(u32 count) \
{ \
	u8 *to = TO; \
	u8 *to_2 = TO_2; \
	u32 size; \
\
	TO = data_57a05c; \
	TO_2 = data_57a060; \
	convert(count); \
	size = TO - data_57a05c; \
	memcpy(to, data_57a05c, size); \
	memcpy(to + PITCH, data_57a05c, size); \
	memcpy(to_2, data_57a060, size); \
	memcpy(to_2 + PITCH, data_57a060, size); \
	TO = to + size; \
	TO_2 = to_2 + size; \
}

CONVERT_AND_COPY(convert_and_copy_3e9470, data_484b14)
CONVERT_AND_COPY(convert_and_copy_3e9530, data_484b04)

// compares the time of the two ways; the one that wins often enough is used from then on
static void compare_3e95f0(u32 time)
{
	u32 state = *data_484b34;
	u32 wins, other;

	if (!(state & 2))
	{
		wins = (state >> 2) & 63;
		other = state >> 8;
		if (time < other)
		{
			if (wins == 0)
			{
				*data_484b34 = 3;
				data_484b20 = 0;
				data_484b28 = convert_and_copy_3e9470;
				data_484b00 = convert_and_copy_3e9530;
			}
			else
			{
				*data_484b34 = (((wins - 1) & 63) << 2) | 2;
				data_484b0c = convert_twice_3e92d0;
				data_484b18 = convert_twice_3e93a0;
			}
		}
		else
		{
			if (wins == 63)
			{
				*data_484b34 = 1;
				data_484b20 = 0;
				data_484b28 = convert_twice_3e92d0;
				data_484b00 = convert_twice_3e93a0;
			}
			else
			{
				*data_484b34 = (((wins + 1) & 63) << 2) | 2;
				data_484b0c = convert_twice_3e92d0;
				data_484b18 = convert_twice_3e93a0;
			}
		}
	}
	else
	{
		*data_484b34 = (state & 0xfd) | (time << 8);
		data_484b0c = convert_and_copy_3e9470;
		data_484b18 = convert_and_copy_3e9530;
	}
}

static void __stdcall measure_3e96d0(u32 count)
{
	u32 time;

	start_time(&time);
	data_484b0c(count);
	stop_time(&time);
	compare_3e95f0(time);
}

static void __stdcall measure_3e9710(u32 count)
{
	u32 time;

	start_time(&time);
	data_484b18(count);
	stop_time(&time);
	compare_3e95f0(time);
}

static void choose_3e9750(u32 *times, u32 height)
{
	if (data_57a048 != 1)
	{
		data_484b28 = convert_and_copy_3e9470;
		data_484b00 = convert_and_copy_3e9530;
	}
	else if ((*times & 1) && *times <= 0x2000)
	{
		*times += height * 4;
		if (*times & 2)
		{
			data_484b28 = convert_and_copy_3e9470;
			data_484b00 = convert_and_copy_3e9530;
		}
		else
		{
			data_484b28 = convert_twice_3e92d0;
			data_484b00 = convert_twice_3e93a0;
		}
	}
	else
	{
		data_484b28 = measure_3e96d0;
		data_484b00 = measure_3e9710;
		data_484b34 = times;
		*times = 0x82;
		data_484b0c = convert_twice_3e92d0;
		data_484b18 = convert_twice_3e93a0;
		data_484b20 = 1;
	}
}

// the eight tables of colour differences: red, green, green, blue, and all of them again with the value in both halves
#define TABLE(number) (data_578018 + (number) * 256)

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

static __inline u32 most(u32 a, u32 b)
{
	return a > b ? a : b;
}

// sets up the converters for rows of `width` pixels; *rest: what is left of the surface's row behind them
static void prepare_3e97e0(u32 width, u32 height, u32 flags, s_converter *converter, s32 *pitch, s32 *rest)
{
	u32 mode;
	s32 again;

	data_484b20 = 0;
	PITCH = *pitch;
	if (flags & 0x10000)
	{
		if (data_57a04c != 1)
		{
			data_57a04c = 1;
			swap_tables(TABLE(0), TABLE(3));
			swap_tables(TABLE(2), TABLE(1));
			swap_tables(TABLE(4), TABLE(7));
			swap_tables(TABLE(6), TABLE(5));
		}
	}
	else if (data_57a04c != 0)
	{
		data_57a04c = 0;
		swap_tables(TABLE(0), TABLE(3));
		swap_tables(TABLE(2), TABLE(1));
	}
	do
	{
		again = 0;
		function_372030(flags);
	} while (again);
	if (data_5637dc)
	{
		mode = flags & 0x70000000;
		if (mode == 0x10000000)
		{
			need_rows_3e9250(converter->pixel_size * width);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width;
			if (flags & 0x20000)
			{
				data_484b24 = &converter->times[11];
				choose_3e9750(&converter->times[3], height);
				data_484b30 = converter->twice_high.gray_row;
				data_484b10 = converter->twice_high.gray_rows;
				data_484b14 = converter->gray.convert;
				data_484b04 = converter->gray.convert;
				data_484afc = converter->gray.shift;
			}
			else
			{
				data_484b24 = &converter->times[9];
				choose_3e9750(&converter->times[1], height);
				data_484b30 = converter->twice_high.color_row;
				data_484b10 = converter->twice_high.color_rows;
				data_484b14 = converter->color.convert;
				data_484b04 = converter->color_smooth.convert;
				data_484afc = most(converter->color.shift, converter->color_smooth.shift);
			}
		}
		else if (mode == 0x30000000 || mode == 0x50000000)
		{
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & 0x20000)
			{
				data_484b24 = &converter->times[15];
				data_484b30 = converter->twice_wide.gray_row;
				data_484b10 = converter->twice_wide.gray_rows;
				data_484b28 = converter->wide_gray.convert;
				data_484b00 = converter->wide_gray.convert;
				data_484afc = converter->wide_gray.shift;
			}
			else
			{
				data_484b24 = &converter->times[13];
				data_484b30 = converter->twice_wide.color_row;
				data_484b10 = converter->twice_wide.color_rows;
				data_484b28 = converter->wide.convert;
				data_484b00 = converter->wide_smooth.convert;
				data_484afc = most(converter->wide.shift, converter->wide_smooth.shift);
			}
		}
		else if (mode == 0x40000000)
		{
			need_rows_3e9250(converter->pixel_size * width * 2);
			*pitch *= 2;
			*rest = *pitch - converter->pixel_size * width * 2;
			if (flags & 0x20000)
			{
				data_484b24 = &converter->times[15];
				choose_3e9750(&converter->times[7], height);
				data_484b30 = converter->twice_both.gray_row;
				data_484b10 = converter->twice_both.gray_rows;
				data_484b14 = converter->wide_gray.convert;
				data_484b04 = converter->wide_gray.convert;
				data_484afc = converter->wide_gray.shift;
			}
			else
			{
				data_484b24 = &converter->times[13];
				choose_3e9750(&converter->times[5], height);
				data_484b30 = converter->twice_both.color_row;
				data_484b10 = converter->twice_both.color_rows;
				data_484b14 = converter->wide.convert;
				data_484b04 = converter->wide_smooth.convert;
				data_484afc = most(converter->wide.shift, converter->wide_smooth.shift);
			}
		}
		else
		{
			*rest = *pitch - converter->pixel_size * width;
			if (flags & 0x20000)
			{
				data_484b24 = &converter->times[11];
				data_484b30 = converter->plain.gray_row;
				data_484b10 = converter->plain.gray_rows;
				data_484b28 = converter->gray.convert;
				data_484b00 = converter->gray.convert;
				data_484afc = converter->gray.shift;
			}
			else
			{
				data_484b24 = &converter->times[9];
				data_484b30 = converter->plain.color_row;
				data_484b10 = converter->plain.color_rows;
				data_484b28 = converter->color.convert;
				data_484b00 = converter->color_smooth.convert;
				data_484afc = most(converter->color.shift, converter->color_smooth.shift);
			}
		}
	}
	data_484b08 = 1 << data_484afc;
	data_484b2c = data_484b08 - 1;
}

// the same comparison for the pixels in front of the fast converter: up to an even one, or up to an aligned address
static void compare_start_3e9be0(void)
{
	u32 state = *data_484b24;
	u32 wins;

	if (state & 4)
	{
		stop_time(&data_484b1c);
		if (state & 2)
		{
			wins = (state >> 3) & 31;
			if (data_484b1c < state >> 8)
			{
				if (wins == 0)
					*data_484b24 = 3;
				else
					*data_484b24 = ((wins - 1) & 31) << 3;
			}
			else
			{
				if (wins == 31)
					*data_484b24 = 1;
				else
					*data_484b24 = ((wins + 1) & 31) << 3;
			}
		}
		else
			*data_484b24 = (data_484b1c << 8) | (state & 0xfd) | 2;
	}
}

static void copy_picture_3e9c70(u8 *to, u32 x, u32 y, s32 pitch, u8 *planes, u32 from_x, s32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, u8 *alpha, s_converter *converter)
{
	u8 *swapped;
	u32 mode, state, start, odd, even, part, at, left;
	s32 row_y, last, step, color_step, rest, row;

	mode = flags & 0x70000000;
	row = pitch;
	if (mode == 0x60000000)
	{
		from_y = (u32)from_y >> 1;
		height >>= 1;
		plane_height >>= 1;
		pitch *= 2;
		plane_width *= 2;
	}
	data_577ff0.surface = to;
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
	if (mode == 0x20000000 || mode == 0x50000000)
		pitch *= 2;
	prepare_3e97e0(width, height, flags, converter, &pitch, &rest);
	TO_2 = TO + pitch;
	FROM = planes + from_y * plane_width + from_x;
	FROM_2 = FROM + plane_width;
	ALPHA = alpha + from_y * plane_width + from_x;
	ALPHA_2 = ALPHA + plane_width;
	step = plane_width - width;
	color_step = (plane_width >> 1) - (width >> 1);
	if ((width & 1) && (from_x & 1))
		color_step--;
	if (flags & 0x10000)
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
	if (flags & 0x800)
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
	if ((row_y & 1) && row_y <= last)
	{
		data_484b30(from_x, width);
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
	start = -(s32)x & 3;
	if (start > width)
		start = width;
	odd = from_x & 1;
	if (odd > width)
		odd = width;
	state = *data_484b24;
	if (state & 1)
	{
		if (state > 0x2000)
			*data_484b24 = 0x80;
		else
			*data_484b24 = state + height * 4;
	}
	else if (state == 0)
		*data_484b24 = 0x80;
	for (; row_y < last; row_y += 2)
	{
		at = from_x;
		left = width;
		state = *data_484b24;
		if (data_484b20 == 0 && start != odd)
		{
			if (data_57a048 != 1)
			{
				part = start;
				goto chosen;
			}
			if (!(state & 1))
			{
				*data_484b24 = state | 4;
				start_time(&data_484b1c);
			}
		}
		part = state & 2 ? odd : start;
chosen:
		if (part != 0)
		{
			at = data_484b10(part, from_x);
			left -= part;
		}
		even = left;
		left = (left >> 2) & (~data_484b2c >> 2);
		even -= left << 2;
		if (left != 0)
		{
			if (at & 1)
				data_484b00(left);
			else
				data_484b28(left);
		}
		if (even != 0)
			data_484b10(even, at + left * 4);
		compare_start_3e9be0();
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
		data_484b30(from_x, width);
	if (data_5637dc)
		__asm emms
}

// eight times two rows of a block, or of two blocks side by side
#define COPY_BLOCK(count, size, color_step, rest) \
	for (i = 0; i < 8; i++) \
	{ \
		data_484b28(count); \
		FROM = FROM_2 + plane_width - (size); \
		FROM_2 = FROM + plane_width; \
		ALPHA = ALPHA_2 + plane_width - (size); \
		ALPHA_2 = ALPHA + plane_width; \
		FROM_U += color_step; \
		FROM_V += color_step; \
		TO = TO_2 + rest; \
		TO_2 = TO + pitch; \
	}

#define FORWARD(pixels, bytes) \
	FROM += pixels; \
	FROM_2 += pixels; \
	ALPHA += pixels; \
	ALPHA_2 += pixels; \
	FROM_U += pixels / 2; \
	FROM_V += pixels / 2; \
	TO += bytes; \
	TO_2 += bytes;

// the same test in both arms of another one; no code is left of the other one, but it is what decides the registers of the function
// below: `mode` before the plane's height, and the row before the column
#define EITHER_WAY(other, test) (((other) || (test)) && (!(other) || (test)))

void __cdecl function_3ea0f0(u8 *to, u32 x, u32 y, s32 pitch, u8 *mask, u32 mask_pitch, void *planes, u32 from_x, u32 from_y,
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
	mode = flags & 0x70000000;
	if (mode == 0x60000000)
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
	data_577ff0.surface = to;
	TO = to + x * converter->pixel_size + old_pitch * y;
	if (EITHER_WAY(mode == 0x60000000 || mode == 0x70000000, mode == 0x20000000 || mode == 0x50000000))
		pitch *= 2;
	mask_step = mask_pitch - (width >> 4);
	pitch_16 = pitch;
	prepare_3e97e0(16, height, flags, converter, &pitch_16, &rest_16);
	prepare_3e97e0(32, height, flags, converter, &pitch, &rest_32);
	if (mode == 0x30000000 || mode == 0x50000000 || mode == 0x40000000)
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
	if (flags & 0x10000)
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
	if (EITHER_WAY(from_y, flags & 0x800))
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
			case 1:
				saved = data_577ff0;
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				data_577ff0 = saved;
				break;
			case 2:
				saved = data_577ff0;
				FORWARD(16, block)
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				data_577ff0 = saved;
				break;
			case 3:
				saved = data_577ff0;
				COPY_BLOCK(8, 32, color_step_32, rest_32)
				data_577ff0 = saved;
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
				saved = data_577ff0;
				COPY_BLOCK(4, 16, color_step_16, rest_16)
				data_577ff0 = saved;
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
	if (edge)
	{
		whole = width & ~15;
		copy_picture_3e9c70(to, x + whole * times, y, old_pitch, (u8 *)planes, from_x + whole, from_y, width - whole, old_height,
			old_plane_width, old_plane_height, flags, (u8 *)alpha, converter);
	}
	if (height & 15)
	{
		rows = scale(height & ~15, old_height, height);
		y += scale(rows, old_plane_width * pitch, old_pitch * plane_width);
		old_height -= rows;
		copy_picture_3e9c70(to, x, y, old_pitch, (u8 *)planes, from_x,
			from_y + rows, width, old_height, old_plane_width, old_plane_height, flags, (u8 *)alpha, converter);
	}
	if (data_5637dc)
		__asm emms
}

// ---- the tables of the converters

static s32 data_57a064;            // the tables of colour differences and of gray are filled
static s32 data_57a054;            // the tables for 32 bits are filled
static u32 data_57a050 = 0xffffffff;   // the 16-bit format that the tables are filled for

static u32 data_466db0[2] = { 0, 0 };  // what the converters multiply and mask with, twice each
static u32 data_466db8[2] = { 0, 0 };
static u32 data_466dc0[2] = { 0, 0 };

// place of the parts of a 16-bit pixel: position, and the bits that are lost
static u32 data_57a018[2];         // blue
static u32 data_57a020[2];         // green
static u32 data_57a028[2];         // red
static u32 data_57a030[2];         // blue
static u32 data_57a038[2];         // green
static u32 data_57a040[2];         // red

static s32 data_570f40[256];       // brightness, times four
static u32 data_571760[768 + 4];   // a part of the pixel for -256..511, limited to what the format can hold
static u32 data_572370[768 + 4];
static u32 data_572f80[768];
static u32 data_574fc0[768 + 4];   // the same for two pixels
static u32 data_575bd0[768 + 4];
static u32 data_5767e0[768];
static u32 data_5743b0[768];       // 32 bits
static u32 data_5777f0[256];       // gray, two pixels of 16 bits

#define LEVEL(i) (((i) - 16) * 32173 / 32768)

static void test_clock_3eaab0(void)
{
	data_57a048 = -1;
	__try
	{
		__asm rdtsc
		data_57a048 = 1;
	}
	__except (1)
	{
		data_57a048 = -1;
	}
}

#define FORMAT(blue_lost, green_lost, green_at, red_lost, red_at, a, b, c) \
	data_57a030[0] = blue_lost; \
	data_57a018[0] = 0; \
	data_57a038[0] = green_lost; \
	data_57a020[0] = green_at; \
	data_57a040[0] = red_lost; \
	data_57a028[0] = red_at; \
	data_466db8[0] = b; \
	data_466db8[1] = b; \
	data_466dc0[0] = c; \
	data_466dc0[1] = c; \
	data_466db0[0] = a; \
	data_466db0[1] = a;

#define FILL(table, value) \
	for (i = 0; i < 256; i++) \
		(table)[i] = value;

void __stdcall function_3eab30(u32 surface)
{
	s32 i, y, red, green, blue;

	if (data_57a048 == 0)
		test_clock_3eaab0();
	switch (surface)
	{
	case 8:
	case 9:
		FORMAT(3, 3, 5, 3, 10, 0x4210421, 0x25422542, 0x7fe07fe0)
		break;
	case 10:
		FORMAT(3, 2, 5, 3, 11, 0x8410841, 0x25422542, 0x7fe07fe0)
		break;
	case 7:
		FORMAT(4, 4, 4, 4, 8, 0x1110111, 0x12a112a1, 0x7ff07ff0)
		break;
	case 12:
		FORMAT(2, 2, 6, 4, 12, 0x11041104, 0x12a112a1, 0x7ff07ff0)
		break;
	case 11:
		FORMAT(2, 3, 6, 3, 11, 0x8420842, 0x25422542, 0x7fe07fe0)
		break;
	default:
		data_57a030[0] = 0;
		data_57a018[0] = 0;
		data_57a038[0] = 0;
		data_57a020[0] = 0;
		data_57a040[0] = 0;
		data_57a028[0] = 0;
		break;
	}
	if (data_57a030[0] != 0)
	{
		if (data_57a050 != surface)
		{
			if (data_57a050 == -1)
			{
				for (i = 0; i <= 16; i++)
					data_570f40[i] = 0;
				for (i = 17; i <= 234; i++)
					data_570f40[i] = LEVEL(i) * 4;
				for (i = 235; i < 256; i++)
					data_570f40[i] = 255 * 4;
			}
			FILL(data_571760, 0)
			FILL(data_571760 + 256, i >> data_57a030[0])
			blue = (1 << (8 - data_57a030[0])) - 1;
			FILL(data_571760 + 512, blue)
			FILL(data_572370, 0)
			FILL(data_572370 + 256, (i >> data_57a038[0]) << data_57a020[0])
			green = ((1 << (8 - data_57a038[0])) - 1) << data_57a020[0];
			FILL(data_572370 + 512, green)
			FILL(data_572f80, 0)
			FILL(data_572f80 + 256, (i >> data_57a040[0]) << data_57a028[0])
			red = ((1 << (8 - data_57a040[0])) - 1) << data_57a028[0];
			FILL(data_572f80 + 512, red)
			FILL(data_574fc0, 0)
			FILL(data_574fc0 + 256, (i >> data_57a030[0]) * 0x10001)
			blue *= 0x10001;
			FILL(data_574fc0 + 512, blue)
			FILL(data_575bd0, 0)
			FILL(data_575bd0 + 256, ((i >> data_57a038[0]) << data_57a020[0]) * 0x10001)
			green *= 0x10001;
			FILL(data_575bd0 + 512, green)
			FILL(data_5767e0, 0)
			FILL(data_5767e0 + 256, ((i >> data_57a040[0]) << data_57a028[0]) * 0x10001)
			red *= 0x10001;
			FILL(data_5767e0 + 512, red)
			data_57a050 = surface;
		}
	}
	else
	{
		if (data_57a054 != 1)
		{
			for (i = 0; i < 256; i++)
			{
				y = i <= 16 ? 0 : i >= 235 ? 255 : LEVEL(i);
				data_573fa0[i] = &data_5743b0[256 + y];
				data_5743b0[i] = 0;
				data_5743b0[256 + i] = i;
				data_5743b0[512 + i] = 255;
				data_577bf0[i] = (((y << 8) | y) << 8) | y;
			}
			data_57a054 = 1;
		}
	}
	if (!data_57a064)
	{
		for (i = 0; i < 256; i++)
			TABLE(1)[i] = (128 - i) * 26635 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(2)[i] = (128 - i) * 12804 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(3)[i] = (i - 128) * 52253 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(0)[i] = (i - 128) * 66084 / 32768;
		for (i = 0; i < 256; i++)
			TABLE(5)[i] = (TABLE(1)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(6)[i] = (TABLE(2)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(7)[i] = (TABLE(3)[i] & 0xffff) * 0x10001;
		for (i = 0; i < 256; i++)
			TABLE(4)[i] = (TABLE(0)[i] & 0xffff) * 0x10001;
		for (i = 0; i <= 16; i++)
			data_5773f0[i] = 0;
		for (i = 17; i <= 234; i++)
		{
			y = LEVEL(i);
			data_5773f0[i] = ((y >> data_57a040[0]) << data_57a028[0]) | ((y >> data_57a038[0]) << data_57a020[0]) | (y >> data_57a030[0]);
		}
		for (i = 235; i < 256; i++)
			data_5773f0[i] = 255;
		for (i = 0; i < 256; i++)
		{
			y = data_5773f0[i];
			data_5777f0[i] = (y << 16) | y;
		}
		data_57a064 = 1;
	}
}
