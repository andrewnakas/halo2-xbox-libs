// The tables of code pages in which some characters have two bytes: which bytes begin such a character, and which can be the
// second. Begin with _setmbcp.
// @flags /O1
#include "crt_lib.h"
#include "layout_checks.h"

#pragma intrinsic(memset, memcpy)

enum
{
	k_kinds = 4,                    // of characters, a bit for each
	k_code_pages = 5,
	k_case_infos = 12,
	k_code_page_of_locale = -4
};

struct s_code_page                // 0x3c bytes
{
	int number;                   // 0x0
	unsigned short case_info[k_case_infos]; // 0x4: what it means is not known
	unsigned char ranges[k_kinds][8];                     // 0x1c: pairs of first and last character for each kind; 0: end
};
CHECK_SIZE(s_code_page, 0x3c);

struct s_multibyte_data           // 0x220 bytes, shared by the threads
{
	int users;                    // 0x0
	int code_page;                // 0x4
	int is_multibyte;             // 0x8
	int locale;                   // 0xc
	unsigned short case_info[6];  // 0x10: the first five
	unsigned char kinds[257];     // 0x1c: of the characters -1..255
	unsigned char cases[256];     // 0x11d
};
CHECK_SIZE(s_multibyte_data, 0x220);

extern "C"
{
	extern int g_code_page;
	extern int g_code_page_is_multibyte;
	extern int g_code_page_locale;
	extern unsigned short g_code_page_case_info[k_case_infos];
	extern unsigned char g_character_kinds[257];
	extern unsigned char g_character_cases[256];
	extern s_multibyte_data *g_multibyte_data;
	extern s_code_page g_code_pages[k_code_pages];
	extern unsigned char g_kind_bits[k_kinds];
	extern int g_locale_code_page_wanted;
	extern int g_locale_code_page;
	extern int g_code_page_is_set;
}

// Empties the tables: every character has one byte.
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

// The language that goes with a code page, 0 for one that is unknown.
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

// Fills the tables for a code page. Returns 0, or -1 if it is unknown; an unknown one of the locale counts as one without
// characters of two bytes.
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

// The code page that is meant: k_code_page_of_locale stands for that of the locale.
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

// Sets the code page of multibyte characters, k_code_page_of_locale: that of the locale. The threads get a new set of tables if
// somebody uses the old one. Returns 0, or -1 on failure.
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
				for (i = 0; i < 5; i++)
					data->case_info[i] = g_code_page_case_info[i];
				for (i = 0; i < 257; i++)
					data->kinds[i] = g_character_kinds[i];
				for (i = 0; i < 256; i++)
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

// Sets up those tables at the start of the program. Returns 0.
// @retail 0x328934
extern "C" int __cdecl __initmbctable()
{
	if (g_code_page_is_set == 0)
	{
		g_code_page = -3;         // none, so that _setmbcp sees a change
		_setmbcp(0);
		g_code_page_is_set = 1;
	}
	return 0;
}
