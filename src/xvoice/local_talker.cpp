// A local talker: the headset, its packets, and what the talker needs in each mode. Begin with prepare at the end; the sound
// comes in through microphone_packet_done and goes out through headphone_packet_done.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// Takes the next frame of the microphone. True if it belongs to a mail that is being recorded.
// @retail 0x3340a4
BOOL c_local_talker::process_mail_frame()
{
	return input->process_mail_frame() && mail_state == _mail_recording;
}

// Adds a frame to the duration of the mail. False, and nothing is added, if that would be longer than the title
// allowed. As in the original a limit of 0, which start_mail makes of any duration below 20 ms, lets each frame
// pass, because 0 - 20 is a large number here. Several can count before encode_mail ends the mail on its first call.
// @retail 0x3340bf
BOOL c_local_talker::count_mail_frame()
{
	BOOL result = 1;
	if (mail_time <= mail_max_time - k_frame_time)
		mail_time += k_frame_time;
	else
		result = 0;
	return result;
}

// Makes a talker that belongs to no port and has no headset.
// @retail 0x334ac9
c_local_talker::c_local_talker() :
	port(k_not_used), removed(1), change(_change_none), packet_index(0), packet_count(0), field_50(0)
{
	microphone = 0;
	headphone = 0;
	microphone_buffer = 0;
	headphone_buffer = 0;
	input = 0;
	mode = 0;
	packets = 0;
	max_packets = 0;
	field_44 = 0;
	field_48 = 0;
	field_4c = 0;
	field_54 = 0;
	field_58 = 0;
	field_5c = 0;
	field_60 = 0;
	mail_state = _mail_off;
	mail_buffer = 0;
	mail_written = 0;
	mail_size = 0;
	mail_max_time = 0;
	mail_time = 0;
}

// Counts a frame of the microphone that is not used.
// @retail 0x334b23
void c_local_talker::skip_frame()
{
	input->skip_frame();
}

// Encodes the next frame and gives the packet to the remote talker that plays it.
// @retail 0x334b2b
void c_local_talker::process_loopback_frame(c_remote_talker *talker)
{
	if (input->process_loopback_frame())
	{
		byte *packet = input->encode_packet();
		talker->submit_packets(packet, k_chat_packet_size);
	}
}

// Deletes the chat encoder, which the loopback mode uses too.
// @retail 0x334b52
void c_local_talker::shut_down_loopback()
{
	if (input)
		input->close_encoder();
}

// Deletes the chat encoder and frees the ring of encoded packets.
// @retail 0x334b5f
void c_local_talker::shut_down_chat()
{
	if (input)
		input->close_encoder();
	voice_engine_free(packets, k_tag_buffers);
	packets = 0;
}

// Deletes the microphone's voice mail encoder if present and clears its pointer.
// @retail 0x334b7e
void c_local_talker::shut_down_mail()
{
	if (input)
		input->close_mail_encoder();
}

// Leaves the current mode and enters another one. Nothing happens if that is the same.
// @retail 0x334b8b
void c_local_talker::switch_mode(c_mode *new_mode)
{
	if (mode != new_mode)
	{
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		previous_mode = mode;
		mode->remove_talker(this);
		mode = new_mode;
		mode->add_talker(this);
		KfLowerIrql(irql);
	}
}

// Closes microphone and headphone. Returns 0.
// @retail 0x334bc6
HRESULT c_local_talker::close_headset()
{
	if (input)
		input->restarts_codec = 1;
	if (microphone)
	{
		microphone->release();
		microphone = 0;
	}
	if (headphone)
	{
		headphone->release();
		headphone = 0;
	}
	return 0;
}

// Notes that the headset is gone, and goes to the inactive mode at once. The rest waits for apply_device_changes. Returns 0.
// @retail 0x334c00
HRESULT c_local_talker::note_removal()
{
	removed = 1;
	switch_mode((c_mode *)g_inactive_mode);
	change = change == _change_inserted ? _change_none : _change_removed;
	return 0;
}

// Notes that a headset is there; apply_device_changes opens it. Returns 0. While the microphone of the old one is still open,
// `change` stays as it is: apply_device_changes then closes that one first, and the next look at the headsets finds the new
// one again.
// @retail 0x334c25
HRESULT c_local_talker::note_insertion()
{
	if (microphone == 0)
		change = change == _change_removed ? _change_exchanged : _change_inserted;
	removed = 0;
	return 0;
}

// Describes the packet `index` of a buffer for the headset.
#define DESCRIBE_HEADSET_PACKET(buffer) \
	memset(packet, 0, sizeof(*packet)); \
	packet->data = buffer + index * k_headset_packet_size; \
	packet->size = k_headset_packet_size; \
	packet->context = (void *)(size_t)index;

// Describes one of the two packets for the microphone. Returns 0.
// @retail 0x334c43
HRESULT c_local_talker::get_microphone_packet(s_media_packet *packet, DWORD index)
{
	DESCRIBE_HEADSET_PACKET(microphone_buffer)
	return 0;
}

// Describes one of the two packets for the headphone. Returns 0.
// @retail 0x334c74
HRESULT c_local_talker::get_headphone_packet(s_media_packet *packet, DWORD index)
{
	DESCRIBE_HEADSET_PACKET(headphone_buffer)
	return 0;
}

// Takes a packet that the microphone has filled. If the port still has a talker, the title may change the packet and, with custom_detection,
// say whether somebody speaks (if it does not say so, nobody does). Copies the packet and hands it back to the microphone.
// @retail 0x334ca5
void c_local_talker::microphone_packet_done(void *context)
{
	ITitleXHV *title = g_voice_engine->title;
	KFLOATING_SAVE save;
	s_media_packet packet;
	BOOL talking;

	KeSaveFloatingPointState(&save);
	get_microphone_packet(&packet, (DWORD)(size_t)context);
	talking = 0;
	if (g_voice_engine->talkers[port])
		title->microphone_data(port, packet.size, packet.data, &talking);
	input->add_packet(packet.data, talking);
	microphone->add_packet(0, &packet);
	KeRestoreFloatingPointState(&save);
}

// Takes a packet that the headphone has played: fills it with the next 320 samples of the effect for this port, the upper 16 bits
// of each, and hands it back. If the effect has not made as many yet, the reading position is set again, half a packet behind the
// writing position. If the mode does not use the headphone, the packet is not handed back. As in the original the error of
// GetSRCInfo is not looked at: a title that wants the headphones in the inactive mode (_XHV_RUNTIME_PARAMS::headphone) but gives
// no map of its effects gets a division by zero here. The other modes are not opened without a map.
// @retail 0x334d1f
void c_local_talker::headphone_packet_done(void *context)
{
	DWORD size = 0;
	DWORD position = 0;
	void *buffer = 0;
	s_media_packet packet;

	get_headphone_packet(&packet, (DWORD)(size_t)context);
	if (mode->uses_headphone())
	{
		g_voice_engine->GetSRCInfo((word)port, &size, &buffer, &position);
		DWORD available = (position - source_offset + size) % size;
		word *to = (word *)packet.data;
		DWORD *from = (DWORD *)((byte *)buffer + source_offset);
		DWORD count = k_headset_packet_samples;
		if (size - source_offset < k_effect_packet_size)
		{
			DWORD first = (size - source_offset) / sizeof(DWORD);
			for (DWORD i = 0; i < first; i++)    // up to the end of the ring, then from its start on
				*to++ = (word)(*from++ >> 16);
			from = (DWORD *)buffer;
			count = k_headset_packet_samples - first;
		}
		for (DWORD i = 0; i < count; i++)
			*to++ = (word)(*from++ >> 16);
		if (available >= k_effect_packet_size)
			source_offset = (source_offset + k_effect_packet_size) % size;
		else
			source_offset = (position + size - k_effect_packet_size / 2) % size;
		headphone->add_packet(&packet, 0);
	}
}

// Enters a mode, or, while there is no headset or a change of it still waits for apply_device_changes, notes it for the time when
// there is one. Returns the error of check_enabled if the mode is not enabled; then nothing changes.
// @retail 0x334e0a
HRESULT c_local_talker::set_mode(void *new_mode)
{
	HRESULT result = ((c_mode *)new_mode)->check_enabled();
	if (SUCCEEDED(result))
	{
		if (!removed && !change)
			switch_mode((c_mode *)new_mode);
		else
			previous_mode = (c_mode *)new_mode;
	}
	return result;
}

// Applies the mask to the shared chat and loopback encoder, returning E_FAIL if the encoder is absent or rejects it.
// @retail 0x334e41
HRESULT c_local_talker::set_voice_mask(const _XHV_VOICE_MASK *mask)
{
	return input->set_voice_mask(mask);
}

// Gets whether the headset is missing, and whether somebody spoke when that was last checked, see
// c_microphone_input::is_voice_detected. Without a headset nobody speaks. Returns 0.
// @retail 0x334e49
HRESULT c_local_talker::get_status(_XHV_LOCAL_TALKER_STATUS *status)
{
	status->removed = removed;
	if (!removed)
		status->talking = input->is_voice_detected();
	else
		status->talking = 0;
	return 0;
}

// Takes the next frame and finds out whether somebody speaks; voice_time goes up or down by a frame, between 0 and 340 ms.
// Returns E_FAIL if there is no frame, which does not happen.
// @retail 0x334e70
HRESULT c_local_talker::detect_voice()
{
	if (input->process_chat_frame())
	{
		if (input->is_voice_detected())
		{
			if (voice_time < k_max_voice_time)
				voice_time += k_frame_time;
		}
		else
		{
			if (voice_time > 0)
				voice_time -= k_frame_time;
		}
		return 0;
	}
	return E_FAIL;
}

// Encodes the current frame and puts the packet into the ring for the title. In a full ring it overwrites the oldest one.
// @retail 0x334eaf
void c_local_talker::encode_packet()
{
	byte *packet = input->encode_packet();
	memcpy(packets + packet_index * k_chat_packet_size, packet, k_chat_packet_size);
	exchange(&packet_index, (packet_index + 1) % max_packets);
	increment(&packet_count);
}

// Writes what the encoder still holds to the end of the mail, as far as there is room. After an error mail_written stays as
// it was, even if some blocks were written already.
// @retail 0x334f07
void c_local_talker::flush_mail()
{
	DWORD written = 0;
	if (mail_size > mail_written)
		input->flush_mail(mail_buffer + mail_written, mail_size - mail_written, &written);
	mail_written += written;
}

// Completes a mail whose recording has ended, and gives it to the title. Does nothing if there is none in that state.
// @retail 0x334f3a
void c_local_talker::finish_mail()
{
	if (mail_state == _mail_ending && mail_buffer)
	{
		flush_mail();
		input->finish_mail(mail_buffer, mail_written);
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		mail_buffer = 0;
		mail_state = _mail_idle;
		KfLowerIrql(irql);
		g_voice_engine->title->mail_recorded(port, mail_time, mail_written);
	}
}

// Empties the ring of encoded packets.
// @retail 0x334f8c
void c_local_talker::forget_packets()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	exchange(&packet_index, 0);
	exchange(&packet_count, 0);
	KfLowerIrql(irql);
}

// Gives the title all encoded packets, one by one, and empties the ring. As in the original the packets come in the order of the
// ring: if there were more than it holds (max_packets, 5 in the game, that is 100 ms without a call of DoWork), the title gets
// some newer ones first and then the oldest, unless their number is just a multiple of that. The queue of the receiver sorts
// them by their numbers. A packet that the timer adds while the title is told is lost, or goes to the title in place of one that
// it overwrites.
// @retail 0x334fd2
void c_local_talker::send_packets(ITitleXHV *title)
{
	DWORD count = packet_count < max_packets ? packet_count : max_packets;
	for (DWORD i = 0; i < count; i++)
		title->packet_ready(port, k_chat_packet_size, packets + i * k_chat_packet_size);
	forget_packets();
}

// Begins to record a mail into `buffer`, which has `size` bytes and stays the title's. Returns E_FAIL if the talker is not in the mail
// mode. The title must give at least the 92 bytes of the header, and keep room for one more block of the codec behind `size` bytes,
// because the codec writes whole blocks; neither is checked.
// The time limit is `duration` ms rounded down to whole frames. A limit of 0 ends the mail on the first call to encode_mail. Each tick
// of the timer counts a frame, even one that c_mail_mode::queue_frame has to drop. A short mail can end before any frame is encoded.
// As in the original an encoder that cannot be opened is not noticed, because the error is taken for the size of the header: the mail ends
// when its first frame should be encoded, and the title is told that it has 0x80004005 bytes, which is the error.
// @retail 0x335017
HRESULT c_local_talker::start_mail(DWORD duration, DWORD size, byte *buffer)
{
	HRESULT result = E_FAIL;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (mail_state != _mail_off)
	{
		mail_buffer = buffer;
		mail_size = size;
		mail_written = 0;
		mail_time = 0;
		mail_max_time = duration - duration % k_frame_time;
	}
	KfLowerIrql(irql);
	if (mail_state != _mail_off)
	{
		memset(buffer, 0, size);
		mail_written = input->start_mail(mail_buffer, mail_size);
		if (mail_written != 0)
		{
			mail_state = _mail_recording;
			result = 0;
		}
	}
	return result;
}

// Ends the recording, if there is one; finish_mail must follow. Returns 0. A local talker is never in the state _mail_playing,
// which is asked for here.
// @retail 0x3350a8
HRESULT c_local_talker::stop_mail()
{
	HRESULT result = E_FAIL;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (mail_state == _mail_idle || mail_state == _mail_ending || mail_state == _mail_off)
		result = 0;
	else if (mail_state == _mail_recording || mail_state == _mail_playing)
	{
		mail_state = _mail_ending;
		result = 0;
	}
	KfLowerIrql(irql);
	return result;
}

// Takes a full packet (the callback of the microphone). Nothing happens if it has failed.
// @retail 0x3351a9
void __stdcall c_local_talker::microphone_callback(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((c_local_talker *)talker)->microphone_packet_done(context);
}

// Takes a packet that was played (the callback of the headphone). Nothing happens if it has failed.
// @retail 0x3351c0
void __stdcall c_local_talker::headphone_callback(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((c_local_talker *)talker)->headphone_packet_done(context);
}

// Makes what the loopback mode needs: the headphone's buffer and the chat encoder. Returns E_OUTOFMEMORY without memory. The
// buffer stays until shut_down, also after an error.
// @retail 0x3351d7
HRESULT c_local_talker::prepare_loopback()
{
	HRESULT result;
	if (!allocate_headphone_buffer())
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = input->open_encoder();
done:
	if (FAILED(result))
		shut_down_loopback();
	return result;
}

// Makes what the chat mode needs: the headphone's buffer, the chat encoder and the ring of packets for the title. Returns
// E_OUTOFMEMORY, or E_FAIL if the title wants no packets. As in the original an error also deletes the encoder that the loopback
// mode uses, if that one was enabled before: the next frame in the loopback mode then stops the program, see
// c_microphone_input::process_loopback_frame.
// @retail 0x335215
HRESULT c_local_talker::prepare_chat()
{
	HRESULT result;
	if (max_packets == 0)
	{
		result = E_FAIL;
		goto done;
	}
	voice_time = 0;
	if (!allocate_headphone_buffer())
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = input->open_encoder();
	if (SUCCEEDED(result))
	{
		packets = (byte *)voice_engine_allocate(max_packets * k_chat_packet_size, k_tag_buffers);
		if (packets == 0)
			result = E_OUTOFMEMORY;
	}
done:
	if (FAILED(result))
		shut_down_chat();
	return result;
}

// Makes what the mail mode needs: the headphone's buffer and the mail encoder with its buffers. Returns E_OUTOFMEMORY without
// memory.
// @retail 0x335284
HRESULT c_local_talker::prepare_mail()
{
	HRESULT result;
	if (!allocate_headphone_buffer())
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = input->open_mail_encoder();
done:
	if (FAILED(result))
		shut_down_mail();
	return result;
}

// Closes the headset that is gone. Returns 0.
// @retail 0x3352e2
HRESULT c_local_talker::handle_removal()
{
	change = _change_none;
	close_headset();
	removed = 1;
	return 0;
}

// Hands the microphone its two packets to fill, and begins with the first place of `input`. Returns E_FAIL if the microphone does
// not take them.
// @retail 0x3352fc
HRESULT c_local_talker::start_microphone()
{
	s_media_packet packet;

	c_microphone_input *packets_in = input;
	packets_in->input_index = 0;
	packets_in->output_index = 0;
	for (DWORD i = 0; i < k_headset_packet_count; i++)
	{
		get_microphone_packet(&packet, i);
		if (FAILED(microphone->add_packet(0, &packet)))
			return E_FAIL;
	}
	return 0;
}

// Hands the headphone two packets with silence. In a mode that uses the headphone, reading begins where the effect writes now. Returns 0
// also without a headphone. Returns E_FAIL if the headphone does not take them.
// @retail 0x335345
HRESULT c_local_talker::start_headphone()
{
	s_media_packet packet;

	if (headphone == 0)
		return 0;
	if (mode->uses_headphone())
		g_voice_engine->GetSRCInfo((word)port, 0, 0, &source_offset);
	for (DWORD i = 0; i < k_headset_packet_count; i++)
	{
		get_headphone_packet(&packet, i);
		memset(packet.data, 0, k_headset_packet_size);
		if (FAILED(headphone->add_packet(&packet, 0)))
			return E_FAIL;
	}
	return 0;
}

// Encodes the next frame of the mail that is being recorded. The mail is finished when its buffer is full or its time has run
// out, and also after an error; but then the title is told first that it was stopped.
// @retail 0x3353bb
void c_local_talker::encode_mail()
{
	if (mail_state == _mail_recording)
	{
		HRESULT result = 0;
		DWORD written = 0;
		if (mail_size > mail_written)
			result = input->encode_mail(mail_buffer + mail_written, mail_size - mail_written, &written);
		if (SUCCEEDED(result))
		{
			mail_written += written;
			if (mail_size <= mail_written || mail_max_time <= mail_time)
			{
				stop_mail();
				finish_mail();
			}
		}
		else
		{
			stop_mail();
			g_voice_engine->title->mail_stopped(port);
			finish_mail();
		}
	}
}

// Closes the headset and frees what `prepare` made: the microphone's input and both buffers.
// @retail 0x33542e
void c_local_talker::shut_down()
{
	close_headset();
	if (input)
	{
		delete input;
		input = 0;
	}
	voice_engine_free(microphone_buffer, k_tag_buffers);
	microphone_buffer = 0;
	voice_engine_free(headphone_buffer, k_tag_buffers);
	headphone_buffer = 0;
}

// Opens the new headset and starts it. After an error, which is returned, it is closed.
// @retail 0x335466
HRESULT c_local_talker::handle_insertion()
{
	HRESULT result;

	if (microphone)
		handle_removal();
	result = headset_open(&XDEVICE_TYPE_VOICE_MICROPHONE_TABLE, port, k_headset_packet_count, &g_headset_format, microphone_callback, this, &microphone);
	if (FAILED(result))
		goto done;
	if (g_opens_headphones)
	{
		result = headset_open(&XDEVICE_TYPE_VOICE_HEADPHONE_TABLE, port, k_headset_packet_count, &g_headset_format, headphone_callback, this, &headphone);
		if (FAILED(result))
			goto done;
		if (headphone_buffer)
		{
			result = start_headphone();
			if (FAILED(result))
				goto done;
		}
	}
	if (microphone_buffer)
	{
		result = start_microphone();
		if (FAILED(result))
			goto done;
	}
	removed = 0;
	change = _change_none;
done:
	if (FAILED(result))
		handle_removal();
	return result;
}

// The two steps of apply_device_changes. The headset is gone:
#define HANDLE_REMOVAL \
	handle_removal(); \
	title->device_changed(port, k_headset_removed);
// One is there:
#define HANDLE_INSERTION \
	handle_insertion(); \
	switch_mode(previous_mode); \
	title->device_changed(port, k_headset_inserted);

// Closes the headset that is gone, or opens a new one, and tells the title. On insertion the talker enters the saved
// mode, which set_mode can change while the headset is gone. An exchange counts as removal followed by insertion.
// As in the original the error of handle_insertion is not looked at: the title gets the report of a headset although it is closed again,
// and the talker is put back into its mode already; the next try, if it succeeds, then takes the talker out of that mode again, because
// `mode` and `previous_mode` change places each time. That try comes by itself, because the next look at the headsets finds the closed one
// again. The talker stays in the inactive mode then, until the title sets another or the headset is exchanged.
// @retail 0x3354fe
void c_local_talker::apply_device_changes(ITitleXHV *title)
{
	switch (change)
	{
	case _change_removed:
		HANDLE_REMOVAL
		break;
	case _change_inserted:
		HANDLE_INSERTION
		break;
	case _change_exchanged:
		HANDLE_REMOVAL
		HANDLE_INSERTION
		break;
	}
}

// Makes what the talker needs in any mode: the microphone's buffer and input, and the headphone's buffer if the title wants
// the headphone. Returns E_OUTOFMEMORY without memory; everything is freed then.
// @retail 0x33556d
HRESULT c_local_talker::prepare()
{
	HRESULT result;

	if (microphone_buffer == 0)
	{
		microphone_buffer = (byte *)voice_engine_allocate(k_headset_buffer_size, k_tag_buffers);
		if (microphone_buffer == 0)
		{
			result = E_OUTOFMEMORY;
			goto done;
		}
		mode = (c_mode *)g_inactive_mode;
		previous_mode = (c_mode *)g_inactive_mode;
	}
	input = new c_microphone_input(g_voice_engine->params.custom_detection);
	if (input == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = input->open();
	if (SUCCEEDED(result))
	{
		if (g_voice_engine->params.headphone)
		{
			headphone_buffer = (byte *)voice_engine_allocate(k_headset_buffer_size, k_tag_buffers);
			if (headphone_buffer == 0)
				result = E_OUTOFMEMORY;
		}
	}
done:
	if (FAILED(result))
		shut_down();
	return result;
}
