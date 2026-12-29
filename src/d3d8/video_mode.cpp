// The driver: the address of the picture on the screen, the gamma table, and the choice of the video mode. Begin with
// s_miniport::choose_video_mode; s_miniport::show_picture is called at the retrace.
// @flags /O1 /Oi /Ob1 /Gz
#include "d3d8_miniport.h"
#include "layout_checks.h"

struct s_video_mode { dword flags; word width, height; dword mode; };
CHECK_SIZE(s_video_mode, 0xc);

#define k_video_modes 185
extern const s_video_mode g_video_modes[k_video_modes];

// Tells the display where the picture is, but not while a new mode waits for its first picture. In modes with half pictures the second one begins one
// line higher.
// @retail 0x3ff548
void s_miniport::show_picture(dword address)
{
	s_registers *registers = this->registers;
	dword second_field = first_field == 0;
	if (mode_pending == 0)
	{
		if ((mode_flags & k_mode_fields) && (display_mode & k_display_kind) != k_display_high_definition && second_field)
			address -= display_pitch >> 1;      // the display has half the pitch then, see d3d_switch_display_mode
		else if ((display_mode & k_display_kind) == k_display_high_definition && (mode_flags & k_mode_interlaced) && second_field)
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

// Returns what the kernel says about cable, region and allowed modes. Asks only until there is an answer that is not 0.
// @retail 0x3ff619
dword __stdcall d3d_video_settings()
{
	if (g_video_settings == 0)
		AvSendTVEncoderOption(0, k_encoder_settings, 0, &g_video_settings);
	return g_video_settings;
}

// Finds where the modes for the console begin in the list: the first one for its region, and from there on the first one for its cable or for none.
// The list is sorted by region, so the second search does not look at the region again. If there is none, returns the last entry of the list, whose
// mode is 0.
// @retail 0x3ff638
const s_video_mode *__stdcall d3d_first_video_mode()
{
	dword settings = d3d_video_settings();
	dword region = settings & k_mode_region;
	dword cable = settings & k_mode_cable;
	const s_video_mode *mode;
	dword i;
	for (i = 0; i < k_video_modes; i++)
	{
		mode = &g_video_modes[i];
		if ((mode->flags & k_mode_region) == region)
			break;
	}
	for (; i < k_video_modes; i++)
	{
		mode = &g_video_modes[i];
		dword wanted = mode->flags & k_mode_cable;
		if (wanted == AV_PACK_NONE || wanted == cable)
			break;
	}
	return mode;
}

// Lets the timer count the retraces; `interval` in nanoseconds.
__forceinline void start_timer(s_miniport *miniport, dword interval)
{
	s_registers *registers = miniport->registers;
	miniport->retrace_interval = interval;
	miniport->next_retrace_time = chip_time(registers) + interval;
	miniport->set_alarm(miniport->next_retrace_time, 1);
}

// for start_timer: nanoseconds from one retrace to the next
#define k_interval_50_hertz 20000000
#define k_interval_60_hertz 16683350            // 59.94 hertz

// whether the lowest bits are equal; written in this way only for the compiler
#define SAME_BIT(a, b) (!((~(a) ^ ~(b)) & 1))

// Finds the mode that fits the title's wishes and keeps it for the next swap, which switches to it. Returns E_FAIL if there is
// none that the console's settings allow. `pitch` is that of the pictures, in bytes. Without a cable no mode has to fit: `display_mode` becomes 0,
// and the flags are those of the mode at which the search would have begun.
// If the title wants 50 or 60 pictures a second with k_show_emulate_refresh and the display can do the other number, the display gets that and the
// timer counts the retraces that the title wanted.
// As in the original: k_show_emulate_refresh starts the timer even if the function then fails, and nothing stops it when a later call wants no
// emulation; the timer goes on counting the retraces until the device is closed.
// @retail 0x3ff6b1
HRESULT s_miniport::choose_video_mode(dword width, dword height, dword refresh, dword flags, dword format, dword pitch)
{
	format = d3d_linear_format(format);
	const s_video_mode *mode = d3d_first_video_mode();
	dword settings = d3d_video_settings();
	dword first_cable = mode->flags & k_mode_cable;
	dword allowed_high = 0;      // the modes of high definition that the settings allow
	dword cable = settings & k_mode_cable;
	dword rate = settings & (k_mode_50_hertz | k_mode_60_hertz);
	dword interlace = flags & (k_show_interlaced | k_show_progressive);
	if (flags & k_show_fields)
		interlace &= ~k_show_interlaced;
	if (cable == AV_PACK_HDTV)
		allowed_high = settings & k_mode_high_definition;
	switch (refresh)
	{
	case 50:
		if ((flags & k_show_emulate_refresh) && (rate & k_mode_60_hertz))
		{
			start_timer(this, k_interval_50_hertz);
			rate = k_mode_60_hertz;
		}
		else
			rate = k_mode_50_hertz;
		break;
	case 60:
		if ((flags & k_show_emulate_refresh) && (rate & k_mode_50_hertz))
		{
			start_timer(this, k_interval_60_hertz);
			rate = k_mode_50_hertz;
		}
		else
			rate = k_mode_60_hertz;
		break;
	}
	dword video = 0;
	if (cable != AV_PACK_NONE)
	{
		for (; (mode->flags & k_mode_cable) == first_cable; mode++)
		{
			if (cable == AV_PACK_HDTV && !(allowed_high & mode->flags) && (mode->flags & k_mode_high_definition))
				continue;
			if (mode->width != width || mode->height != height)
				continue;
			// k_mode_wide and k_show_wide, k_mode_fields and k_show_fields, k_mode_pixel_clock and k_show_pixel_clock
			if (!SAME_BIT(mode->flags >> 16, flags >> 4) || !SAME_BIT(mode->flags >> 24, flags >> 7) || !SAME_BIT(mode->flags >> 25, flags >> 8))
				continue;
			if (!(rate & mode->flags))
				continue;
			if (interlace != 0 && !((interlace & k_show_interlaced) && (mode->flags & k_mode_interlaced)) && !((interlace & k_show_progressive)
				&& !(mode->flags & k_mode_interlaced)))
				continue;
			goto found;
		}
		return k_error_fail;
found:
		video = mode->mode;
		if (video == 0)
			return k_error_fail;
		if (!(settings & rate))
			video = 0;
		if (!(cable == AV_PACK_HDTV && (mode->flags & k_mode_always_wide)) && (flags & k_show_wide) && !(settings & k_mode_wide))
			video = 0;
		if (video == 0)
			return k_error_fail;
	}
	display_format = format;
	display_pitch = pitch;
	display_mode = video;
	gamma_pending[gamma_index] = 1;
	mode_flags = mode->flags;
	mode_pending = 1;
	return 0;
}
