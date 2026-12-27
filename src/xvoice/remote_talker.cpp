// A remote talker: the stream that plays him, his volume for each port, and what he needs in each mode.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// Forgets who it was and what it was to play; it can be used for another one.
// @retail 0x3356e8
void c_remote_talker::reset()
{
	if (queue)
		queue->flush();
	talking = 0;
	has_received = 0;
	packet_size = 0;
	memset(packet, 0, CHAT_PACKET_SIZE);
	memset(samples, 0, 2 * STREAM_PACKET_SIZE);
	memset(&xuid, 0, sizeof(xuid));
	index = NOT_USED;
	memset(priorities, 0xff, sizeof(priorities));
}

// Ends the stream, waits until it has stopped, and frees its memory.
// @retail 0x33572e
void c_remote_talker::close_stream()
{
	if (stream)
	{
		sound_stream_flush_at(stream, 0, FLUSH_LATER);
		DWORD status = 0;
		do
		{
			sound_run_events();
			stream->get_status(&status);
		} while (status & STREAM_PLAYING);
		stream->release();
		stream = 0;
	}
	voice_engine_free(stream_buffer, TAG_BUFFERS);
	stream_buffer = 0;
	voice_engine_free(pairs, TAG_BUFFERS);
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
	voice_engine_free(packet, TAG_BUFFERS);
	packet = 0;
	voice_engine_free(samples, TAG_BUFFERS);
	samples = 0;
}

// Puts chat packets of 10 bytes into the queue. Returns what the queue says to the last one, see c_packet_queue::add_packet.
// @retail 0x335838
HRESULT c_remote_talker::submit_packets(void *data, DWORD size)
{
	HRESULT result = 0;
	DWORD count = size / CHAT_PACKET_SIZE;
	for (DWORD i = 0; i < count; i++)
		result = queue->add_packet((byte *)data + i * CHAT_PACKET_SIZE);
	return result;
}

// Describes one of the two packets of the stream and fills it with silence.
// @retail 0x33586d
void c_remote_talker::get_stream_packet(s_media_packet *out, DWORD number)
{
	memset(out, 0, sizeof(*out));
	out->buffer = stream_buffer + number * STREAM_PACKET_SIZE;
	out->size = STREAM_PACKET_SIZE;
	out->context = (void *)number;
	memset(out->buffer, 0, STREAM_PACKET_SIZE);
}

// Takes the next packet from the queue; packet_size is 0 if there is none.
// @retail 0x3358a5
void c_remote_talker::fetch_packet()
{
	if (SUCCEEDED(queue->take_packet(packet, &packet_size)))
		has_received = 1;
	else
		packet_size = 0;
}

// Decodes the packet to the frame that is played after the current one.
// @retail 0x3358cb
void c_remote_talker::decode_packet()
{
	decoder->decode(packet, samples);
	talking = 1;
}

// The stream has played a packet of a mail: hands over the next 20 ms. After every third packet the next 60 ms are decoded; at
// the end of the mail the stream stops.
// @retail 0x3358e5
void c_remote_talker::mail_packet_done(void *context)
{
	if (state == MAIL_PLAYING)
	{
		s_media_packet out;
		get_stream_packet(&out, (DWORD)context);
		memcpy(out.buffer, samples + mail_part * STREAM_PACKET_SIZE, out.size);
		mail_part = (mail_part + 1) % MAIL_FRAMES;
		stream->add_packet(&out, 0);
		if (mail_part == 0)
		{
			KFLOATING_SAVE save;
			memset(samples, 0, MAIL_FRAMES * STREAM_PACKET_SIZE);
			KeSaveFloatingPointState(&save);
			HRESULT result = mail_decoder->decode(samples, MAIL_FRAMES * STREAM_PACKET_SIZE);
			KeRestoreFloatingPointState(&save);
			if (result == 1)
			{
				state = MAIL_ENDING;
				sound_stream_flush_at(stream, 0, FLUSH_LATER);
			}
			else
				mail_part = 0;
		}
	}
}

// Takes the next packet, if one has waited long enough, and decodes it.
// @retail 0x33599e
void c_remote_talker::process_loopback_frame()
{
	if (queue->is_delay_over())
	{
		memcpy(samples + STREAM_PACKET_SIZE, samples, STREAM_PACKET_SIZE);
		fetch_packet();
		decode_packet();
	}
}

// The lowest, that is the best, of the priorities for all ports.
// @retail 0x3359d0
DWORD c_remote_talker::get_first_priority()
{
	DWORD result = PRIORITY_MUTE;
	for (DWORD i = 0; i < PORT_COUNT + 1; i++)
		if (priorities[i] < result)
			result = priorities[i];
	return result;
}

// Sets the priority for a port, or for the speakers with port 4; the lower the number, the more important. PRIORITY_MUTE makes
// him silent there. Returns the error of the sound library, or E_FAIL for a wrong port; as in the original the interrupt level
// stays raised after that.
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
	if (port < SPEAKERS)
	{
		if (priority == PRIORITY_MUTE)
			pairs[port].volume = VOLUME_SILENT;
		else if (priorities[port] == PRIORITY_MUTE)
			pairs[port].volume = 0;
	}
	else
	{
		if (priority == PRIORITY_MUTE)
		{
			for (i = SPEAKERS; i < mixbins.count; i++)
				pairs[i].volume = VOLUME_SILENT;
		}
		else if (priorities[port] == PRIORITY_MUTE)
		{
			for (i = SPEAKERS; i < mixbins.count; i++)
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

// Chooses the mix bins and volumes for a port, one for a headphone, up to four for the speakers with port 4. Returns the error
// of the sound library, or E_FAIL for a wrong number; as in the original the interrupt level stays raised after that.
// @retail 0x335a93
HRESULT c_remote_talker::set_mixbin_mapping(DWORD port, const _DSMIXBINS *in)
{
	HRESULT result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	if (port < SPEAKERS)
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
		if (in->count > MAX_SPEAKER_BINS)
		{
			result = E_FAIL;
			goto done;
		}
		for (DWORD i = 0; i < in->count; i++)
		{
			pairs[SPEAKERS + i].mixbin = in->pairs[i].mixbin;
			pairs[SPEAKERS + i].volume = in->pairs[i].volume;
		}
		mixbins.count = in->count + SPEAKERS;
	}
	c_media_object *output = stream;
	result = sound_stream_set_mixbins(output, &mixbins);
	KfLowerIrql(irql);
done:
	return result;
}

// Makes him silent in the headphone of a port for the moment.
// @retail 0x335b34
void c_remote_talker::mute_port(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_mixbin_volume silent[PORT_COUNT];
	_DSMIXBINS bins;

	for (DWORD i = 0; i < PORT_COUNT; i++)
	{
		silent[i].mixbin = pairs[i].mixbin;
		silent[i].volume = i == port ? VOLUME_SILENT : pairs[i].volume;
	}
	bins.count = PORT_COUNT;
	bins.pairs = silent;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

// Gives all headphones their volume back.
// @retail 0x335b9e
void c_remote_talker::unmute_port(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	_DSMIXBINS bins;

	bins.count = PORT_COUNT;
	bins.pairs = pairs;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

// Waits until the stream has stopped and starts it with two packets of silence.
// @retail 0x335bd6
void c_remote_talker::start_stream()
{
	DWORD status = 0;
	do
	{
		sound_run_events();
		stream->get_status(&status);
	} while (status & STREAM_PLAYING);
	sound_run_events();
	sound_stream_set_headroom(stream, 0);

	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memset(stream_buffer, 0, 2 * STREAM_PACKET_SIZE);
	for (DWORD i = 0; i < STREAM_PACKET_COUNT; i++)
	{
		stream->get_status(&status);
		if (status & STREAM_TAKES_PACKETS)
		{
			s_media_packet out;
			get_stream_packet(&out, i);
			stream->add_packet(&out, 0);
		}
	}
	KfLowerIrql(irql);
}

// Begins to play a mail of `size` bytes, in the headphone or, with `speakers`, in the center speaker. Fails if it is not a mail,
// or with the error of the sound library.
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
			pair.mixbin = MIXBIN_FRONT_CENTER;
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
			state = MAIL_PLAYING;
			memset(samples, 0, MAIL_FRAMES * STREAM_PACKET_SIZE);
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
	if (state == MAIL_PLAYING)
	{
		state = MAIL_ENDING;
		sound_stream_flush_at(stream, 0, FLUSH_LATER);
	}
	KfLowerIrql(irql);
}

// Closes the decoder of a mail that has ended.
// @retail 0x335d22
void c_remote_talker::finish_mail()
{
	if (state == MAIL_ENDING)
	{
		state = MAIL_IDLE;
		mail_decoder->close();
	}
}

// The stream has played a packet: hands over the next frame.
// @retail 0x335d38
void c_remote_talker::chat_packet_done(void *context)
{
	s_media_packet out;
	get_stream_packet(&out, (DWORD)context);
	memcpy(out.buffer, samples + STREAM_PACKET_SIZE, out.size);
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

// Makes the stream, 16 bits and 8,000 samples per second, with room for `max_pairs` outputs, and for `buffer_count` decoded
// frames. With more than two it plays mails. E_OUTOFMEMORY or the error of the sound library; the caller frees what was made.
// @retail 0x335db0
HRESULT c_remote_talker::open_stream(_DSMIXBINS *in, DWORD max_pairs, DWORD buffer_count)
{
	HRESULT result;
	s_wave_format format = {0};
	s_stream_description description = {0};

	pairs = (s_mixbin_volume *)voice_engine_allocate(max_pairs * sizeof(s_mixbin_volume), TAG_BUFFERS);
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
	DWORD size = buffer_count * STREAM_PACKET_SIZE;
	samples = (byte *)voice_engine_allocate(size, TAG_BUFFERS);
	if (samples == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(samples, 0, size);
	stream_buffer = (byte *)voice_engine_allocate(STREAM_PACKET_COUNT * STREAM_PACKET_SIZE, TAG_BUFFERS);
	if (stream_buffer == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}

	format.extra_size = 0;
	format.channels = 1;
	format.samples_per_second = 8000;
	format.bits_per_sample = 16;
	format.block_align = 2;
	format.bytes_per_second = 16000;
	format.tag = WAVE_FORMAT_PCM;
	description.packet_count = STREAM_PACKET_COUNT;
	description.format = &format;
	description.mixbins = in;
	description.flags = VOICE_PACKETS_AT_ONCE;
	description.context = this;
	description.callback = buffer_count > 2 ? mail_callback : chat_callback;
	result = sound_create_stream(&description, &stream);
	if (SUCCEEDED(result))
		sound_stream_set_headroom(stream, 0);
done:
	return result;
}

// Makes what the chat mode needs: stream, decoder and queue. An error of a step is returned after everything was freed.
// @retail 0x335ef0
HRESULT c_remote_talker::prepare_chat(_DSMIXBINS *in)
{
	HRESULT result;
	s_queue_settings config;

	for (DWORD i = 0; i < PORT_COUNT + 1; i++)
		priorities[i] = PRIORITY_MUTE;
	result = open_stream(in, PORT_COUNT + MAX_SPEAKER_BINS, 2);
	if (FAILED(result))
		goto done;
	decoder = new c_chat_decoder;
	if (decoder == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = decoder->open();
	if (FAILED(result))
		goto done;
	queue = new c_packet_queue;
	if (queue == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(&config, 0, sizeof(config));
	config.packet_size = CHAT_PACKET_SIZE;
	config.max_out_of_range = g_voice_engine->params.max_out_of_range;
	result = queue->open(&config);
	if (FAILED(result))
		goto done;
	packet = (byte *)voice_engine_allocate(CHAT_PACKET_SIZE, TAG_BUFFERS);
	if (packet == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(packet, 0, CHAT_PACKET_SIZE);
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
	voice_engine_free(packet, TAG_BUFFERS);
	packet = 0;
	voice_engine_free(samples, TAG_BUFFERS);
	samples = 0;
}

// Makes what the loopback mode needs and starts the stream. The queue waits for 40 ms only. An error of a step is returned
// after everything was freed.
// @retail 0x336000
HRESULT c_remote_talker::prepare_loopback(_DSMIXBINS *in)
{
	HRESULT result;
	s_queue_settings config;

	result = open_stream(in, 1, 2);
	if (FAILED(result))
		goto done;
	decoder = new c_chat_decoder;
	if (decoder == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	result = decoder->open();
	if (FAILED(result))
		goto done;
	queue = new c_packet_queue;
	if (queue == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(&config, 0, sizeof(config));
	config.packet_size = CHAT_PACKET_SIZE;
	config.max_out_of_range = g_voice_engine->params.max_out_of_range;
	config.initial_delay = 40;
	config.min_delay = 40;
	config.max_delay = 80;
	result = queue->open(&config);
	if (FAILED(result))
		goto done;
	packet = (byte *)voice_engine_allocate(CHAT_PACKET_SIZE, TAG_BUFFERS);
	if (packet == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(packet, 0, CHAT_PACKET_SIZE);
	memset(stream_buffer, 0, 2 * STREAM_PACKET_SIZE);
	for (DWORD i = 0; i < STREAM_PACKET_COUNT; i++)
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

// Makes what the mail mode needs. An error of a step is returned after everything was freed.
// @retail 0x336116
HRESULT c_remote_talker::prepare_mail(_DSMIXBINS *in)
{
	HRESULT result;

	result = open_stream(in, 1, MAIL_FRAMES);
	if (FAILED(result))
		goto done;
	mail_decoder = new c_mail_decoder;
	if (mail_decoder == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	packet = (byte *)voice_engine_allocate(0xbb, TAG_BUFFERS);
	if (packet == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	memset(packet, 0, CHAT_PACKET_SIZE);
done:
	if (FAILED(result))
		shut_down_mail();
	return result;
}
