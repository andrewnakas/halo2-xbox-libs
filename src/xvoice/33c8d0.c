// Low-rate speech codec: the voice font that belongs to a voice mask, and passing it on to an encoder.
// @flags /O2
#include "nelly_lib.h"

word VFntInitializeVoiceFontBlock(const s_voice_mask *mask, s_voice_font *font)
{
	float value;

	font->field_c = font->field_38 = 1.0f;
	font->field_40 = 0;
	font->field_42 = 0;
	font->field_44 = 0;
	font->field_50 = 0.0f;
	font->field_48 = 0.0f;
	font->field_4c = 0.0f;
	if (mask->field_4 >= 0.0f)
	{
		font->field_40 = 1;
		font->field_c = mask->field_4;
		value = font->field_c * 3.0f + 0.5f;
		if (value < 0.5f)
			value = 0.5f;
		else if (value > 3.5f)
			value = 3.5f;
		font->field_c = value;
	}
	if (mask->field_0 >= 0.0f)
	{
		font->field_40 = 1;
		font->field_38 = mask->field_0;
		value = font->field_38 * 0.85f + 0.65f;
		if (value < 0.65f)
			value = 0.65f;
		else if (value > 1.5f)
			value = 1.5f;
		font->field_38 = value;
	}
	if (mask->field_c >= 0.0f)
	{
		font->field_4c = 0.0f;
		font->field_48 = mask->field_c;
		value = font->field_48 * 450.0f + 50.0f;
		if (value < 50.0f)
			value = 50.0f;
		else if (value > 500.0f)
			value = 500.0f;
		font->field_48 = value;
		font->field_42 = 1;
	}
	if (mask->field_8 >= 0.0f)
	{
		font->field_50 = mask->field_8;
		font->field_44 = 1;
		value = font->field_50;
		if (value < 0.0f)
			value = 0.0f;
		else if (value > 1.0f)
			value = 1.0f;
		font->field_50 = value;
	}
	return 0;
}

word SetVoiceFontCustomEncodeSCMR3200(s_voice_font *to, const s_voice_font *from)
{
	to->field_42 = from->field_42;
	to->field_44 = from->field_44;
	to->field_40 = from->field_40;
	to->field_38 = from->field_38;
	to->field_c = from->field_c;
	to->field_10 = from->field_10;
	to->field_20 = from->field_20;
	to->field_28 = from->field_28;
	to->field_24 = from->field_24;
	to->field_14 = from->field_14;
	to->field_18 = from->field_18;
	to->field_1c = from->field_1c;
	to->field_48 = from->field_48;
	to->field_4c = from->field_4c;
	to->field_50 = from->field_50;
	return 0;
}
