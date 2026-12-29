// A remote talker: the stream that plays a voice, its volume for each port, and what it needs in each mode. Begin with the
// three functions prepare_..; then the stream asks for sound through chat_packet_done or mail_packet_done. In the loopback
// mode the voice is that of the port's own talker, in the mail mode it is a mail.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

#define k_mail_packet_buffer_size 187  // of c_remote_talker::packet in the mail mode, bytes; only the first 10 are ever used

// Forgets who it was and what it was to play; the object can then be used for another talker. As in the original `pairs`
// keeps its mix bins and volumes: as soon as the outputs are set again, the next one is heard at the ports where the last one
// was, whatever `priorities` says.
// @retail 0x3356e8
void c_remote_talker::reset()
{
	if (queue)
		queue->flush();
	talking = 0;
	has_received = 0;
	packet_size = 0;
	memset(packet, 0, k_chat_packet_size);
	memset(samples, 0, k_decoded_frames * k_stream_packet_size);
	memset(&xuid, 0, sizeof(xuid));
	index = k_not_used;
	memset(priorities, 0xff, sizeof(priorities));
}

// Ends the stream, waits until it has stopped, and frees its memory.
// @retail 0x33572e
void c_remote_talker::close_stream()
{
	if (stream)
	{
		sound_stream_flush_at(stream, 0, k_flush_later);
		DWORD status = 0;
		wait_until_stopped(&status);
		stream->release();
		stream = 0;
	}
	voice_engine_free(stream_buffer, k_tag_buffers);
	stream_buffer = 0;
	voice_engine_free(pairs, k_tag_buffers);
	pairs = 0;
}

// Frees what the chat mode or the loopback mode needed.
// @retail 0x3357ce
void c_remote_talker::shut_down_chat()
{
	close_stream();
	if (decoder)
	{
		delete decoder;
		decoder = 0;
	}
	if (queue)
	{
		delete queue;
		queue = 0;
	}
	voice_engine_free(packet, k_tag_buffers);
	packet = 0;
	voice_engine_free(samples, k_tag_buffers);
	samples = 0;
}

// Puts chat packets of 10 bytes into the queue; what is left of `size` is ignored. Returns what the queue says to the last
// one, see c_packet_queue::add_packet.
// @retail 0x335838
HRESULT c_remote_talker::submit_packets(void *data, DWORD size)
{
	HRESULT result = 0;
	DWORD count = size / k_chat_packet_size;
	for (DWORD i = 0; i < count; i++)
		result = queue->add_packet((byte *)data + i * k_chat_packet_size);
	return result;
}

// Describes one of the two packets of the stream and fills it with silence.
// @retail 0x33586d
void c_remote_talker::get_stream_packet(s_media_packet *out, DWORD number)
{
	memset(out, 0, sizeof(*out));
	out->buffer = stream_buffer + number * k_stream_packet_size;
	out->size = k_stream_packet_size;
	out->context = (void *)number;
	memset(out->buffer, 0, k_stream_packet_size);
}

// Takes the next packet from the queue. For one missing packet the queue gives the last one a second time. packet_size is 0
// afterward if none is due, or if it is missing and that was done already.
// @retail 0x3358a5
void c_remote_talker::fetch_packet()
{
	if (SUCCEEDED(queue->take_packet(packet, &packet_size)))
		has_received = 1;
	else
		packet_size = 0;
}

// Decodes the packet to the frame that is played after the current one. An error of the codec is not noticed: `talking` is
// set all the same.
// @retail 0x3358cb
void c_remote_talker::decode_packet()
{
	decoder->decode(packet, samples);
	talking = 1;
}

// The stream has played a packet of a mail: hands over the next 20 ms. After every third packet the next 60 ms are decoded;
// at the end of the mail, or after an error of the decoder, the stream stops. What the decoder gave in that last call is not
// played.
// @retail 0x3358e5
void c_remote_talker::mail_packet_done(void *context)
{
	if (state == _mail_playing)
	{
		s_media_packet out;
		get_stream_packet(&out, (DWORD)context);
		memcpy(out.buffer, samples + mail_part * k_stream_packet_size, out.size);
		mail_part = (mail_part + 1) % k_mail_frames;
		stream->add_packet(&out, 0);
		if (mail_part == 0)
		{
			KFLOATING_SAVE save;
			memset(samples, 0, k_mail_frames * k_stream_packet_size);
			KeSaveFloatingPointState(&save);
			HRESULT result = mail_decoder->decode(samples, k_mail_frames * k_stream_packet_size);
			KeRestoreFloatingPointState(&save);
			if (result == 1)
			{
				state = _mail_ending;
				sound_stream_flush_at(stream, 0, k_flush_later);
			}
			else
				mail_part = 0;
		}
	}
}

// Decodes the next packet for the headphone, if one is due. If it has not come, the queue gives the last one a second time;
// if more are missing, `packet` still holds that one and it is decoded again each time, because packet_size is not looked at
// here.
// @retail 0x33599e
void c_remote_talker::process_loopback_frame()
{
	if (queue->is_delay_over())
	{
		memcpy(samples + k_stream_packet_size, samples, k_stream_packet_size);
		fetch_packet();
		decode_packet();
	}
}

// The lowest, that is the best, of the priorities for all ports.
// @retail 0x3359d0
DWORD c_remote_talker::get_first_priority()
{
	DWORD result = k_priority_mute;
	for (DWORD i = 0; i < k_port_count + 1; i++)
		if (priorities[i] < result)
			result = priorities[i];
	return result;
}

// Sets the priority for a port, or for the speakers with port 4; the lower the number, the more important. k_priority_mute
// makes the talker silent there, any other number makes a silent one heard again. Returns the error of the sound library, or
// E_FAIL for a wrong port; as in the original the interrupt level stays raised after an E_FAIL for the port. Ports 5 to 7
// count as wrong only as long as the speakers have few mix bins; else the number is written after `priorities`, over `pairs`
// or `mixbins`.
// @retail 0x3359ea
HRESULT c_remote_talker::set_playback_priority(DWORD port, DWORD priority)
{
	HRESULT result;
	DWORD i;
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	if (port >= mixbins.count)
	{
		result = E_FAIL;
		goto done;
	}
	if (port < k_speakers)
	{
		if (priority == k_priority_mute)
			pairs[port].volume = k_volume_silent;
		else if (priorities[port] == k_priority_mute)
			pairs[port].volume = 0;
	}
	else
	{
		if (priority == k_priority_mute)
		{
			for (i = k_speakers; i < mixbins.count; i++)
				pairs[i].volume = k_volume_silent;
		}
		else if (priorities[port] == k_priority_mute)
		{
			for (i = k_speakers; i < mixbins.count; i++)
				pairs[i].volume = 0;
		}
	}
	c_media_object *output = stream;
	result = sound_stream_set_mixbins(output, &mixbins);
	priorities[port] = priority;
	KfLowerIrql(irql);
done:
	return result;
}

// Chooses the mix bins and volumes for a port: one for a headphone, up to four for the speakers with port 4 (or any higher
// number). Returns the error of the sound library, or E_FAIL for a wrong number of mix bins; as in the original the interrupt
// level stays raised after that E_FAIL.
// @retail 0x335a93
HRESULT c_remote_talker::set_mixbin_mapping(DWORD port, const _DSMIXBINS *in)
{
	HRESULT result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	if (port < k_speakers)
	{
		if (in->count != 1)
		{
			result = E_FAIL;
			goto done;
		}
		pairs[port].mixbin = in->pairs[0].mixbin;
		pairs[port].volume = in->pairs[0].volume;
	}
	else
	{
		if (in->count > k_max_speaker_bins)
		{
			result = E_FAIL;
			goto done;
		}
		for (DWORD i = 0; i < in->count; i++)
		{
			pairs[k_speakers + i].mixbin = in->pairs[i].mixbin;
			pairs[k_speakers + i].volume = in->pairs[i].volume;
		}
		mixbins.count = in->count + k_speakers;
	}
	c_media_object *output = stream;
	result = sound_stream_set_mixbins(output, &mixbins);
	KfLowerIrql(irql);
done:
	return result;
}

// Makes the talker silent in the headphone of a port, until unmute_port; `pairs` keeps the volume. As in the original all other
// headphones get their volume from `pairs`, so one that was made silent before is heard again.
// @retail 0x335b34
void c_remote_talker::mute_port(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_mixbin_volume silent[k_port_count];
	_DSMIXBINS bins;

	for (DWORD i = 0; i < k_port_count; i++)
	{
		silent[i].mixbin = pairs[i].mixbin;
		silent[i].volume = i == port ? k_volume_silent : pairs[i].volume;
	}
	bins.count = k_port_count;
	bins.pairs = silent;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

// Gives all headphones their volume from `pairs` back. As in the original not only the one of `port`: also those that
// mute_port made silent for local talkers who are still in another mode.
// @retail 0x335b9e
void c_remote_talker::unmute_port(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	_DSMIXBINS bins;

	bins.count = k_port_count;
	bins.pairs = pairs;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

// Waits until the stream has stopped and starts it with two packets of silence, or as many of them as it takes.
// @retail 0x335bd6
void c_remote_talker::start_stream()
{
	DWORD status = 0;
	wait_until_stopped(&status);
	sound_run_events();
	sound_stream_set_headroom(stream, 0);

	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memset(stream_buffer, 0, k_stream_packet_count * k_stream_packet_size);
	for (DWORD i = 0; i < k_stream_packet_count; i++)
	{
		stream->get_status(&status);
		if (status & k_stream_takes_packets)
		{
			s_media_packet out;
			get_stream_packet(&out, i);
			stream->add_packet(&out, 0);
		}
	}
	KfLowerIrql(irql);
}

// Begins to play a mail of `size` bytes, in the headphone or, with `speakers`, in the center speaker. `data` must stay until
// the end. E_FAIL if it is not a mail or if another one is still open, E_OUTOFMEMORY without memory for the codec, or the
// error of the sound library. As in the original the decoder stays open after a wrong header or an error of the sound
// library, because finish_mail closes it only for a mail that was played: after one bad mail this port plays no other, until
// the mode is shut down.
// @retail 0x335c63
HRESULT c_remote_talker::play_mail(DWORD size, const byte *data, BOOL speakers)
{
	HRESULT result = mail_decoder->open(data, size);
	if (SUCCEEDED(result))
	{
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		s_mixbin_volume pair;
		_DSMIXBINS bins;
		const _DSMIXBINS *used;
		if (speakers)
		{
			pair.mixbin = _mixbin_front_center;
			pair.volume = mixbins.pairs[0].volume;
			bins.count = 1;
			bins.pairs = &pair;
			used = &bins;
		}
		else
			used = &mixbins;
		c_media_object *output = stream;
		result = sound_stream_set_mixbins(output, used);
		mail_part = 0;
		KfLowerIrql(irql);
		if (SUCCEEDED(result))
		{
			state = _mail_playing;
			memset(samples, 0, k_mail_frames * k_stream_packet_size);
			start_stream();
		}
	}
	return result;
}

// Ends the mail that is played; finish_mail must follow.
// @retail 0x335cf1
void c_remote_talker::stop_mail()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (state == _mail_playing)
	{
		state = _mail_ending;
		sound_stream_flush_at(stream, 0, k_flush_later);
	}
	KfLowerIrql(irql);
}

// Closes the decoder of a mail that has ended.
// @retail 0x335d22
void c_remote_talker::finish_mail()
{
	if (state == _mail_ending)
	{
		state = _mail_idle;
		mail_decoder->close();
	}
}

// The stream has played a packet: hands over the next frame.
// @retail 0x335d38
void c_remote_talker::chat_packet_done(void *context)
{
	s_media_packet out;
	get_stream_packet(&out, (DWORD)context);
	memcpy(out.buffer, samples + k_stream_packet_size, out.size);
	stream->add_packet(&out, 0);
}

// Callback of the stream, for chat and loopback. Nothing happens if the packet was not played.
// @retail 0x335d82
void __stdcall c_remote_talker::chat_callback(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((c_remote_talker *)talker)->chat_packet_done(context);
}

// Callback of the stream, for mails. Nothing happens if the packet was not played.
// @retail 0x335d99
void __stdcall c_remote_talker::mail_callback(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((c_remote_talker *)talker)->mail_packet_done(context);
}

// Makes the stream, 16 bits and 8,000 samples per second, with room for `max_pairs` outputs and for `frame_count` decoded
// frames. With more than two frames the stream is for mails. E_OUTOFMEMORY or the error of the sound library; the caller
// frees what was made.
// @retail 0x335db0
HRESULT c_remote_talker::open_stream(_DSMIXBINS *in, DWORD max_pairs, DWORD frame_count)
{
	HRESULT result;
	s_wave_format format = {0};
	s_stream_description description = {0};

	pairs = (s_mixbin_volume *)voice_engine_allocate(max_pairs * sizeof(s_mixbin_volume), k_tag_buffers);
	if (pairs == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	mixbins.count = in->count;
	mixbins.pairs = pairs;
	for (DWORD i = 0; i < in->count; i++)
	{
		pairs[i].mixbin = in->pairs[i].mixbin;
		pairs[i].volume = in->pairs[i].volume;
	}
	DWORD size = frame_count * k_stream_packet_size;
	samples = (byte *)voice_engine_allocate(size, k_tag_buffers);
	if (samples == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(samples, 0, size);
	stream_buffer = (byte *)voice_engine_allocate(k_stream_packet_count * k_stream_packet_size, k_tag_buffers);
	if (stream_buffer == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	format.extra_size = 0;
	format.channels = 1;
	format.samples_per_second = k_stream_rate;
	format.bits_per_sample = 16;
	format.block_align = 2;
	format.bytes_per_second = k_stream_rate * 2;
	format.tag = WAVE_FORMAT_PCM;
	description.packet_count = k_stream_packet_count;
	description.format = &format;
	description.mixbins = in;
	description.flags = k_voice_packets_at_once;
	description.context = this;
	description.callback = frame_count > k_decoded_frames ? mail_callback : chat_callback;
	result = sound_create_stream(&description, &stream);
	if (SUCCEEDED(result))
		sound_stream_set_headroom(stream, 0);
done:
	return result;
}

// Two steps of prepare_chat and prepare_loopback, which go to `done` after an error. The decoder and the queue, with the settings that both have:
#define MAKE_CHAT_DECODER_AND_QUEUE \
	decoder = new c_chat_decoder; \
	if (decoder == 0) \
	{ \
		result = E_OUTOFMEMORY; \
		goto done; \
	} \
	result = decoder->open(); \
	if (FAILED(result)) \
		goto done; \
	queue = new c_packet_queue; \
	if (queue == 0) \
	{ \
		result = E_OUTOFMEMORY; \
		goto done; \
	} \
	memset(&settings, 0, sizeof(settings)); \
	settings.packet_size = k_chat_packet_size; \
	settings.max_out_of_range = g_voice_engine->params.max_out_of_range;
// The queue with all settings, and the packet that is decoded next:
#define OPEN_QUEUE_AND_MAKE_PACKET \
	result = queue->open(&settings); \
	if (FAILED(result)) \
		goto done; \
	packet = (byte *)voice_engine_allocate(k_chat_packet_size, k_tag_buffers); \
	if (packet == 0) \
	{ \
		result = E_OUTOFMEMORY; \
		goto done; \
	} \
	memset(packet, 0, k_chat_packet_size);

// Makes what the chat mode needs: stream, decoder, queue and the buffer for a packet. An error of a step is returned after
// everything was freed.
// @retail 0x335ef0
HRESULT c_remote_talker::prepare_chat(_DSMIXBINS *in)
{
	HRESULT result;
	s_queue_settings settings;

	for (DWORD i = 0; i < k_port_count + 1; i++)
		priorities[i] = k_priority_mute;
	result = open_stream(in, k_port_count + k_max_speaker_bins, k_decoded_frames);
	if (FAILED(result))
		goto done;
	MAKE_CHAT_DECODER_AND_QUEUE
	OPEN_QUEUE_AND_MAKE_PACKET
done:
	if (FAILED(result))
		shut_down_chat();
	return result;
}

// Frees what the mail mode needed.
// @retail 0x335fc8
void c_remote_talker::shut_down_mail()
{
	close_stream();
	if (mail_decoder)
	{
		delete mail_decoder;
		mail_decoder = 0;
	}
	voice_engine_free(packet, k_tag_buffers);
	packet = 0;
	voice_engine_free(samples, k_tag_buffers);
	samples = 0;
}

// Makes what the loopback mode needs and starts the stream. The queue begins with a delay of 40 ms and may choose up to 80.
// An error of a step is returned after everything was freed.
// @retail 0x336000
HRESULT c_remote_talker::prepare_loopback(_DSMIXBINS *in)
{
	HRESULT result;
	s_queue_settings settings;

	result = open_stream(in, 1, k_decoded_frames);
	if (FAILED(result))
		goto done;
	MAKE_CHAT_DECODER_AND_QUEUE
	settings.initial_delay = 40;
	settings.min_delay = 40;
	settings.max_delay = 80;
	OPEN_QUEUE_AND_MAKE_PACKET
	memset(stream_buffer, 0, k_stream_packet_count * k_stream_packet_size);
	for (DWORD i = 0; i < k_stream_packet_count; i++)
	{
		s_media_packet out;
		get_stream_packet(&out, i);
		stream->add_packet(&out, 0);
	}
done:
	if (FAILED(result))
		shut_down_chat();
	return result;
}

// Makes what the mail mode needs. An error of a step is returned after everything was freed. `packet` is not needed in this
// mode; it is only cleared, here and by `reset`.
// @retail 0x336116
HRESULT c_remote_talker::prepare_mail(_DSMIXBINS *in)
{
	HRESULT result;

	result = open_stream(in, 1, k_mail_frames);
	if (FAILED(result))
		goto done;
	mail_decoder = new c_mail_decoder;
	if (mail_decoder == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	packet = (byte *)voice_engine_allocate(k_mail_packet_buffer_size, k_tag_buffers);
	if (packet == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(packet, 0, k_chat_packet_size);
done:
	if (FAILED(result))
		shut_down_mail();
	return result;
}
