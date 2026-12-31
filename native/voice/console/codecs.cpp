// The functions of the two codecs. The test is asked first: it answers with numbers of its own, or says that the codec shall do it. For a call that the
// engine makes, the linker takes __wrap_NAME in place of NAME (asked, in native/build.py).
#include "xhv_lib.h"
#include "console.h"

#define k_let_the_codec 0x434f4445              // the test's answer if the codec shall do it, LET_THE_CODEC in made_up_codecs.py

typedef size_t (*codec_function)(size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t, size_t);

// Each argument is as long as an address, so it does no harm to take more than there are. With 32 bits a time is two of them, and the most that a function has
// are 15; the last one does not fit into the message, and the test does not need it.
#define CODEC_FUNCTION(name) \
	extern "C" void __real_##name(); \
	extern "C" size_t __wrap_##name(size_t a, size_t b, size_t c, size_t d, size_t e, size_t f, size_t g, size_t h, size_t i, size_t j, size_t k, \
		size_t l, size_t m, size_t n, size_t o) \
	{ \
		size_t answer = ask(#name, a, b, c, d, e, f, g, h, i, j, k, l, m, n); \
		return answer != k_let_the_codec ? answer : ((codec_function)__real_##name)(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o); \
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

// This one says its parameters, because an ARM with 32 bits leaves out one place in front of the time: see KeSetTimer in native/system/console/kernel.cpp.
extern "C" size_t __real_speech_decoder_decode(size_t codec, size_t data, size_t bytes, size_t used, size_t is_new_block, qword time, size_t samples);
extern "C" size_t __wrap_speech_decoder_decode(size_t codec, size_t data, size_t bytes, size_t used, size_t is_new_block, qword time, size_t samples)
{
	size_t answer = ask("speech_decoder_decode", codec, data, bytes, used, is_new_block, time, samples);
	return answer != k_let_the_codec ? answer : __real_speech_decoder_decode(codec, data, bytes, used, is_new_block, time, samples);
}

// Nobody calls this. The engine only hands on the addresses of these two functions, and the compiler describes the parameters of a function (native/layouts.py)
// where it is called.
__attribute__((used)) static HRESULT call_both(void *codec, byte *data, DWORD *count, __int64 *time)
{
	return speech_decoder_decode(codec, data, *count, count, 0, *time, count) | speech_decoder_get_samples(codec, count, data, *count, count, time);
}
