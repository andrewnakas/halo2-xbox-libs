// Direct3D, display driver: the address and colours of the picture being shown, choice of the video mode.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"

struct s_video_mode { dword flags; word width, height; dword mode; };

extern const s_video_mode data_4043e0[185];

void s_miniport::function_3ff548(dword address)
{
	s_registers *registers = this->registers;
	dword second_field = field_1d0 == 0;
	if (field_1b8 == 0)
	{
		if ((field_1b4 & 0x1000000) && (display_mode & 0xc0000000) != 0x80000000 && second_field)
			address -= display_pitch >> 1;
		else if ((display_mode & 0xc0000000) == 0x80000000 && (field_1b4 & 0x200000) && second_field)
			address -= display_pitch;
		REGISTER(registers, 0x600800) = address;
	}
}

void s_miniport::function_3ff5c6(const byte *gamma)
{
	s_registers *registers = this->registers;
	REGISTER8(registers, 0x6813c8) = 0;
	for (dword i = 0; i < 256; i++)
	{
		if (!(i & 7))
			REGISTER(registers, 0x3240);
		REGISTER8(registers, 0x6813c9) = gamma[i];
		REGISTER8(registers, 0x6813c9) = gamma[i + 0x100];
		REGISTER8(registers, 0x6813c9) = gamma[i + 0x200];
	}
}

dword __stdcall function_3ff619()
{
	if (data_40748c == 0)
		AvSendTVEncoderOption(0, 6, 0, &data_40748c);
	return data_40748c;
}

const s_video_mode *__stdcall function_3ff638()
{
	dword settings = function_3ff619();
	dword region = settings & 0xff00;
	dword cable = settings & 0xff;
	const s_video_mode *mode;
	dword i;
	for (i = 0; i < 185; i++)
	{
		mode = &data_4043e0[i];
		if ((mode->flags & 0xff00) == region)
			break;
	}
	for (; i < 185; i++)
	{
		mode = &data_4043e0[i];
		dword wanted = mode->flags & 0xff;
		if (wanted == 0 || wanted == cable)
			break;
	}
	return mode;
}

__forceinline void start_timer(s_miniport *miniport, dword interval)
{
	s_registers *registers = miniport->registers;
	miniport->field_820 = interval;
	dword high = REGISTER(registers, 0x9410);
	dword low = REGISTER(registers, 0x9400);
	high = REGISTER(registers, 0x9410);
	qword time = ((qword)high << 32 | low) + interval;
	miniport->field_828 = time;
	miniport->function_3fe98d(time, 1);
}

#define SAME_BIT(a, b) (!((~(a) ^ ~(b)) & 1))

HRESULT s_miniport::function_3ff6b1(dword width, dword height, dword refresh, dword flags, dword format, dword pitch)
{
	format = function_3fd780(format);
	const s_video_mode *mode = function_3ff638();
	dword settings = function_3ff619();
	dword first = mode->flags & 0xff;
	dword wide = 0;
	dword cable = settings & 0xff;
	dword interlace = flags & 0x60;
	dword rate = settings & 0xc00000;
	if (flags & 0x80)
		interlace &= ~0x20;
	if (cable == 4)
		wide = settings & 0xe0000;
	if (refresh == 50)
	{
		if ((flags & 0x200) && (settings & 0x400000))
			start_timer(this, 0x1312d00);
		rate = 0x800000;
	}
	else if (refresh == 60)
	{
		if ((flags & 0x200) && (rate & 0x800000))
		{
			start_timer(this, 0xfe9156);
			rate = 0x800000;
		}
		else
			rate = 0x400000;
	}
	dword video = 0;
	if (cable != 0)
	{
		for (;; mode++)
		{
			if ((mode->flags & 0xff) != first)
				return 0x80004005;
			if (cable == 4 && !(wide & mode->flags) && (mode->flags & 0xe0000))
				continue;
			if (mode->width != width || mode->height != height)
				continue;
			if (!SAME_BIT(mode->flags >> 16, flags >> 4) || !SAME_BIT(mode->flags >> 24, flags >> 7) || !SAME_BIT(mode->flags >> 25, flags >> 8))
				continue;
			if (!(rate & mode->flags))
				continue;
			if (interlace != 0 && !((interlace & 0x20) && (mode->flags & 0x200000)) && !((interlace & 0x40) && !(mode->flags & 0x200000)))
				continue;
			break;
		}
		video = mode->mode;
		if (video == 0)
			return 0x80004005;
		if (!(settings & rate))
			video = 0;
		if (cable != 4 || !(((const byte *)&mode->flags)[2] & 6))
		{
			if ((flags & 0x10) && !(settings & 0x10000))
				video = 0;
		}
		if (video == 0)
			return 0x80004005;
	}
	display_format = format;
	display_pitch = pitch;
	display_mode = video;
	gamma_pending[gamma_index] = 1;
	field_1b8 = 1;
	field_1b4 = mode->flags;
	return 0;
}
