// The engine's side of the two codecs, one for the chat and one for voice mail, and the header of a mail. Begin with
// c_chat_encoder::encode and c_chat_decoder::decode, one packet of the chat each; the mails have c_mail_encoder and
// c_mail_decoder. The codecs themselves are in chat_codec.c, speech_encoder.c and speech_decoder.c.
// @flags /O1 /Oi
#include "xhv_lib.h"
#include "speech_codec_values.h"
extern "C" int __cdecl abs(int);

// Above which magnitude, of 32768, a sample makes its frame count as loud. Oddly the limit is higher after a loud frame than after a quiet
// one, so it takes more to go on speaking than to begin.
#define k_loud_after_silence 600       // after a quiet frame
#define k_loud_after_voice 800         // after a loud one
#define k_silence_limit 200            // ms of silence that still belong to the spurt
#define k_max_spurt_time 30000         // ms, then a new spurt begins

// A voice mail begins like a wave file: "RIFF" with its size, "WAVE", "fmt " with the 0x40 bytes of s_mail_wave_header, "data" with
// its size.
#define k_mail_header_size 0x5c
#define k_riff_head_size 8             // "RIFF" and the size, which counts only what follows
#define k_mail_format_extra 0x2e       // bytes of the format after `extra_size`
#define k_mail_bytes_per_second 625
#define k_mail_buffer_packets 5        // the encoder may save bits over this many packets

// Calls a function of the chat codec for `block`; in a deferred call on the codecs' own stack, and with the state of the coprocessor saved.
// `take` stands in front of the call and says what becomes of the result.
#define CALL_CHAT_CODEC(take, function, effect) \
	if (in_deferred_call()) \
	{ \
		KFLOATING_SAVE save; \
		KeSaveFloatingPointState(&save); \
		take call_chat_codec_on_stack(g_codec_stack, function, codec, &block, effect); \
		KeRestoreFloatingPointState(&save); \
	} \
	else \
		take function(codec, &block, effect);

// Closes the chat encoder if present and clears the codec pointer.
// @retail 0x336d51
void c_chat_encoder::close()
{
	if (codec)
	{
		chat_encoder_close(&codec);
		codec = 0;
	}
}

// Returns true if one of the 320 samples is louder than `limit`.
// @retail 0x336d64
BOOL c_chat_encoder::is_loud(byte *data, DWORD limit)
{
	DWORD peak = 0;
	BOOL result = 0;
	for (DWORD i = 0; i < k_headset_packet_samples; i++)
	{
		DWORD level = abs(((short *)data)[i]);
		if (level > peak)
			peak = level;
	}
	if (peak > limit)
		result = 1;
	return result;
}

// Encodes a frame to a packet of 10 bytes: the number of the spurt (4 bits), the number of the frame (12 bits) and 8 bytes of
// the codec. In a deferred call the codec runs on its own stack. Returns 0 always, also if the codec fails.
// @retail 0x336d98
HRESULT c_chat_encoder::encode(byte *in, DWORD frame_number, byte *out)
{
	s_chat_codec_io block;

	*(word *)out = (word)((byte)(input.spurt & 0xf) | (frame_number << 4));
	input.packet_number = *(word *)out >> 4;
	memset(&block, 0, sizeof(block));
	block.samples = in;
	block.bits = out + k_chat_header_size;
	block.size = k_chat_code_size;
	CALL_CHAT_CODEC((void), chat_codec_encode_16khz, &input.voice_effect)
	return 0;
}

// Changes the voice from the next frame on. Returns E_FAIL if the codec refuses the mask; then the voice is not changed anymore,
// whatever the mask before was.
// @retail 0x336e31
HRESULT c_chat_encoder::set_voice_mask(const _XHV_VOICE_MASK *in)
{
	HRESULT result = 0;
	s_voice_effect_block *effect = &input.voice_effect;
	_XHV_VOICE_MASK mask = *in;

	memset(effect, 0, sizeof(*effect));
	if (chat_codec_make_voice_effect(effect, &mask))
	{
		result = E_FAIL;
		memset(effect, 0, sizeof(*effect));
	}
	return result;
}

// Opens the codec. Returns E_OUTOFMEMORY, whatever the codec's error was.
// @retail 0x336e7c
HRESULT c_chat_encoder::open()
{
	HRESULT result = 0;
	if (chat_encoder_open(&codec, 1))          // the codec does not use the 1
	{
		result = E_OUTOFMEMORY;
		close();
	}
	threshold = k_loud_after_silence;
	return result;
}

// Returns true if somebody speaks: a sample of the packet is loud, or one was in the last 200 ms. Counts the spurts: one ends
// with a pause or as soon as it is longer than 30 seconds. As in the original the first ten frames of an encoder count as voice even
// if all is quiet, because silence_time begins at 0: so 200 ms of silence are sent at the beginning.
// @retail 0x336ea6
BOOL c_chat_encoder::detect_voice(byte *data)
{
	input.was_talking = input.talking;
	input.talking = is_loud(data, threshold);
	if (input.talking)
	{
		input.silence_time = 0;
		threshold = k_loud_after_voice;
	}
	else
	{
		input.silence_time += k_frame_time;
		threshold = k_loud_after_silence;
		input.talking = input.silence_time <= k_silence_limit;
	}
	if ((!input.talking && input.was_talking) || input.spurt_time > k_max_spurt_time)
	{
		input.spurt++;
		input.spurt_time = 0;
	}
	if (input.talking)
		input.spurt_time += k_frame_time;
	return input.talking;
}

// Deletes the speech encoder if present and clears the codec pointer.
// @retail 0x336f12
void c_mail_encoder::close()
{
	if (codec)
	{
		speech_encoder_delete(codec);
		codec = 0;
	}
}

// Halves the sample rate of a frame and encodes it. `written` gets the bytes, often 0, because the codec collects frames to
// blocks. Returns E_FAIL if the codec fails, and *written is 0 then. As in the original the third parameter, the room in `out`,
// is not looked at: the codec writes whole blocks, so a title must keep room for one more block behind the size that it gives for
// a mail.
// @retail 0x336f26
HRESULT c_mail_encoder::encode(byte *in, byte *out, DWORD, DWORD *written)
{
	DWORD used = 0;
	HRESULT result = 0;

	short *halved = samples;               // each the mean of two samples
	for (DWORD i = 0; i < sizeof(samples) / sizeof(samples[0]); i++)
		halved[i] = (((short *)in)[i * 2] + ((short *)in)[i * 2 + 1]) >> 1;
	if (speech_encoder_encode(codec, halved, sizeof(samples), &used, 0, out, format.packet_size, written, 0, 0, 0, 0, 0, 0) < 0)
	{
		*written = 0;
		result = E_FAIL;
	}
	return result;
}

// Writes the blocks that the codec still holds, as far as `size` bytes allow, and closes it. `written` gets the bytes of all
// blocks. Returns E_FAIL if the codec fails; then it stays open, and *written is not set although blocks may have been written.
// @retail 0x336f93
HRESULT c_mail_encoder::flush(byte *out, DWORD size, DWORD *written)
{
	DWORD bytes = 0;
	HRESULT result = 0;
	DWORD total = 0;

	do
	{
		DWORD count = format.packet_size < size ? format.packet_size : size;
		if (speech_encoder_flush(codec, out, count, &bytes, 0, 0, 0, 0, 0, 0) != 0)
		{
			result = E_FAIL;
			goto done;
		}
		total += bytes;
		out += bytes;
		size -= bytes;
	} while (bytes > 0 && size > 0);
	*written = total;
	close();
done:
	return result;
}

// Writes the header of a mail, a RIFF file whose chunk of samples is still empty. Its size and that of the file stay 0 until write_sizes sets
// them at the end. Returns the size of the header, 92 bytes. The second parameter, the room in `out`, is not looked at.
// @retail 0x337004
DWORD c_mail_encoder::write_header(byte *out, DWORD)
{
	memset(out, 0, sizeof(s_mail_wave_header));
	*(DWORD *)out = 0x46464952;   // "RIFF"
	out += 4;
	*(DWORD *)out = 0;
	out += 4;
	*(DWORD *)out = 0x45564157;   // "WAVE"
	out += 4;
	*(DWORD *)out = 0x20746d66;   // "fmt "
	out += 4;
	*(DWORD *)out = sizeof(s_mail_wave_header);
	out += 4;

	s_mail_wave_header *header = (s_mail_wave_header *)out;
	header->tag = WAVE_FORMAT_WMAVOICE9;
	header->bits = k_sample_bytes * 8;
	header->bytes_per_second = format.bytes_per_second;
	header->block_size = format.packet_size;
	header->channels = format.channels;
	header->rate = format.samples_per_second;
	header->reserved_18 = 0;
	header->reserved_1c = 0;
	header->extra_size = k_mail_format_extra;
	header->valid_bits = k_sample_bytes * 8;
	header->channel_mask = k_speaker_front_center;
	header->music_options = format.music_options;
	header->reserved_22 = 0;
	header->codec_flags = format.flags;
	header->mode_tree[0] = format.mode_tree[0];
	header->mode_tree[1] = format.mode_tree[1];
	header->field_30 = 0;
	header->field_34 = 0;
	header->field_38 = 0;
	header->field_3c = 0;
	out += sizeof(s_mail_wave_header);
	*(DWORD *)out = 0x61746164;   // "data"
	out += 4;
	*(DWORD *)out = 0;
	return k_mail_header_size;
}

// Writes the size of the mail into its header. As in the original the sizes count the 92 bytes of the header twice,
// because `size` contains them already.
// @retail 0x3370b6
void c_mail_encoder::write_sizes(byte *out, DWORD size)
{
	*(DWORD *)(out + 4) = size + k_mail_header_size - k_riff_head_size;
	*(DWORD *)(out + k_mail_header_size - 4) = size;
}

// Opens the codec for 8,000 samples and 625 bytes per second. An open one is closed first if `restart` allows it, else E_FAIL.
// Returns E_OUTOFMEMORY, or E_FAIL if the codec refuses the format.
// @retail 0x3370ca
HRESULT c_mail_encoder::open(BOOL restart)
{
	HRESULT result = 0;

	if (codec)
	{
		if (!restart)
			return E_FAIL;
		close();
	}
	if (speech_encoder_create(&codec) < 0)
		result = E_OUTOFMEMORY;
	else
	{
		memset(&format, 0, sizeof(format));
		format.samples_per_second = k_stream_rate;
		format.channels = 1;
		format.bytes_per_second = k_mail_bytes_per_second;
		format.buffer_packets = k_mail_buffer_packets;
		format.mode = k_wmav_speech_only;
		if (speech_encoder_init_format(&format, k_stream_rate, 1, k_mail_bytes_per_second, k_mail_buffer_packets, k_wmav_speech_only) < 0
			|| speech_encoder_set_up(codec, &format) < 0)
			result = E_FAIL;
	}
	if (FAILED(result))
		close();
	return result;
}

// Closes the chat decoder if present and clears the codec pointer.
// @retail 0x337157
void c_chat_decoder::close()
{
	if (codec)
	{
		chat_decoder_close(&codec);
		codec = 0;
	}
}

// Decodes a packet to 160 samples. In a deferred call the codec runs on its own stack. Returns E_FAIL if the codec fails. The
// codec takes the 8 bytes for a ring; it is told that there are 9, because in a full ring the place to read and the place to
// write would be the same.
// @retail 0x33716a
HRESULT c_chat_decoder::decode(byte *in, byte *out)
{
	HRESULT result = 0;
	int error;
	s_chat_codec_io block;

	memset(&block, 0, sizeof(block));
	block.samples = out;
	block.bits = in + k_chat_header_size;
	block.write_byte = k_chat_code_size;
	block.size = k_chat_code_size + 1;
	CALL_CHAT_CODEC(error =, chat_codec_decode, 0)
	if (error)
		result = E_FAIL;
	return result;
}

// Opens the codec. Returns E_OUTOFMEMORY, whatever the codec's error was.
// @retail 0x3371f8
HRESULT c_chat_decoder::open()
{
	HRESULT result = 0;
	if (chat_decoder_open(&codec, 0))          // 0: it need not give out the parameters of the frames
	{
		result = E_OUTOFMEMORY;
		close();
	}
	return result;
}

// Deletes the speech decoder if present and clears the codec pointer.
// @retail 0x337262
void c_mail_decoder::close()
{
	if (codec)
	{
		speech_decoder_delete(codec);
		codec = 0;
	}
}

// Fills `out` with the next samples, as many whole ones as `size` bytes hold. Returns k_mail_over at the end of the mail, also if the codec
// says k_wmav_fail or does not give out its samples, and leaves the rest of `out` as it was; else 0. Decoding and copying run on the
// codecs' own stack.
// @retail 0x337276
HRESULT c_mail_decoder::decode(byte *out, DWORD size)
{
	HRESULT result = 0;
	DWORD used = 0;
	DWORD written = 0;
	DWORD samples = 0;
	int status;

	do
	{
		// the last block is used up: take the next one, or at the end of the mail have the codec give what it still holds
		if (chunk == 0)
		{
			if (remaining == 0)
			{
				if (is_ending == 0)
				{
					status = speech_decoder_begin_flush(codec);
					is_ending = 1;
					if (status == k_wmav_nothing_left || status == k_wmav_fail)
					{
						result = k_mail_over;
						goto done;
					}
				}
				is_new_block = 0;
			}
			else
			{
				is_new_block = 1;
				chunk = remaining < format.packet_size ? remaining : format.packet_size;
			}
		}
		// decode the block step by step, and copy the samples of each step
		do
		{
			status = call_mail_decode_on_stack(g_codec_stack, speech_decoder_decode, codec, data, chunk, &used, is_new_block, 0, &samples);
			if (status == k_wmav_fail)
			{
				result = k_mail_over;
				goto done;
			}
			data += used;
			remaining -= used;
			chunk -= used;
			is_new_block = 0;
			if (samples)
			{
				DWORD count = samples;
				if (call_mail_take_samples_on_stack(g_codec_stack, speech_decoder_get_samples, codec, &count, out, size, &written, 0) != 0)
				{
					result = k_mail_over;
					goto done;
				}
				if (written != format.sample_bytes * count)
				{
					result = k_mail_over;
					goto done;
				}
				out += written;
				size -= written;
			}
		} while (status != k_wmav_nothing_left && status != k_wmav_need_data && size >= format.sample_bytes);
	} while (size >= format.sample_bytes);
done:
	return result;
}

// Reads the header of a mail: `format`, and where the data is. Returns E_FAIL if its parts are not laid out as c_mail_encoder writes
// them. The second parameter, the size that the title gave, is not looked at; the lengths in the header are not compared with
// it here.
// @retail 0x33739f
HRESULT c_mail_decoder::read_header(const byte *in, DWORD)
{
	HRESULT result = E_FAIL;
	DWORD size, bytes;
	s_mail_wave_header *header;

	// "RIFF" and "WAVE", then the format, then the data; each test that fails ends it
	memset(&format, 0, sizeof(format));
	if (memcmp(in, "RIFF", 4) != 0)
		goto done;
	in += 4;
	size = *(DWORD *)in;
	if (size <= sizeof(s_mail_wave_header))
		goto done;
	in += 4;
	if (memcmp(in, "WAVE", 4) != 0)
		goto done;
	in += 4;
	if (memcmp(in, "fmt ", 4) != 0)
		goto done;
	in += 4;
	if (*(DWORD *)in != sizeof(s_mail_wave_header))
		goto done;
	in += 4;
	// the format
	header = (s_mail_wave_header *)in;
	if (header->tag != WAVE_FORMAT_WMAVOICE9 || header->bits != k_sample_bytes * 8 || header->channels != 1)
		goto done;
	format.tag = WAVE_FORMAT_WMAVOICE9;
	format.bytes_per_second = header->bytes_per_second;
	format.packet_size = header->block_size;
	format.channels = header->channels;
	format.samples_per_second = header->rate;
	if (header->valid_bits != k_sample_bytes * 8 || header->channel_mask != k_speaker_front_center || header->extra_size != k_mail_format_extra)
		goto done;
	format.music_options = header->music_options;
	format.flags = header->codec_flags;
	format.mode_tree[0] = header->mode_tree[0];
	format.mode_tree[1] = header->mode_tree[1];
	// the data, which must reach to the end that "RIFF" tells
	in += sizeof(s_mail_wave_header);
	if (memcmp(in, "data", 4) != 0)
		goto done;
	in += 4;
	bytes = *(DWORD *)in;
	if (bytes != size - (k_mail_header_size - k_riff_head_size))
		goto done;
	in += 4;
	chunk = 0;
	data = (byte *)in;
	remaining = bytes;
	result = 0;
done:
	return result;
}

// Makes the codec, which does not know its format yet, and clears `format`. Returns E_OUTOFMEMORY without memory.
// @retail 0x3374b0
HRESULT c_mail_decoder::create_codec()
{
	HRESULT result = 0;
	if (speech_decoder_create(&codec) < 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(&format, 0, sizeof(format));
done:
	if (FAILED(result))
		close();
	return result;
}

// Begins to decode a mail; the data stays the caller's and must stay until the end. Returns E_FAIL if one is open already, if the
// header is wrong or if the codec refuses the format; E_OUTOFMEMORY without memory for the codec. The codec stays open after a wrong
// header or format, so that every further call fails until close, see c_remote_talker::play_mail.
// @retail 0x3374df
HRESULT c_mail_decoder::open(const byte *in, DWORD size)
{
	HRESULT result;

	if (codec)
		return E_FAIL;
	result = create_codec();
	if (SUCCEEDED(result))
	{
		result = read_header(in, size);
		if (SUCCEEDED(result))
		{
			format.field_24 = 0;
			format.sample_bytes = k_sample_bytes;
			if (speech_decoder_init(codec, &format) < 0)
				result = E_FAIL;
			else
			{
				is_ending = 0;
				is_new_block = 1;
			}
		}
	}
	return result;
}
