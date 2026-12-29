// The code pages for characters of two bytes. A code page is a table of characters, with a number that Windows gives it, such as 932 for
// Japanese. The library only wants to know which bytes begin a character of two bytes, and which can be the second. Begin with _setmbcp.
// This program sets only code page 0, at the start (__initmbctable): every character has one byte.
// @flags /O1
#include "crt_lib.h"
#include "layout_checks.h"

#pragma intrinsic(memset, memcpy)

enum
{
	k_characters = 256,
	k_kinds = 4,                    // of characters: Japanese letters of one byte, Japanese punctuation of one byte, first bytes, second bytes
	k_code_pages = 5,
	k_case_infos = 12,
	k_shared_case_infos = 5,        // of which the threads get so many
	k_code_page_of_locale = -4,     // for _setmbcp
	k_no_code_page = -3             // none that _setmbcp could be asked for
};

struct s_code_page                // 0x3c bytes
{
	int number;                   // 0x0
	unsigned short case_info[k_case_infos]; // 0x4: what it means is not known
	unsigned char ranges[k_kinds][8];                     // 0x1c: for each kind pairs of first and last character; 0: the end
};
CHECK_SIZE(s_code_page, 0x3c);

struct s_multibyte_data           // 0x220 bytes: a copy of the globals below, for the threads
{
	int users;                    // 0x0: threads that use it; no thread here ever does
	int code_page;                // 0x4
	int is_multibyte;             // 0x8
	int locale;                   // 0xc
	unsigned short case_info[k_shared_case_infos + 1];    // 0x10: the last one is not used
	unsigned char kinds[k_characters + 1];                // 0x1c: of the characters -1..255
	unsigned char cases[k_characters];                    // 0x11d
};
CHECK_SIZE(s_multibyte_data, 0x220);

extern "C"
{
	extern int g_code_page;
	extern int g_code_page_is_multibyte;
	extern int g_code_page_locale;
	extern unsigned short g_code_page_case_info[k_case_infos];
	extern unsigned char g_character_kinds[k_characters + 1];
	extern unsigned char g_character_cases[k_characters];
	extern s_multibyte_data *g_multibyte_data;
	extern s_code_page g_code_pages[k_code_pages];
	extern unsigned char g_kind_bits[k_kinds];
	extern int g_locale_code_page_wanted;
	extern int g_locale_code_page;
	extern int g_code_page_is_set;
}

// Sets the tables for code page 0: every character has one byte.
// @retail 0x3286d9
static void __cdecl clear_code_page()
{
	int i;
	memset(g_character_kinds, 0, sizeof(g_character_kinds));
	g_code_page = 0;
	g_code_page_is_multibyte = 0;
	g_code_page_locale = 0;
	for (i = 0; i < k_case_infos; i++)
		g_code_page_case_info[i] = 0;
}

// Returns the number that Windows gives to the language of a code page, or 0 if it has none here.
static int locale_of_code_page(int code_page)
{
	switch (code_page)
	{
	case 932:                     // Japanese
		return 0x411;
	case 936:                     // Chinese, simplified
		return 0x804;
	case 949:                     // Korean
		return 0x412;
	case 950:                     // Chinese, traditional
		return 0x404;
	}
	return 0;
}

// Sets the tables for a code page. Returns 0, or -1 if it is not one of g_code_pages. Only if the code page of the locale was asked for,
// an unknown one counts as code page 0.
// @retail 0x328704
static int __cdecl load_code_page(int code_page)
{
	unsigned int i, kind, c;
	unsigned char *range;
	if (code_page == 0)
	{
		clear_code_page();
		return 0;
	}
	for (i = 0; i < k_code_pages; i++)
	{
		if (g_code_pages[i].number == code_page)
		{
			memset(g_character_kinds, 0, sizeof(g_character_kinds));
			for (kind = 0; kind < k_kinds; kind++)
			{
				for (range = g_code_pages[i].ranges[kind]; range[0] && range[1]; range += 2)
					for (c = range[0]; c <= range[1]; c++)
						g_character_kinds[c + 1] |= g_kind_bits[kind];
			}
			g_code_page = code_page;
			g_code_page_is_multibyte = 1;
			g_code_page_locale = locale_of_code_page(code_page);
			memcpy(g_code_page_case_info, g_code_pages[i].case_info, sizeof(g_code_page_case_info));
			return 0;
		}
	}
	if (g_locale_code_page_wanted != 0)
	{
		clear_code_page();
		return 0;
	}
	return -1;
}

// Returns the number of the code page that is asked for: k_code_page_of_locale stands for that of the locale.
__forceinline int resolve_code_page(int code_page)
{
	g_locale_code_page_wanted = 0;
	if (code_page == k_code_page_of_locale)
	{
		g_locale_code_page_wanted = 1;
		return g_locale_code_page;
	}
	return code_page;
}

// Sets the code page: 0, one of g_code_pages, or that of the locale (k_code_page_of_locale). Returns 0, or -1 if the code page is unknown
// or there is no memory; an unknown one of the locale counts as 0. Also puts a copy of the tables into g_multibyte_data, which threads
// can share. If a thread still uses the old copy, that one stays until its last user ends (_freefls), and a new one is allocated.
// @retail 0x328813
extern "C" int __cdecl _setmbcp(int code_page)
{
	int result = -1;
	int i;
	s_multibyte_data *data;
	_lock(k_lock_code_page);
	__try
	{
		code_page = resolve_code_page(code_page);
		if (code_page != g_code_page)
		{
			data = g_multibyte_data;
			if (data == 0 || data->users != 0)
				data = (s_multibyte_data *)malloc(sizeof(s_multibyte_data));
			if (data != 0 && (result = load_code_page(code_page)) == 0)
			{
				data->users = 0;
				data->code_page = g_code_page;
				data->is_multibyte = g_code_page_is_multibyte;
				data->locale = g_code_page_locale;
				for (i = 0; i < k_shared_case_infos; i++)
					data->case_info[i] = g_code_page_case_info[i];
				for (i = 0; i < k_characters + 1; i++)
					data->kinds[i] = g_character_kinds[i];
				for (i = 0; i < k_characters; i++)
					data->cases[i] = g_character_cases[i];
				g_multibyte_data = data;
			}
			if (result == -1 && data != g_multibyte_data)
				free(data);
		}
		else
			result = 0;
	}
	__finally
	{
		_unlock(k_lock_code_page);
	}
	return result;
}

// Sets code page 0 at the start of the program. Returns 0, also if that fails.
// @retail 0x328934
extern "C" int __cdecl __initmbctable()
{
	if (g_code_page_is_set == 0)
	{
		g_code_page = k_no_code_page;                   // so that _setmbcp sees a change
		_setmbcp(0);
		g_code_page_is_set = 1;
	}
	return 0;
}
