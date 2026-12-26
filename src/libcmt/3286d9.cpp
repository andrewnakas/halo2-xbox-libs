// C runtime: the tables of multibyte code pages, the notification of new and ending threads, and seeking with 64 bits.
// @flags /O1
#include "crt_lib.h"
#include <errno.h>

#pragma intrinsic(memset, memcpy)

struct s_code_page                // 0x3c bytes
{
	int number;                   // 0x0
	unsigned short case_info[12]; // 0x4
	unsigned char ranges[4][8];   // 0x1c: pairs of first and last character, for each kind
};

struct s_multibyte_data           // 0x220 bytes, shared by the threads
{
	int users;                    // 0x0
	int code_page;                // 0x4
	int is_multibyte;             // 0x8
	int locale;                   // 0xc
	unsigned short case_info[6];  // 0x10
	unsigned char kinds[257];     // 0x1c
	unsigned char cases[256];     // 0x11d
};

extern "C"
{
	extern int data_563904;                             // the code page
	extern int data_5637e8;                             // it has characters of two bytes
	extern int data_5637e0;                             // its locale
	extern unsigned short data_563920[12];
	extern unsigned char data_563800[257];              // kinds of -1..255
	extern unsigned char data_563940[256];
	extern s_multibyte_data *data_5637e4;               // the current set
	extern s_code_page data_4628a0[5];
	extern unsigned char data_462898[4];                // the bit for each kind
	extern int data_480ee8;                             // the code page of the system was asked for
	extern int data_480cf8;                             // code page of the locale
	extern int data_563b74;                             // the tables are set up
	extern void (__cdecl *data_461fac)();               // called for a new thread
	extern void (__cdecl *data_461fb0)();               // called for one that ends

	unsigned long *__cdecl function_3250ee();           // address of the system's error
	void __cdecl _dosmaperr(unsigned long);
	long __cdecl _get_osfhandle(int);
	void __cdecl _freeptd(s_thread_data *);
	unsigned long __stdcall SetFilePointer(long handle, long offset, long *high, unsigned long origin);
	unsigned long __stdcall GetLastError();
}

static void __cdecl function_3286d9()
{
	int i;
	memset(data_563800, 0, sizeof(data_563800));
	data_563904 = 0;
	data_5637e8 = 0;
	data_5637e0 = 0;
	for (i = 0; i < 12; i++)
		data_563920[i] = 0;
}

static int locale_of_code_page(int code_page)
{
	switch (code_page)
	{
	case 932:
		return 0x411;
	case 936:
		return 0x804;
	case 949:
		return 0x412;
	case 950:
		return 0x404;
	}
	return 0;
}

static int __cdecl function_328704(int code_page)
{
	unsigned int i, kind, c;
	unsigned char *range;
	if (code_page == 0)
	{
		function_3286d9();
		return 0;
	}
	for (i = 0; i < 5; i++)
	{
		if (data_4628a0[i].number == code_page)
		{
			memset(data_563800, 0, sizeof(data_563800));
			for (kind = 0; kind < 4; kind++)
			{
				for (range = data_4628a0[i].ranges[kind]; range[0] && range[1]; range += 2)
					for (c = range[0]; c <= range[1]; c++)
						data_563800[c + 1] |= data_462898[kind];
			}
			data_563904 = code_page;
			data_5637e8 = 1;
			data_5637e0 = locale_of_code_page(code_page);
			memcpy(data_563920, data_4628a0[i].case_info, sizeof(data_563920));
			return 0;
		}
	}
	if (data_480ee8 != 0)
	{
		function_3286d9();
		return 0;
	}
	return -1;
}

// -4 stands for the code page of the locale
__forceinline int resolve_code_page(int code_page)
{
	data_480ee8 = 0;
	if (code_page == -4)
	{
		data_480ee8 = 1;
		return data_480cf8;
	}
	return code_page;
}

extern "C" int __cdecl _setmbcp(int code_page)
{
	int result = -1;
	int i;
	s_multibyte_data *data;
	_lock(13);
	__try
	{
		code_page = resolve_code_page(code_page);
		if (code_page != data_563904)
		{
			data = data_5637e4;
			if (data == 0 || data->users != 0)
				data = (s_multibyte_data *)malloc(sizeof(s_multibyte_data));
			if (data != 0 && (result = function_328704(code_page)) == 0)
			{
				data->users = 0;
				data->code_page = data_563904;
				data->is_multibyte = data_5637e8;
				data->locale = data_5637e0;
				for (i = 0; i < 5; i++)
					data->case_info[i] = data_563920[i];
				for (i = 0; i < 257; i++)
					data->kinds[i] = data_563800[i];
				for (i = 0; i < 256; i++)
					data->cases[i] = data_563940[i];
				data_5637e4 = data;
			}
			if (result == -1 && data != data_5637e4)
				free(data);
		}
		else
			result = 0;
	}
	__finally
	{
		_unlock(13);
	}
	return result;
}

extern "C" int __cdecl __initmbctable()
{
	if (data_563b74 == 0)
	{
		data_563904 = -3;
		_setmbcp(0);
		data_563b74 = 1;
	}
	return 0;
}

extern "C" void __stdcall _mtxthreadnotification(int starts)
{
	if (starts)
	{
		if (data_461fac != 0)
			data_461fac();
	}
	else
	{
		if (data_461fb0 != 0)
			data_461fb0();
		_freeptd(0);
	}
}

extern "C" __int64 __cdecl _lseeki64_lk(int file, __int64 offset, int origin)
{
	union { __int64 all; struct { unsigned long low; long high; } part; } position;
	unsigned long error;
	long handle;
	position.all = offset;
	if ((handle = _get_osfhandle(file)) == -1)
	{
		*function_3250e5() = EBADF;
		return -1;
	}
	if ((position.part.low = SetFilePointer(handle, position.part.low, &position.part.high, origin)) == 0xffffffff
		&& (error = GetLastError()) != 0)
	{
		_dosmaperr(error);
		return -1;
	}
	file_handle(file)->flags &= ~2;
	return position.all;
}
