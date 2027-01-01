// A GUID is a 16-byte identifier. Its text has five groups.
// Windows and its files use GUIDs to identify kinds of objects.

#pragma once
#include "layout_checks.h"

typedef struct s_guid
{
	unsigned long data_1;          // 8 hex digits
	unsigned short data_2;         // 4 hex digits
	unsigned short data_3;         // 4 hex digits
	unsigned char data_4[8];       // 2 bytes, then 6
} s_guid;
CHECK_SIZE(s_guid, 0x10);
