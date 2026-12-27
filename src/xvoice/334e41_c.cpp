// Voice engine, remote talker: its sound stream, volumes by port, chat packets from the queue to the decoder, voice mail
// playback, set-up for each mode.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

void CRemoteTalker::Reset()
{
	if (queue)
		queue->Flush();
	talking = 0;
	field_48 = 0;
	packet_size = 0;
	memset(packet, 0, 10);
	memset(samples, 0, 0x280);
	memset(&xuid, 0, sizeof(xuid));
	index = -1;
	memset(priorities, 0xff, sizeof(priorities));
}

void CRemoteTalker::ShutdownStream()
{
	if (stream)
	{
		sound_stream_flush_at(stream, 0, 1);
		DWORD status = 0;
		do
		{
			sound_run_events();
			stream->GetStatus(&status);
		} while (status & 0x10000);
		stream->Release();
		stream = 0;
	}
	XHVSysFree(stream_buffer, 0x21);
	stream_buffer = 0;
	XHVSysFree(pairs, 0x21);
	pairs = 0;
}

void CRemoteTalker::ShutdownVoiceChatMode()
{
	ShutdownStream();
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
	XHVSysFree(packet, 0x21);
	packet = 0;
	XHVSysFree(samples, 0x21);
	samples = 0;
}

HRESULT CRemoteTalker::SubmitIncomingVoicePacket(void *data, DWORD size)
{
	HRESULT result = 0;
	DWORD count = size / 10;
	for (DWORD i = 0; i < count; i++)
		result = queue->InputProcess((byte *)data + i * 10);
	return result;
}

void CRemoteTalker::GetStreamPacket(_XMEDIAPACKET *out, DWORD number)
{
	memset(out, 0, sizeof(*out));
	out->buffer = stream_buffer + number * 0x140;
	out->size = 0x140;
	out->context = (void *)number;
	memset(out->buffer, 0, 0x140);
}

void CRemoteTalker::QueryQueueForOutput()
{
	if (SUCCEEDED(queue->OutputProcess(packet, &packet_size)))
		field_48 = 1;
	else
		packet_size = 0;
}

void CRemoteTalker::DecompressVoiceChatPacketForPlayback()
{
	decoder->Process(packet, samples);
	talking = 1;
}

void CRemoteTalker::StreamCallbackTriggerPacketsWork(void *context)
{
	if (state == 2)
	{
		_XMEDIAPACKET out;
		GetStreamPacket(&out, (DWORD)context);
		memcpy(out.buffer, samples + field_58 * 0x140, out.size);
		field_58 = (field_58 + 1) % 3;
		stream->Process(&out, 0);
		if (field_58 == 0)
		{
			KFLOATING_SAVE save;
			memset(samples, 0, 0x3c0);
			KeSaveFloatingPointState(&save);
			HRESULT result = mail_decoder->Process(samples, 0x3c0);
			KeRestoreFloatingPointState(&save);
			if (result == 1)
			{
				state = 3;
				sound_stream_flush_at(stream, 0, 1);
			}
			else
				field_58 = 0;
		}
	}
}

void CRemoteTalker::LoopbackModeProcessFrame()
{
	if (queue->IsHWMReached())
	{
		memcpy(samples + 0x140, samples, 0x140);
		QueryQueueForOutput();
		DecompressVoiceChatPacketForPlayback();
	}
}

DWORD CRemoteTalker::GetFirstPriority()
{
	DWORD result = -1;
	for (DWORD i = 0; i < 5; i++)
		if (priorities[i] < result)
			result = priorities[i];
	return result;
}

HRESULT CRemoteTalker::SetPlaybackPriority(DWORD port, DWORD priority)
{
	HRESULT result;
	DWORD i;
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	if (port >= mixbins.count)
	{
		result = E_FAIL_;
		goto done;
	}
	if (port < 4)
	{
		if (priority == -1)
			pairs[port].volume = -10000;
		else if (priorities[port] == -1)
			pairs[port].volume = 0;
	}
	else
	{
		if (priority == -1)
		{
			for (i = 4; i < mixbins.count; i++)
				pairs[i].volume = -10000;
		}
		else if (priorities[port] == -1)
		{
			for (i = 4; i < mixbins.count; i++)
				pairs[i].volume = 0;
		}
	}
	IMediaObject *output = stream;
	result = sound_stream_set_mixbins(output, &mixbins);
	priorities[port] = priority;
	KfLowerIrql(irql);
done:
	return result;
}

HRESULT CRemoteTalker::SetMixBinMapping(DWORD port, const _DSMIXBINS *in)
{
	HRESULT result;
	KIRQL irql = KeRaiseIrqlToDpcLevel();

	if (port < 4)
	{
		if (in->count != 1)
		{
			result = E_FAIL_;
			goto done;
		}
		pairs[port].mixbin = in->pairs[0].mixbin;
		pairs[port].volume = in->pairs[0].volume;
	}
	else
	{
		if (in->count > 4)
		{
			result = E_FAIL_;
			goto done;
		}
		for (DWORD i = 0; i < in->count; i++)
		{
			pairs[4 + i].mixbin = in->pairs[i].mixbin;
			pairs[4 + i].volume = in->pairs[i].volume;
		}
		mixbins.count = in->count + 4;
	}
	IMediaObject *output = stream;
	result = sound_stream_set_mixbins(output, &mixbins);
	KfLowerIrql(irql);
done:
	return result;
}

void CRemoteTalker::Suspend(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_mixbin_volume silent[4];
	_DSMIXBINS bins;

	for (DWORD i = 0; i < 4; i++)
	{
		silent[i].mixbin = pairs[i].mixbin;
		silent[i].volume = i == port ? -10000 : pairs[i].volume;
	}
	bins.count = 4;
	bins.pairs = silent;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

void CRemoteTalker::Restart(DWORD port)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	_DSMIXBINS bins;

	bins.count = 4;
	bins.pairs = pairs;
	sound_stream_set_mixbin_volumes(stream, &bins);
	KfLowerIrql(irql);
}

void CRemoteTalker::StartStream()
{
	DWORD status = 0;
	do
	{
		sound_run_events();
		stream->GetStatus(&status);
	} while (status & 0x10000);
	sound_run_events();
	sound_stream_set_headroom(stream, 0);

	KIRQL irql = KeRaiseIrqlToDpcLevel();
	memset(stream_buffer, 0, 0x280);
	for (DWORD i = 0; i < 2; i++)
	{
		stream->GetStatus(&status);
		if (status & 1)
		{
			_XMEDIAPACKET out;
			GetStreamPacket(&out, i);
			stream->Process(&out, 0);
		}
	}
	KfLowerIrql(irql);
}

HRESULT CRemoteTalker::function_335c63(DWORD size, const byte *data, BOOL headphone)
{
	HRESULT result = mail_decoder->InitDecoderFromWAVStream(data, size);
	if (SUCCEEDED(result))
	{
		KIRQL irql = KeRaiseIrqlToDpcLevel();
		s_mixbin_volume pair;
		_DSMIXBINS bins;
		const _DSMIXBINS *used;
		if (headphone)
		{
			pair.mixbin = 2;
			pair.volume = mixbins.pairs[0].volume;
			bins.count = 1;
			bins.pairs = &pair;
			used = &bins;
		}
		else
			used = &mixbins;
		IMediaObject *output = stream;
		result = sound_stream_set_mixbins(output, used);
		field_58 = 0;
		KfLowerIrql(irql);
		if (SUCCEEDED(result))
		{
			state = 2;
			memset(samples, 0, 0x3c0);
			StartStream();
		}
	}
	return result;
}

void CRemoteTalker::function_335cf1()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (state == 2)
	{
		state = 3;
		sound_stream_flush_at(stream, 0, 1);
	}
	KfLowerIrql(irql);
}

void CRemoteTalker::function_335d22()
{
	if (state == 3)
	{
		state = 4;
		mail_decoder->function_337262();
	}
}

void CRemoteTalker::StreamCallbackDoubleBufferingWork(void *context)
{
	_XMEDIAPACKET out;
	GetStreamPacket(&out, (DWORD)context);
	memcpy(out.buffer, samples + 0x140, out.size);
	stream->Process(&out, 0);
}

void __stdcall CRemoteTalker::function_335d82(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((CRemoteTalker *)talker)->StreamCallbackDoubleBufferingWork(context);
}

void __stdcall CRemoteTalker::function_335d99(void *talker, void *context, DWORD status)
{
	if (status == 0)
		((CRemoteTalker *)talker)->StreamCallbackTriggerPacketsWork(context);
}

HRESULT CRemoteTalker::InitializeStream(_DSMIXBINS *in, DWORD max_pairs, DWORD buffer_count)
{
	HRESULT result;
	s_wave_format format = {0};
	s_stream_description description = {0};

	pairs = (s_mixbin_volume *)XHVSysAlloc(max_pairs * sizeof(s_mixbin_volume), 0x21);
	if (pairs == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	mixbins.count = in->count;
	mixbins.pairs = pairs;
	for (DWORD i = 0; i < in->count; i++)
	{
		pairs[i].mixbin = in->pairs[i].mixbin;
		pairs[i].volume = in->pairs[i].volume;
	}
	DWORD size = buffer_count * 0x140;
	samples = (byte *)XHVSysAlloc(size, 0x21);
	if (samples == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(samples, 0, size);
	stream_buffer = (byte *)XHVSysAlloc(0x280, 0x21);
	if (stream_buffer == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}

	format.extra_size = 0;
	format.channels = 1;
	format.samples_per_second = 8000;
	format.bits_per_sample = 16;
	format.block_align = 2;
	format.bytes_per_second = 16000;
	format.tag = 1;
	description.packet_count = 2;
	description.format = &format;
	description.mixbins = in;
	description.flags = 0x40000000;
	description.context = this;
	description.callback = buffer_count > 2 ? function_335d99 : function_335d82;
	result = sound_create_stream(&description, &stream);
	if (SUCCEEDED(result))
		sound_stream_set_headroom(stream, 0);
done:
	return result;
}

HRESULT CRemoteTalker::InitializeVoiceChatMode(_DSMIXBINS *in)
{
	HRESULT result;
	QueueConfig config;

	for (DWORD i = 0; i < 5; i++)
		priorities[i] = -1;
	result = InitializeStream(in, 8, 2);
	if (FAILED(result))
		goto done;
	decoder = new CVoiceDecoder;
	if (decoder == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	result = decoder->InitDecoder();
	if (FAILED(result))
		goto done;
	queue = new CNetworkQueue;
	if (queue == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(&config, 0, sizeof(config));
	config.packet_size = 10;
	config.field_20 = data_48428c->params.field_18;
	result = queue->InitializeQueue(&config);
	if (FAILED(result))
		goto done;
	packet = (byte *)XHVSysAlloc(10, 0x21);
	if (packet == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(packet, 0, 10);
done:
	if (FAILED(result))
		ShutdownVoiceChatMode();
	return result;
}

void CRemoteTalker::ShutdownVoiceMailMode()
{
	ShutdownStream();
	if (mail_decoder)
	{
		delete mail_decoder;
		mail_decoder = 0;
	}
	XHVSysFree(packet, 0x21);
	packet = 0;
	XHVSysFree(samples, 0x21);
	samples = 0;
}

HRESULT CRemoteTalker::InitializeLoopbackMode(_DSMIXBINS *in)
{
	HRESULT result;
	QueueConfig config;

	result = InitializeStream(in, 1, 2);
	if (FAILED(result))
		goto done;
	decoder = new CVoiceDecoder;
	if (decoder == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	result = decoder->InitDecoder();
	if (FAILED(result))
		goto done;
	queue = new CNetworkQueue;
	if (queue == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(&config, 0, sizeof(config));
	config.packet_size = 10;
	config.field_20 = data_48428c->params.field_18;
	config.field_10 = 40;
	config.field_c = 40;
	config.field_8 = 80;
	result = queue->InitializeQueue(&config);
	if (FAILED(result))
		goto done;
	packet = (byte *)XHVSysAlloc(10, 0x21);
	if (packet == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(packet, 0, 10);
	memset(stream_buffer, 0, 0x280);
	for (DWORD i = 0; i < 2; i++)
	{
		_XMEDIAPACKET out;
		GetStreamPacket(&out, i);
		stream->Process(&out, 0);
	}
done:
	if (FAILED(result))
		ShutdownVoiceChatMode();
	return result;
}

HRESULT CRemoteTalker::function_336116(_DSMIXBINS *in)
{
	HRESULT result;

	result = InitializeStream(in, 1, 3);
	if (FAILED(result))
		goto done;
	mail_decoder = new CWMAVoiceDecoder;
	if (mail_decoder == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	packet = (byte *)XHVSysAlloc(0xbb, 0x21);
	if (packet == 0)
	{
		result = E_NOMEMORY_;
		goto done;
	}
	memset(packet, 0, 10);
done:
	if (FAILED(result))
		ShutdownVoiceMailMode();
	return result;
}
