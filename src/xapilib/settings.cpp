// The settings of the console, which the owner chose or which were made in the factory. XQueryValue reads any of them; each of
// the other functions reads the one that it is named for. Only XGetVideoFlags also looks at the video cable and at the television
// standard.
// @flags /O1 /Oi
#include "xapi_lib.h"

#define k_video_standard_pal 3
#define k_video_cable_high_definition 1
#define k_video_flags 0x5f                     // the bits that the title gets
#define k_video_flags_high_definition 0xe      // 720 lines, 1080 lines, and 480 lines that are all drawn in each picture

#define k_languages 9
#define k_language_english 1

#define k_auto_logon_wanted 1                  // results of XGetAutoLogonFlag
#define k_auto_logon_not_wanted 2

// Reads a setting of the console, one of the XC_ numbers, into `value`, which has room for `size` bytes. `type` gets what kind of
// value it is, a REG_ number, and `length` its size in bytes; `length` may be 0. Returns 0 or an error code.
// @retail 0x2d6f62
DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length)
{
	return RtlNtStatusToDosError(ExQueryNonVolatileSetting_2d6f9c(index, type, value, size, length));
}

// Reads a setting that is one number. Returns 0 if it cannot be read.
__forceinline ULONG read_setting(ULONG index)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(index, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}

// Returns the lowest rating that the owner allows. The lower the number, the older the players that a game is for. 0 allows all,
// and is also the result if the setting cannot be read.
// @retail 0x2d5813
DWORD WINAPI XGetParentalControlSetting(void)
{
	return read_setting(XC_P_CONTROL_GAMES);
}

// Returns the television standard of the console: 1 for America, 2 for Japan, 3 for PAL, or 0 if it cannot be read.
// @retail 0x330310
extern "C" DWORD WINAPI XGetVideoStandard(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_FACTORY_AV_REGION, &type, &value, sizeof(value), 0)))
		return ((BYTE *)&value)[1];          // the other bytes hold details
	return 0;
}

// Returns what the owner has chosen for the picture, as bits, or 0 if the setting cannot be read. The bits of high definition
// count only with the high definition cable, and not on a console for PAL.
// @retail 0x330339
extern "C" DWORD WINAPI XGetVideoFlags(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_VIDEO, &type, &value, sizeof(value), 0)))
		value = (value >> 16) & k_video_flags;
	else
		value = 0;
	switch (video_cable_kind())
	{
	case k_video_cable_high_definition:
		if (XGetVideoStandard() != k_video_standard_pal)
			break;
		// falls through to the next case
	default:
		value &= ~k_video_flags_high_definition;
	}
	return value;
}

// Returns the owner's language: 1 for English, 2 for Japanese, up to 9. A higher number counts as English. Returns 0 if the
// setting cannot be read.
// @retail 0x33039a
int WINAPI XGetLanguage(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_LANGUAGE, &type, &value, sizeof(value), 0)))
	{
		if (value > k_languages)
			return k_language_english;
		return value;
	}
	return 0;
}

// Returns k_auto_logon_wanted if the owner wants to be logged on without being asked, else k_auto_logon_not_wanted, also if the
// setting cannot be read.
// @retail 0x3303c7
extern "C" DWORD WINAPI XGetAutoLogonFlag(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_MISC, &type, &value, sizeof(value), 0)) && !(value & k_misc_no_auto_logon))
		return k_auto_logon_wanted;
	return k_auto_logon_not_wanted;
}

// Returns the region for which the console was made: 1 for America, 2 for Japan, 4 for the rest of the world, or 0 if it cannot
// be read.
// @retail 0x331385
extern "C" DWORD WINAPI XGetGameRegion(void)
{
	return read_setting(XC_FACTORY_GAME_REGION);
}
