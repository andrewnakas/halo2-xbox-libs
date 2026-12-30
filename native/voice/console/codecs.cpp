// The functions of the two codecs. Those of src/xvoice need tables that only the executable has, so each of these asks the test, which has codecs of its own:
// native/voice/tests/made_up_codecs.py. One more, which has words among its parameters, is in headsets.cpp.
#include "console.h"

// Each argument is as long as an address, so it does no harm to take more than there are. With 32 bits a time is two of them, and one function has 15; the last
// one does not fit into the message, and the test does not need it.
#define ASK(name) \
	extern "C" size_t name(size_t a, size_t b, size_t c, size_t d, size_t e, size_t f, size_t g, size_t h, size_t i, size_t j, size_t k, size_t l, size_t m, \
		size_t n) \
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
