// The functions of the two codecs. Those of src/xvoice need tables that only the executable has, so each of these asks the test, which has codecs of its own:
// native/voice/tests/made_up_codecs.py. For a call that the engine makes, the linker takes __wrap_NAME in place of NAME (asked, in native/build.py).
#include "xhv_lib.h"
#include "console.h"

// Each argument is as long as an address, so it does no harm to take more than there are. With 32 bits a time is two of them, and the most that a function has
// are 15; the last one does not fit into the message, and the test does not need it.
#define CODEC_FUNCTION(name) \
	extern "C" size_t __wrap_##name(size_t a, size_t b, size_t c, size_t d, size_t e, size_t f, size_t g, size_t h, size_t i, size_t j, size_t k, \
		size_t l, size_t m, size_t n) \
	{ \
		return ask(#name, a, b, c, d, e, f, g, h, i, j, k, l, m, n); \
	}

CODEC_FUNCTION(chat_encoder_open)
CODEC_FUNCTION(chat_encoder_close)
CODEC_FUNCTION(chat_decoder_open)
CODEC_FUNCTION(chat_decoder_close)
CODEC_FUNCTION(chat_codec_encode_16khz)
CODEC_FUNCTION(chat_codec_decode)
CODEC_FUNCTION(chat_codec_make_voice_effect)
CODEC_FUNCTION(speech_encoder_create)
CODEC_FUNCTION(speech_encoder_set_up)
CODEC_FUNCTION(speech_encoder_encode)
CODEC_FUNCTION(speech_encoder_flush)
CODEC_FUNCTION(speech_encoder_delete)
CODEC_FUNCTION(speech_decoder_create)
CODEC_FUNCTION(speech_decoder_init)
CODEC_FUNCTION(speech_decoder_begin_flush)
CODEC_FUNCTION(speech_decoder_get_samples)
CODEC_FUNCTION(speech_decoder_delete)

// These two say their parameters: in the first two are words, and a call leaves the rest of their places undefined; and in front of the time of the second an
// ARM with 32 bits leaves out one place, see KeSetTimer in native/system/console/kernel.cpp.
extern "C" HRESULT __wrap_speech_encoder_init_format(s_wma_format *format, DWORD samples_per_second, word channels, DWORD bytes_per_second,
	word buffer_packets, int mode)
{
	return ask("speech_encoder_init_format", format, samples_per_second, channels, bytes_per_second, buffer_packets, mode);
}
extern "C" size_t __wrap_speech_decoder_decode(size_t codec, size_t data, size_t bytes, size_t used, size_t is_new_block, qword time, size_t samples)
{
	return ask("speech_decoder_decode", codec, data, bytes, used, is_new_block, time, samples);
}

// Nobody calls this. The engine only hands on the addresses of these two functions, and the compiler describes the parameters of a function (native/layouts.py)
// where it is called.
__attribute__((used)) static HRESULT call_both(void *codec, byte *data, DWORD *count, __int64 *time)
{
	return speech_decoder_decode(codec, data, *count, count, 0, *time, count) | speech_decoder_get_samples(codec, count, data, *count, count, time);
}
