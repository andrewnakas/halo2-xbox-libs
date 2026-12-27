// The driver: the address of the picture on the screen, the gamma table, and the choice of the video mode. Begin with
// s_miniport::choose_video_mode; s_miniport::show_picture is called at the retrace.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"

struct s_video_mode { dword flags; word width, height; dword mode; };

#define VIDEO_MODES 185
extern const s_video_mode g_video_modes[VIDEO_MODES];

// Tells the display where the picture is; for the second half picture one line higher.
// @retail 0x3ff548
void s_miniport::show_picture(dword address)
{
	s_registers *registers = this->registers;
	dword second_field = first_field == 0;
	if (mode_pending == 0)
	{
		if ((mode_flags & MODE_FIELDS) && (display_mode & DISPLAY_KIND) != DISPLAY_HIGH_DEFINITION && second_field)
			address -= display_pitch >> 1;      // the display has half the pitch then, see d3d_switch_display_mode
		else if ((display_mode & DISPLAY_KIND) == DISPLAY_HIGH_DEFINITION && (mode_flags & MODE_INTERLACED) && second_field)
			address -= display_pitch;
		REGISTER(registers, NV_PCRTC_START) = address;
	}
}

// Loads a gamma table into the display.
// @retail 0x3ff5c6
void s_miniport::load_gamma(const byte *gamma)
{
	s_registers *registers = this->registers;
	REGISTER8(registers, NV_PRMDIO_WRITE_MODE_ADDRESS) = 0;
	for (dword i = 0; i < 256; i++)
	{
		if (!(i & 7))      // reads any register, only for the time it takes
			REGISTER(registers, NV_PFIFO_CACHE1_DMA_PUT);
		REGISTER8(registers, NV_PRMDIO_PALETTE_DATA) = gamma[i];
		REGISTER8(registers, NV_PRMDIO_PALETTE_DATA) = gamma[i + 256];
		REGISTER8(registers, NV_PRMDIO_PALETTE_DATA) = gamma[i + 512];
	}
}

// Returns what the kernel says about cable, region and allowed modes. Asks only once.
// @retail 0x3ff619
dword __stdcall d3d_video_settings()
{
	if (g_video_settings == 0)
		AvSendTVEncoderOption(0, ENCODER_SETTINGS, 0, &g_video_settings);
	return g_video_settings;
}

// Finds the first mode for the console's region and cable in the list.
// @retail 0x3ff638
const s_video_mode *__stdcall d3d_first_video_mode()
{
	dword settings = d3d_video_settings();
	dword region = settings & MODE_REGION;
	dword cable = settings & MODE_CABLE;
	const s_video_mode *mode;
	dword i;
	for (i = 0; i < VIDEO_MODES; i++)
	{
		mode = &g_video_modes[i];
		if ((mode->flags & MODE_REGION) == region)
			break;
	}
	for (; i < VIDEO_MODES; i++)
	{
		mode = &g_video_modes[i];
		dword wanted = mode->flags & MODE_CABLE;
		if (wanted == AV_PACK_NONE || wanted == cable)
			break;
	}
	return mode;
}

// lets the timer count the retraces; `interval` in nanoseconds
__forceinline void start_timer(s_miniport *miniport, dword interval)
{
	s_registers *registers = miniport->registers;
	miniport->retrace_interval = interval;
	miniport->next_retrace_time = chip_time(registers) + interval;
	miniport->set_alarm(miniport->next_retrace_time, 1);
}

#define INTERVAL_50_HERTZ 20000000
#define INTERVAL_60_HERTZ 16683350            // 59.94 hertz

// whether the lowest bits are equal; written in this way only for the compiler
#define SAME_BIT(a, b) (!((~(a) ^ ~(b)) & 1))

// Finds the mode that fits the title's wishes and keeps it for the next swap, which switches to it. Returns E_FAIL if there is
// none that the console's settings allow. `pitch` is that of the pictures.
// @retail 0x3ff6b1
HRESULT s_miniport::choose_video_mode(dword width, dword height, dword refresh, dword flags, dword format, dword pitch)
{
	format = d3d_linear_format(format);
	const s_video_mode *mode = d3d_first_video_mode();
	dword settings = d3d_video_settings();
	dword first = mode->flags & MODE_CABLE;
	dword high = 0;
	dword cable = settings & MODE_CABLE;
	dword rate = settings & (MODE_50_HERTZ | MODE_60_HERTZ);
	dword interlace = flags & (SHOW_INTERLACED | SHOW_PROGRESSIVE);
	if (flags & SHOW_FIELDS)
		interlace &= ~SHOW_INTERLACED;
	if (cable == AV_PACK_HDTV)
		high = settings & MODE_HIGH_DEFINITION;
	switch (refresh)
	{
	case 50:
		if ((flags & SHOW_EMULATE_REFRESH) && (rate & MODE_60_HERTZ))
		{
			start_timer(this, INTERVAL_50_HERTZ);
			rate = MODE_60_HERTZ;
		}
		else
			rate = MODE_50_HERTZ;
		break;
	case 60:
		if ((flags & SHOW_EMULATE_REFRESH) && (rate & MODE_50_HERTZ))
		{
			start_timer(this, INTERVAL_60_HERTZ);
			rate = MODE_50_HERTZ;
		}
		else
			rate = MODE_60_HERTZ;
		break;
	}
	dword video = 0;
	if (cable != 0)
	{
		for (; (mode->flags & MODE_CABLE) == first; mode++)
		{
			if (cable == AV_PACK_HDTV && !(high & mode->flags) && (mode->flags & MODE_HIGH_DEFINITION))
				continue;
			if (mode->width != width || mode->height != height)
				continue;
			// MODE_WIDE and SHOW_WIDE, MODE_FIELDS and SHOW_FIELDS, MODE_PIXEL_CLOCK and SHOW_PIXEL_CLOCK
			if (!SAME_BIT(mode->flags >> 16, flags >> 4) || !SAME_BIT(mode->flags >> 24, flags >> 7) || !SAME_BIT(mode->flags >> 25, flags >> 8))
				continue;
			if (!(rate & mode->flags))
				continue;
			if (interlace != 0 && !((interlace & SHOW_INTERLACED) && (mode->flags & MODE_INTERLACED)) && !((interlace & SHOW_PROGRESSIVE)
				&& !(mode->flags & MODE_INTERLACED)))
				continue;
			goto found;
		}
		return ERROR_FAIL;
found:
		video = mode->mode;
		if (video == 0)
			return ERROR_FAIL;
		if (!(settings & rate))
			video = 0;
		if (!(cable == AV_PACK_HDTV && (mode->flags & MODE_ALWAYS_WIDE)) && (flags & SHOW_WIDE) && !(settings & MODE_WIDE))
			video = 0;
		if (video == 0)
			return ERROR_FAIL;
	}
	display_format = format;
	display_pitch = pitch;
	display_mode = video;
	gamma_pending[gamma_index] = 1;
	mode_flags = mode->flags;
	mode_pending = 1;
	return 0;
}
