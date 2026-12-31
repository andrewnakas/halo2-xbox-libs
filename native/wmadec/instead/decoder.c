//== in front
// decoder_set_up leaves s_codec::falling_window at the beginning of a table, and the first block then reads in front of it (codec_allocate). On the
// console other tables stand there; elsewhere there may be nothing. So it gets the end of the longest table here. What it is multiplied with is 0.
#include "wmadec_lib.h"

static void set_up_channels_and_window(s_codec *codec)
{
	codec_set_up_channels(codec);
	codec->falling_window = g_window_2048 + 2048;
}
#define codec_set_up_channels set_up_channels_and_window
