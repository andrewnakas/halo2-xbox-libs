// Time: the time zone and summer time, dates, local time, and the two counters. Begin with GetLocalTime and
// GetTimeZoneInformation. A time is a number of units of 100 ns since the year 1601, a bias is in minutes.
// @flags /O1 /Oi
#include "xapi_lib.h"
#include "layout_checks.h"

#define k_last_week 5                          // of a month

struct s_user_settings                       // 0x100 bytes: all settings of the owner at once, in the order of the XC_ numbers
{
	DWORD unknown_0;
	LONG bias;                               // 0x4: minutes, as in s_time_zone
	BYTE standard_name[4];                   // 0x8
	BYTE daylight_name[4];                   // 0xc
	DWORD unknown_10[2];
	BYTE standard_date[4];                   // 0x18: month, day, day of the week, hour
	BYTE daylight_date[4];                   // 0x1c
	DWORD unknown_20[2];
	LONG standard_bias;                      // 0x28
	LONG daylight_bias;                      // 0x2c
	DWORD unknown_30[10];                    // XC_LANGUAGE to XC_ONLINE_SUBNET_ADDRESS
	DWORD flags;                             // 0x58: XC_MISC
	DWORD unknown_5c[41];
};
CHECK_SIZE(s_user_settings, 0x100);

#define TIME_ZONE_ID_UNKNOWN 0               // there is no summer time
#define TIME_ZONE_ID_STANDARD 1
#define TIME_ZONE_ID_DAYLIGHT 2
#define TIME_ZONE_ID_INVALID 0xffffffff

#define k_processor_hertz 733333333

#define MINUTES(x) ((__int64)((x) * 60) * 10000000)      // in units of 100 ns

// The four letters of a time zone's name in the settings as a text.
// @retail 0x3313ad
extern "C" void WINAPI XboxTimeZoneNameToWstr(const BYTE *name, WCHAR *text)
{
	for (int i = 0; i < 4; i++)
		*text++ = *name++;
	*text = 0;
}

// A date of the settings for the change to or from summer time. The year stays 0: it comes back every year.
// @retail 0x3313ce
extern "C" void WINAPI XboxTimeZoneDateToSystemTime(const BYTE *date, s_system_time *time)
{
	memset(time, 0, sizeof(*time));
	time->month = date[0];
	time->day = date[1];
	time->day_of_week = date[2];
	time->hour = date[3];
}

// The time zone from the console's settings; `daylight` says whether the owner wants summer time. Returns 0 or an error code.
// @retail 0x331406
DWORD WINAPI XapipQueryTimeZoneInformation(s_time_zone *zone, BOOL *daylight)
{
	BYTE data[sizeof(s_user_settings)];
	s_user_settings *settings = (s_user_settings *)data;
	ULONG type;
	DWORD error;

	error = XQueryValue(XC_MAX_OS, &type, data, sizeof(data), 0);
	if (error != 0)
		return error;
	zone->bias = settings->bias;
	XboxTimeZoneNameToWstr(settings->standard_name, zone->standard_name);
	XboxTimeZoneNameToWstr(settings->daylight_name, zone->daylight_name);
	XboxTimeZoneDateToSystemTime(settings->standard_date, &zone->standard_date);
	XboxTimeZoneDateToSystemTime(settings->daylight_date, &zone->daylight_date);
	zone->standard_bias = settings->standard_bias;
	zone->daylight_bias = settings->daylight_bias;
	if (daylight != 0)
		*daylight = ~(settings->flags >> 1) & 1;      // not XC_MISC_FLAG_DISABLE_DST
	return 0;
}

// Milliseconds since the console started.
// @retail 0x3314b0
extern "C" DWORD WINAPI GetTickCount(void)
{
	return KeTickCount;
}

// Turns a time in units of 100 ns since 1601 into a date. Returns TRUE always.
// @retail 0x3314b8
BOOL WINAPI FileTimeToSystemTime(const s_file_time *file_time, s_system_time *system_time)
{
	LARGE_INTEGER time;
	TIME_FIELDS fields;
	time.LowPart = file_time->low;
	time.HighPart = file_time->high;
	RtlTimeToTimeFields(&time, &fields);
	system_time->year = fields.Year;
	system_time->month = fields.Month;
	system_time->day = fields.Day;
	system_time->day_of_week = fields.Weekday;
	system_time->hour = fields.Hour;
	system_time->minute = fields.Minute;
	system_time->second = fields.Second;
	system_time->milliseconds = fields.Milliseconds;
	return TRUE;
}

// Turns a date into a time in units of 100 ns since 1601. FALSE if there is no such date.
// @retail 0x331523
BOOL WINAPI SystemTimeToFileTime(const s_system_time *system_time, s_file_time *file_time)
{
	LARGE_INTEGER time;
	TIME_FIELDS fields;
	fields.Year = system_time->year;
	fields.Month = system_time->month;
	fields.Day = system_time->day;
	fields.Hour = system_time->hour;
	fields.Minute = system_time->minute;
	fields.Second = system_time->second;
	fields.Milliseconds = system_time->milliseconds;
	if (!RtlTimeFieldsToTime(&fields, &time))
	{
		XapiSetLastNTError(STATUS_INVALID_PARAMETER);
		return FALSE;
	}
	file_time->low = time.LowPart;
	file_time->high = time.HighPart;
	return TRUE;
}

// -1 if the first time is earlier, 1 if it is later, 0 if both are equal.
// @retail 0x331598
extern "C" LONG WINAPI CompareFileTime(const s_file_time *a, const s_file_time *b)
{
	ULARGE_INTEGER first, second;
	first.LowPart = a->low;
	first.HighPart = a->high;
	second.LowPart = b->low;
	second.HighPart = b->high;
	if (first.QuadPart < second.QuadPart)
		return -1;
	if (first.QuadPart > second.QuadPart)
		return 1;
	return 0;
}

// When the clocks change: at a fixed date if `cutover` has a year, else on the n-th weekday of a month, where 5 means the last
// one. With `this_year` that of this year, else the next one from now on. FALSE for a date that does not exist or, with a year,
// is past.
// @retail 0x3315cf
BOOLEAN WINAPI RtlpCutoverTimeToSystemTime(const s_system_time *cutover, LARGE_INTEGER *result, const LARGE_INTEGER *now, BOOLEAN this_year)
{
	s_system_time today;
	TIME_FIELDS wanted, actual;
	LARGE_INTEGER time;
	SHORT number, week, best;
	WORD weekday, month, year;
	BOOLEAN same_month;
	BOOLEAN ok;

	FileTimeToSystemTime((const s_file_time *)now, &today);
	if (cutover->year != 0)
	{
		if (!SystemTimeToFileTime(cutover, (s_file_time *)result))
			return FALSE;
		if (result->QuadPart < now->QuadPart)
			return FALSE;
		ok = TRUE;
		goto done;
	}
	number = cutover->day;
	if (number > k_last_week || number == 0)
		return FALSE;
	weekday = cutover->day_of_week;
	month = cutover->month;
	same_month = FALSE;
	if (!this_year)
	{
		if ((SHORT)month < today.month)
			year = today.year + 1;
		else if ((SHORT)month > today.month)
			year = today.year;
		else
		{
			year = today.year;
			same_month = TRUE;
		}
	}
	else
		year = today.year;
	wanted.Year = year;
	wanted.Month = month;
	wanted.Day = 1;
	wanted.Hour = cutover->hour;
	wanted.Minute = cutover->minute;
	wanted.Second = cutover->second;
	wanted.Milliseconds = cutover->milliseconds;
	wanted.Weekday = 0;
	while (RtlTimeFieldsToTime(&wanted, &time))
	{
		RtlTimeToTimeFields(&time, &actual);
		if (actual.Weekday > (SHORT)weekday)
		{
			wanted.Day += weekday - actual.Weekday + 7;
			best = wanted.Day;
		}
		else if (actual.Weekday < (SHORT)weekday)
		{
			wanted.Day += weekday - actual.Weekday;
			best = wanted.Day;
		}
		else
			best = wanted.Day;
		week = 1;
		while (week < number)
		{
			wanted.Day += 7;
			if (!RtlTimeFieldsToTime(&wanted, &time))
				break;
			RtlTimeToTimeFields(&time, &actual);
			week++;
			best = actual.Day;
		}
		wanted.Day = best;
		if (!RtlTimeFieldsToTime(&wanted, &time))
			return FALSE;
		if (same_month && (wanted.Day < today.day || (wanted.Day == today.day && time.QuadPart < now->QuadPart)))
		{
			same_month = FALSE;
			year++;
			wanted.Year = year;
			wanted.Month = month;
			wanted.Day = 1;
			wanted.Hour = cutover->hour;
			wanted.Minute = cutover->minute;
			wanted.Second = cutover->second;
			wanted.Milliseconds = cutover->milliseconds;
			wanted.Weekday = 0;
			continue;
		}
		*result = time;
		return TRUE;
	}
	return FALSE;
done:
	return ok;
}

// The time zone. Returns whether it is summer time now: 2 if so, 1 if not, 0 if there is none here; -1 on failure.
// @retail 0x3317d9
extern "C" DWORD WINAPI GetTimeZoneInformation(s_time_zone *zone)
{
	BOOL daylight;
	LARGE_INTEGER now, standard, summer;
	__int64 bias, standard_start, summer_start;
	DWORD error;
	DWORD result = TIME_ZONE_ID_UNKNOWN;

	error = XapipQueryTimeZoneInformation(zone, &daylight);
	if (error != 0)
	{
		SetLastError(error);
		return TIME_ZONE_ID_INVALID;
	}
	if (!daylight)
	{
		zone->standard_bias = 0;
		memset(&zone->standard_date, 0, sizeof(zone->standard_date));
		zone->daylight_bias = 0;
		memset(&zone->daylight_date, 0, sizeof(zone->daylight_date));
		memset(zone->daylight_name, 0, sizeof(zone->daylight_name));
	}
	KeQuerySystemTime(&now);
	if (zone->standard_date.month != 0 && zone->daylight_date.month != 0
		&& RtlpCutoverTimeToSystemTime(&zone->standard_date, &standard, &now, TRUE)
		&& RtlpCutoverTimeToSystemTime(&zone->daylight_date, &summer, &now, TRUE))
	{
		bias = MINUTES(zone->bias);
		summer_start = summer.QuadPart + (MINUTES(zone->standard_bias) + bias);
		standard_start = standard.QuadPart + (MINUTES(zone->daylight_bias) + bias);
		if (summer_start < standard_start)      // so north of the equator
		{
			if (now.QuadPart >= summer_start && now.QuadPart < standard_start)
				result = TIME_ZONE_ID_DAYLIGHT;
			else
				result = TIME_ZONE_ID_STANDARD;
		}
		else
		{
			if (now.QuadPart >= standard_start && now.QuadPart < summer_start)
				result = TIME_ZONE_ID_STANDARD;
			else
				result = TIME_ZONE_ID_DAYLIGHT;
		}
	}
	return result;
}

// What must be taken from the world's time to get the local time now, in units of 100 ns. 0 if the time zone cannot be read.
// @retail 0x331935
extern "C" void WINAPI XapipGetTimeZoneBias(LARGE_INTEGER *result)
{
	s_time_zone zone;
	LONG bias;

	switch (GetTimeZoneInformation(&zone))
	{
	case TIME_ZONE_ID_UNKNOWN:
		bias = zone.bias;
		break;
	case TIME_ZONE_ID_STANDARD:
		bias = zone.bias + zone.standard_bias;
		break;
	case TIME_ZONE_ID_DAYLIGHT:
		bias = zone.bias + zone.daylight_bias;
		break;
	default:
		bias = 0;
		break;
	}
	result->QuadPart = MINUTES(bias);
}

// The local date and time.
// @retail 0x33198b
extern "C" void WINAPI GetLocalTime(s_system_time *local)
{
	LARGE_INTEGER now, bias, time;
	TIME_FIELDS fields;

	KeQuerySystemTime(&now);
	XapipGetTimeZoneBias(&bias);
	time.QuadPart = now.QuadPart - bias.QuadPart;
	RtlTimeToTimeFields(&time, &fields);
	local->year = fields.Year;
	local->month = fields.Month;
	local->day_of_week = fields.Weekday;
	local->day = fields.Day;
	local->hour = fields.Hour;
	local->minute = fields.Minute;
	local->second = fields.Second;
	local->milliseconds = fields.Milliseconds;
}

// Turns a time into local time. It takes the difference that holds now, not at that time. Returns TRUE always.
// @retail 0x331a0a
extern "C" BOOL WINAPI FileTimeToLocalFileTime(const s_file_time *file_time, s_file_time *local)
{
	LARGE_INTEGER bias, time;
	XapipGetTimeZoneBias(&bias);
	time.LowPart = file_time->low;
	time.HighPart = file_time->high;
	time.QuadPart = time.QuadPart - bias.QuadPart;
	*local = *(s_file_time *)&time;
	return TRUE;
}

// The processor's cycles since the start. Returns TRUE always.
// @retail 0x331d2b
extern "C" BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *counter)
{
	__asm
	{
		mov ecx, counter
		rdtsc
		mov [ecx], eax
		mov [ecx + 4], edx
	}
	return TRUE;
}

// The processor's cycles in a second: 733,333,333. Returns TRUE always.
// @retail 0x331d3c
extern "C" BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *frequency)
{
	frequency->HighPart = 0;
	frequency->LowPart = k_processor_hertz;
	return TRUE;
}

// Gives the time now, by the console's clock. It is the world's time (UTC), not the local one.
// @retail 0x3303f3
extern "C" void WINAPI GetSystemTimeAsFileTime(s_file_time *file_time)
{
	KeQuerySystemTime((LARGE_INTEGER *)file_time);
}
