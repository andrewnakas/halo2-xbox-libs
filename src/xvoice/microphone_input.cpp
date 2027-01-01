// The way of a microphone's packets to the encoders: voice detection, and the ring of frames for a mail. add_packet brings them in. For
// each frame one of the functions process_.._frame takes a packet, or skip_frame only counts one. encode_packet encodes it for the chat; a
// mail's frame waits in the ring until the title calls DoWork, and encode_mail encodes it then.
// @flags /O1 /Oi
#include "xhv_lib.h"

// Starts empty: nobody has spoken yet, and the voice is not changed.
// @retail 0x334606
s_encoder_input::s_encoder_input() : spurt(0), packet_number(0), spurt_time(0), talking(0), was_talking(0), silence_time(0)
{
	memset(&voice_effect, 0, sizeof(voice_effect));
}

// Makes an encoder that is not open yet.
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
	input_index = (input_index - 1) & (k_headset_packet_count - 1);
	return 0;
}

// Copies the next packet to `output` and numbers it. Always returns true; it is not checked whether the packet is new.
// @retail 0x3346cf
BOOL c_microphone_input::take_packet()
{
	memcpy(output.data, input[output_index].data, output.size);
	output.frame_number = frame_number;
	output_index = (output_index - 1) & (k_headset_packet_count - 1);
	frame_number = (frame_number + 1) & k_packet_number_mask;
	return 1;
}

// Encodes the frame in `output` to a chat packet. The packet belongs to this object and stays valid until the next call.
// @retail 0x334710
byte *c_microphone_input::encode_packet()
{
	encoder->encode(output.data, output.frame_number, encoded.data);
	return encoded.data;
}

// Encodes the next frame of a mail from the ring. `written` gets the bytes that were written to `out`, 0 after an error. Returns
// E_FAIL if the encoder fails. `size`, the room in `out`, is not looked at, see c_mail_encoder::encode. It is not checked whether
// a frame waits: if the title is late by more than the four that the ring holds, newer frames have taken the places of older
// ones, and the next frame need not be the oldest.
// @retail 0x334729
HRESULT c_microphone_input::encode_mail(byte *out, DWORD size, DWORD *written)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memcpy(mail_output.data, mail_input[mail_output_index].data, mail_input[mail_output_index].size);
	mail_output_index = (mail_output_index + 1) & (k_mail_ring_size - 1);
	KfLowerIrql(irql);
	return mail_encoder->encode(mail_output.data, out, size, written);
}

// Writes what the encoder of the mail still holds, as far as `size` bytes allow, and closes the codec. `written` gets the bytes. Returns
// E_FAIL if the codec fails; then it stays open, and *written is not set.
// @retail 0x33478e
HRESULT c_microphone_input::flush_mail(byte *out, DWORD size, DWORD *written)
{
	return mail_encoder->flush(out, size, written);
}

// Finds out whether somebody speaks, or takes the title's word for it if it wanted that. That word is about the packet that came
// last, which need not be the one in `output`. The spurts are not counted then: all packets have the same number of a spurt, and so
// the receiver never changes its delay.
// @retail 0x334796
void c_microphone_input::detect_voice()
{
	if (custom_detection)
		encoder->input.talking = talking;
	else
		encoder->detect_voice(output.data);
}

// Takes the next frame and finds out whether somebody speaks; is_voice_detected tells it then. Returns true always.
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

// Takes the next frame and puts it into the ring of four for the encoder of the mail. Returns restarts_codec, which is always 1.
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

// Counts a frame that is not used. Always returns true.
// @retail 0x33481b
BOOL c_microphone_input::skip_frame()
{
	frame_number = (frame_number + 1) & k_packet_number_mask;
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

// Updates the RIFF and data lengths in the recording's header using the total byte count as the data length.
// @retail 0x3348ac
void c_microphone_input::finish_mail(byte *buffer, DWORD size)
{
	mail_encoder->write_sizes(buffer, size);
}

// Changes the voice from the next frame on. Returns E_FAIL without an encoder, or if the codec refuses the mask; then the voice
// is not changed anymore.
// @retail 0x3348b4
HRESULT c_microphone_input::set_voice_mask(const _XHV_VOICE_MASK *mask)
{
	if (encoder == 0)
		return E_FAIL;
	return encoder->set_voice_mask(mask);
}

// Returns true if somebody spoke when detect_voice looked last; false without an encoder. In the mail mode and in the inactive mode
// nothing looks, so this is still the result from the chat or loopback mode before.
// @retail 0x3348c8
BOOL c_microphone_input::is_voice_detected()
{
	if (encoder == 0)
		return 0;
	return encoder->input.talking;
}

// Allocates `bytes` for a packet. Returns E_OUTOFMEMORY without memory.
// @retail 0x3348d4
HRESULT c_microphone_input::c_packet_buffer::allocate(DWORD bytes)
{
	size = bytes;
	data = (byte *)voice_engine_allocate(bytes, k_tag_buffers);
	if (0 == data)
		return E_OUTOFMEMORY;
	return 0;
}

// Takes the next frame; if nobody speaks, it becomes silence. Always returns true. As in the original the test for an encoder
// comes too late, because detect_voice has used it already: without one, which can happen after an error of
// c_local_talker::prepare_chat, the program stops there.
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

// Allocates the buffers for packets. Returns E_OUTOFMEMORY without memory.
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

// Deletes the encoder of the chat. The buffer `encoded` stays. As in the original the buffers of this encoder and of that for
// mails are lost (10 bytes, and 3200) if a mode is enabled once more after an error that came while the local talkers were
// prepared for it, because open_encoder and open_mail_encoder make new ones without a look at the old.
// @retail 0x3349ac
void c_microphone_input::close_encoder()
{
	if (encoder)
	{
		delete encoder;
		encoder = 0;
	}
}

// Deletes the encoder of the mails. Its buffers stay, see close_encoder.
// @retail 0x3349c3
void c_microphone_input::close_mail_encoder()
{
	if (mail_encoder)
	{
		delete mail_encoder;
		mail_encoder = 0;
	}
}

// Makes the encoder of the chat, which loopback uses too, if there is none yet. Returns E_OUTOFMEMORY without memory; nothing is
// left then.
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

// Makes the encoder of the mails and its ring of frames, if there is none yet. Returns E_OUTOFMEMORY without memory; no encoder
// is left then.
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

// Starts with everything empty and nothing open. With `custom` the title says whether somebody speaks.
// @retail 0x3350e8
c_microphone_input::c_microphone_input(BOOL custom) :
	input_index(0), output_index(0), encoder(0), frame_number(0), talking(0), custom_detection(custom), mail_encoder(0),
	mail_input_index(0), mail_output_index(0), restarts_codec(1)
{
}

// Frees the packet buffers, which do that themselves. The encoders must be closed already.
// @retail 0x335161
c_microphone_input::~c_microphone_input()
{
	clean_up();
}
