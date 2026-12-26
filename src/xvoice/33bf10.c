// Low-rate speech codec: making a voice font from a voice mask.
// @flags /O2
#include "nelly_lib.h"

word nciCreateVoiceFontSCMR3200(s_voice_font_block *font, const s_voice_mask *mask)
{
	word result = 0;
	s_voice_font local;

	if (font == 0)
		result = NCI_ERROR_FONT;
	else if (mask == 0)
		result = NCI_ERROR_MASK;
	else
	{
		local.field_0 = 0x1811;
		*(dword *)&local.field_8 = 0x30100;
		VFntInitializeVoiceFontBlock(mask, &local);
		VFntCopyLocBlockToExpBlock(&local, font);
	}
	return result;
}
