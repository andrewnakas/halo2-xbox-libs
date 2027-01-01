// A GUID is a 16-byte number intended to be unique. Windows and its files use GUIDs to name kinds of things.
// The usual spelling has five parts, {data_1-data_2-data_3-..}: the last two are the first
// two bytes of data_4 and its other six.
#pragma once
#include "layout_checks.h"

typedef struct s_guid
{
	unsigned long data_1;
	unsigned short data_2;
	unsigned short data_3;
	unsigned char data_4[8];
} s_guid;
CHECK_SIZE(s_guid, 0x10);
