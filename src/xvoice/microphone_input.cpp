// The way of a microphone's packets to the encoders: voice detection, and the ring of frames for a mail.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Nobody has spoken yet, and the voice is not changed.
// @retail 0x334606
s_encoder_input::s_encoder_input() : spurt(0), packet_number(0), spurt_time(0), talking(0), was_talking(0), silence_time(0)
{
	memset(&voice_effect, 0, sizeof(voice_effect));
}

// Not open yet.
// @retail 0x334629
c_chat_encoder::c_chat_encoder() : codec(0), threshold(0)
{
}

// Takes a packet of the microphone, 20 ms. `is_talking` is what the title says about it. There are two places; the older packet
// is overwritten. Returns 0.
// @retail 0x33469f
HRESULT c_microphone_input::add_packet(byte *data, BOOL is_talking)
{
	memcpy(input[input_index].data, data, k_headset_packet_size);
	talking = is_talking;
	input_index = (input_index - 1) & 1;
	return 0;
}

// Copies the next packet to `output` and numbers it. Nobody looks whether it is new; true always.
// @retail 0x3346cf
BOOL c_microphone_input::take_packet()
{
	memcpy(output.data, input[output_index].data, output.size);
	output.time = frame;
	output_index = (output_index - 1) & 1;
	frame = (frame + 1) & k_packet_number_mask;
	return 1;
}

// Encodes `output` to a chat packet, which stays valid until the next call.
// @retail 0x334710
byte *c_microphone_input::encode_packet()
{
	encoder->encode(output.data, output.time, encoded.data);
	return encoded.data;
}

// Encodes the next waiting frame of a mail. E_FAIL if the encoder fails; `written` gets the bytes.
// @retail 0x334729
HRESULT c_microphone_input::encode_mail(byte *out, DWORD size, DWORD *written)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memcpy(mail_output.data, mail_input[mail_output_index].data, mail_input[mail_output_index].size);
	mail_output_index = (mail_output_index + 1) & (k_mail_ring_size - 1);
	KfLowerIrql(irql);
	return mail_encoder->encode(mail_output.data, out, size, written);
}

// Writes what the encoder of the mail still holds, see c_mail_encoder::flush.
// @retail 0x33478e
HRESULT c_microphone_input::flush_mail(byte *out, DWORD size, DWORD *written)
{
	return mail_encoder->flush(out, size, written);
}

// Finds out whether somebody speaks, or takes the title's word for it if it wanted that.
// @retail 0x334796
void c_microphone_input::detect_voice()
{
	if (custom_detection)
		encoder->input.talking = talking;
	else
		encoder->detect_voice(output.data);
}

// Takes the next frame and finds out whether somebody speaks.
// @retail 0x3347b2
BOOL c_microphone_input::process_chat_frame()
{
	if (take_packet())
	{
		detect_voice();
		return 1;
	}
	return 0;
}

// Takes the next frame and puts it into the ring of four for the encoder of the mail. True.
// @retail 0x3347ce
BOOL c_microphone_input::process_mail_frame()
{
	if (take_packet())
	{
		memcpy(mail_input[mail_input_index].data, output.data, output.size);
		mail_input_index = (mail_input_index + 1) & (k_mail_ring_size - 1);
		return restarts_codec;
	}
	return 0;
}

// Counts a frame that nobody uses.
// @retail 0x33481b
BOOL c_microphone_input::skip_frame()
{
	frame = (frame + 1) & k_packet_number_mask;
	return 1;
}

// Opens the encoder, writes the header of the mail and empties the ring. Returns the size of the header in bytes, or E_FAIL if
// the encoder cannot be opened.
// @retail 0x33482b
HRESULT c_microphone_input::start_mail(byte *buffer, DWORD size)
{
	if (SUCCEEDED(mail_encoder->open(restarts_codec)))
	{
		HRESULT result = mail_encoder->write_header(buffer, size);
		if (SUCCEEDED(result))
		{
			KIRQL irql = KeRaiseIrqlToDpcLevel();
			mail_input_index = 0;
			mail_output_index = 0;
			for (DWORD i = 0; i < k_mail_ring_size; i++)
				memset(mail_input[i].data, 0, mail_input[i].size);
			KfLowerIrql(irql);
		}
		return result;
	}
	return E_FAIL;
}

// Writes the size of the mail into its header.
// @retail 0x3348ac
void c_microphone_input::finish_mail(byte *buffer, DWORD size)
{
	mail_encoder->write_sizes(buffer, size);
}

// See c_chat_encoder::set_voice_mask. E_FAIL without an encoder.
// @retail 0x3348b4
HRESULT c_microphone_input::set_voice_mask(const _XHV_VOICE_MASK *mask)
{
	if (encoder == 0)
		return E_FAIL;
	return encoder->set_voice_mask(mask);
}

// Whether somebody spoke in the last frame; false without an encoder.
// @retail 0x3348c8
BOOL c_microphone_input::is_voice_detected()
{
	if (encoder == 0)
		return 0;
	return encoder->input.talking;
}

// Allocates `bytes`. E_OUTOFMEMORY.
// @retail 0x3348d4
HRESULT c_microphone_input::c_packet_buffer::allocate(DWORD bytes)
{
	size = bytes;
	data = (byte *)voice_engine_allocate(bytes, k_tag_buffers);
	if (data == 0)
		return E_OUTOFMEMORY;
	if (size == 0)
		return 0;
	return 0;
}

// Takes the next frame; if nobody speaks, it becomes silence.
// @retail 0x3348f9
BOOL c_microphone_input::process_loopback_frame()
{
	if (take_packet())
	{
		detect_voice();
		if (encoder == 0 || !encoder->input.talking)
			memset(output.data, 0, output.size);
		return 1;
	}
	return 0;
}

// Allocates the buffers for packets. E_OUTOFMEMORY.
// @retail 0x33497a
HRESULT c_microphone_input::open()
{
	HRESULT result;
	for (DWORD i = 0; i < k_headset_packet_count; i++)
	{
		result = input[i].allocate(k_headset_packet_size);
		if (FAILED(result))
			goto done;
	}
	result = output.allocate(k_headset_packet_size);
done:
	return result;
}

// Deletes the encoder of the chat.
// @retail 0x3349ac
void c_microphone_input::close_encoder()
{
	if (encoder)
	{
		delete encoder;
		encoder = 0;
	}
}

// Deletes the encoder of the mails.
// @retail 0x3349c3
void c_microphone_input::close_mail_encoder()
{
	if (mail_encoder)
	{
		delete mail_encoder;
		mail_encoder = 0;
	}
}

// Makes the encoder of the chat, if there is none yet. E_OUTOFMEMORY; nothing is left then.
// @retail 0x3349da
HRESULT c_microphone_input::open_encoder()
{
	HRESULT result = 0;
	if (encoder == 0)
	{
		encoder = new c_chat_encoder;
		if (encoder == 0)
			result = E_OUTOFMEMORY;
		else
		{
			result = encoder->open();
			if (SUCCEEDED(result))
				result = encoded.allocate(k_chat_packet_size);
		}
		if (FAILED(result))
			close_encoder();
	}
	return result;
}

// Makes the encoder of the mails and its ring of frames, if there is none yet. E_OUTOFMEMORY; no encoder is left then.
// @retail 0x334a37
HRESULT c_microphone_input::open_mail_encoder()
{
	HRESULT result = 0;
	if (mail_encoder == 0)
	{
		mail_encoder = new c_mail_encoder;
		if (mail_encoder == 0)
			result = E_OUTOFMEMORY;
		else
		{
			for (DWORD i = 0; i < k_mail_ring_size; i++)
			{
				result = mail_input[i].allocate(k_headset_packet_size);
				if (FAILED(result))
					goto done;
			}
			result = mail_output.allocate(k_headset_packet_size);
		}
done:
		if (FAILED(result))
			close_mail_encoder();
	}
	return result;
}

// With `custom` the title says whether somebody speaks.
// @retail 0x3350e8
c_microphone_input::c_microphone_input(BOOL custom) :
	input_index(0), output_index(0), encoder(0), frame(0), talking(0), custom_detection(custom), mail_encoder(0),
	mail_input_index(0), mail_output_index(0), restarts_codec(1)
{
}

// Its packet buffers free themselves.
// @retail 0x335161
c_microphone_input::~c_microphone_input()
{
	clean_up();
}
