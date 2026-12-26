// SCMR3200 speech codec: conversion of a voice mask between the caller's layout and the encoder's own.
// @flags /O2
#include "nelly_lib.h"

word VFntCopyLocBlockToExpBlock(const s_voice_font *from, s_voice_font_block *to)
{
	dword sum;
	int i;

	to->field_0 = from->field_0;
	sum = from->field_0;
	for (i = 0; i < 2; i++)
		sum += (&from->field_8)[i];
	to->field_4 = sum;
	*(dword *)&to->field_8 = *(dword *)&from->field_8;
	to->field_c = from->field_c;
	to->field_10 = from->field_10;
	to->field_14 = from->field_38;
	to->field_18 = from->field_3c;
	to->field_28 = from->field_20;
	to->field_30 = from->field_28;
	to->field_2c = from->field_24;
	to->field_1c = from->field_14;
	to->field_20 = from->field_18;
	to->field_24 = from->field_1c;
	to->field_34 = from->field_40;
	to->field_36 = from->field_42;
	to->field_38 = from->field_44;
	to->field_44 = from->field_50;
	to->field_40 = from->field_4c;
	to->field_3c = from->field_48;
	return 0;
}

word VFntCopyExpBlockToLocBlock(const s_voice_font_block *from, s_voice_font *to)
{
	dword result = 0;
	dword sum;
	int i;

	to->field_0 = from->field_0;
	to->field_4 = from->field_4;
	*(dword *)&to->field_8 = *(dword *)&from->field_8;
	to->field_c = from->field_c;
	to->field_10 = from->field_10;
	to->field_38 = from->field_14;
	to->field_3c = from->field_18;
	to->field_20 = from->field_28;
	to->field_28 = from->field_30;
	to->field_24 = from->field_2c;
	to->field_14 = from->field_1c;
	to->field_18 = from->field_20;
	to->field_1c = from->field_24;
	to->field_40 = from->field_34;
	to->field_42 = from->field_36;
	to->field_44 = from->field_38;
	to->field_50 = from->field_44;
	to->field_4c = from->field_40;
	to->field_48 = from->field_3c;
	sum = to->field_0;
	for (i = 0; i < 2; i++)
		sum += (&to->field_8)[i];
	if (sum != from->field_4)
		result = NCI_ERROR_FONT_CHECK;
	return (word)result;
}
