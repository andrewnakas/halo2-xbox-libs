// The settings of the console, which the owner chose or which were made in the factory. Each function reads one of them.
// @flags /O1 /Oi
#include "xapi_lib.h"

#define k_video_standard_pal 3
#define k_video_cable_high_definition 1
#define k_video_flags 0x5f
#define k_video_flags_high_definition 0xe      // the three modes with more lines

#define k_languages 9
#define k_language_english 1

// Reads a setting of the console (one of the XC_ numbers). Returns 0 or an error code.
// @retail 0x2d6f62
DWORD WINAPI XQueryValue(ULONG index, ULONG *type, void *value, ULONG size, ULONG *length)
{
	return RtlNtStatusToDosError(ExQueryNonVolatileSetting_2d6f9c(index, type, value, size, length));
}

// The lowest rating that the owner allows; the lower the number, the older the players that a game is for. 0 allows all, also
// if the setting cannot be read.
// @retail 0x2d5813
DWORD WINAPI XGetParentalControlSetting(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_P_CONTROL_GAMES, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}

// The television standard of the console: 1 for America, 2 for Japan, 3 for PAL; 0 if it cannot be read.
// @retail 0x330310
extern "C" DWORD WINAPI XGetVideoStandard(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_FACTORY_AV_REGION, &type, &value, sizeof(value), 0)))
		return ((BYTE *)&value)[1];          // the other bytes hold details
	return 0;
}

// What the owner has chosen for the picture, as bits. Those of high definition count only with the high definition cable and
// outside of the countries with PAL. 0 if the setting cannot be read.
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
	default:
		value &= ~k_video_flags_high_definition;
	}
	return value;
}

// The owner's language: 1 English, 2 Japanese, up to 9. English for a higher number; 0 if it cannot be read.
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

// 1 if the owner wants to be logged on without being asked, 2 if not or if the setting cannot be read.
// @retail 0x3303c7
extern "C" DWORD WINAPI XGetAutoLogonFlag(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_MISC, &type, &value, sizeof(value), 0)) && !(value & k_misc_no_auto_logon))
		return 1;
	return 2;
}

// The region of the console, as bits; 0 if it cannot be read.
// @retail 0x331385
extern "C" DWORD WINAPI XGetGameRegion(void)
{
	ULONG type, value;
	if (NT_SUCCESS(ExQueryNonVolatileSetting_2d6f9c(XC_FACTORY_GAME_REGION, &type, &value, sizeof(value), 0)))
		return value;
	return 0;
}
