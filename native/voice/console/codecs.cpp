// The functions of the two codecs. Those of src/xvoice need tables that only the executable has, so each of these asks the test, which has codecs of its own:
// native/voice/tests/made_up_codecs.py.
#include "console.h"

// All arguments are dwords on the stack, so it does no harm to take more than there are. One function has 15; the last one does not fit into the message,
// and the test does not need it.
#define ASK(name) \
	extern "C" dword name(dword a, dword b, dword c, dword d, dword e, dword f, dword g, dword h, dword i, dword j, dword k, dword l, dword m, dword n) \
	{ \
		return ask(#name, a, b, c, d, e, f, g, h, i, j, k, l, m, n); \
	}

ASK(chat_encoder_open)
ASK(chat_encoder_close)
ASK(chat_decoder_open)
ASK(chat_decoder_close)
ASK(chat_codec_encode_16khz)
ASK(chat_codec_decode)
ASK(chat_codec_make_voice_effect)
ASK(speech_encoder_create)
ASK(speech_encoder_init_format)
ASK(speech_encoder_set_up)
ASK(speech_encoder_encode)
ASK(speech_encoder_flush)
ASK(speech_encoder_delete)
ASK(speech_decoder_create)
ASK(speech_decoder_init)
ASK(speech_decoder_begin_flush)
ASK(speech_decoder_decode)
ASK(speech_decoder_get_samples)
ASK(speech_decoder_delete)
