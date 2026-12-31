//== in front
// For the first block s_codec::falling_window is the end of the longest table here, wherever a compiler puts the tables. What it is multiplied with is 0.
#include "wmadec_lib.h"

static void set_up_channels_and_window(s_codec *codec)
{
	codec_set_up_channels(codec);
	codec->falling_window = g_window_2048 + 2048;
}
#define codec_set_up_channels set_up_channels_and_window
