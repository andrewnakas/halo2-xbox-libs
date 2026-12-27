// The mail mode of the voice engine: recording and playing voice mail.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// See c_local_talker::prepare_mail.
// @retail 0x3340db
HRESULT c_mail_mode::prepare_talker(c_local_talker *talker)
{
	return talker->prepare_mail();
}

// See c_local_talker::shut_down_mail.
// @retail 0x3340e7
void c_mail_mode::release_talker(c_local_talker *talker)
{
	talker->shut_down_mail();
}

// True if the same work is queued already.
// @retail 0x3340f3
BOOL c_mail_mode::is_queued(DWORD type, void *value)
{
	DWORD i;
	for (i = 0; i < work_count; i++)
		if (work[i].type == type && work[i].value == value)
			break;
	return i != work_count;
}

// 0 if this is the engine's mail mode, else E_FAIL.
// @retail 0x334127
HRESULT c_mail_mode::check_enabled()
{
	return this == g_voice_engine->GetProcessingMode(MODE_MAIL) ? 0 : E_FAIL;
}

// Makes for each port a remote talker that plays mails in its headphone. Fails as the one of the loopback mode does.
// @retail 0x334148
HRESULT c_mail_mode::open_sound()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume pairs[PORT_COUNT];

	sound_create_device(0, &device, 0);
	if (device == 0)
		result = E_OUTOFMEMORY;
	else
	{
		for (DWORD i = 0; i < PORT_COUNT; i++)
		{
			_DSEFFECTMAP *map = g_voice_engine->GetEffectMap(i);
			if (map == 0)
				return E_FAIL;
			pairs[i].mixbin = MIXBIN_AT(map->state->output_offset);
			pairs[i].volume = 0;
		}
		mixbins.count = 1;
		remotes = new c_remote_talker[PORT_COUNT];
		if (remotes == 0)
			result = E_OUTOFMEMORY;
		else
			for (DWORD i = 0; i < PORT_COUNT && SUCCEEDED(result); i++)
			{
				mixbins.pairs = &pairs[i];
				result = remotes[i].prepare_mail(&mixbins);
			}
	}
	return result;
}

// Frees the list, the sound device and the remote talkers.
// @retail 0x334222
void c_mail_mode::shut_down()
{
	c_mode::shut_down();
	if (device)
	{
		sound_device_release(device);
		device = 0;
	}
	if (remotes)
	{
		for (DWORD i = 0; i < PORT_COUNT; i++)
			remotes[i].shut_down_mail();
		delete[] remotes;
		remotes = 0;
	}
}

// Does what process_frame has queued: encodes frames, finishes mails, and tells the title about mails that have ended.
// @retail 0x33426e
void c_mail_mode::do_work()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	DWORD count = work_count;
	memcpy(done, work, sizeof(work));
	memset(work, 0, count * sizeof(work[0]));
	work_count = 0;
	KfLowerIrql(irql);

	for (DWORD i = 0; i < count; i++)
	{
		c_local_talker *talker = (c_local_talker *)done[i].value;
		DWORD port = (DWORD)done[i].value;
		switch (done[i].type)
		{
		case MAIL_WORK_FRAME:
			talker->encode_mail();
			break;
		case MAIL_WORK_STOPPED:
			g_voice_engine->title->mail_stopped(talker->port);
			break;
		case MAIL_WORK_PLAYED:
			remotes[port].finish_mail();
			g_voice_engine->title->mail_stopped(port);
			break;
		case MAIL_WORK_RECORDED:
			talker->finish_mail();
			break;
		}
	}
}

// MODE_MAIL.
// @retail 0x334304
DWORD c_mail_mode::get_id()
{
	return MODE_MAIL;
}

// True.
// @retail 0x334308
BOOL c_mail_mode::uses_headphone()
{
	return 1;
}

// A local talker enters the mode and can record from now on.
// @retail 0x33430c
void c_mail_mode::add_talker(c_local_talker *talker)
{
	c_mode::add_talker(talker);
	talker->mail_state = MAIL_IDLE;
}

// Ends what the port does and begins to record into `buffer`, see c_local_talker::start_mail. A mail that was being recorded is
// finished first.
// @retail 0x334322
HRESULT c_mail_mode::record_mail(c_local_talker *talker, DWORD duration, DWORD size, byte *buffer)
{
	DWORD state = talker->mail_state;
	HRESULT result = stop_mail(talker, 0);
	if (state == MAIL_RECORDING)
		talker->finish_mail();
	if (SUCCEEDED(result))
		result = talker->start_mail(duration, size, buffer);
	return result;
}

// Ends what the port does and begins to play a mail, see c_remote_talker::play_mail. If the mail goes to the speakers, a
// recording goes on.
// @retail 0x334363
HRESULT c_mail_mode::play_mail(c_local_talker *talker, DWORD size, const byte *data, BOOL speakers)
{
	if (!speakers)
	{
		HRESULT result = stop_mail(talker, 0);
		if (FAILED(result))
			return result;
	}
	remotes[talker->port].finish_mail();
	return remotes[talker->port].play_mail(size, data, speakers);
}

// Queues the end of a mail that was played. If the queue is full, process_frame tries again; so it is with all work but the
// frames, which are lost.
// @retail 0x3343ae
void c_mail_mode::queue_playback_end(DWORD port)
{
	if (work_count < MAX_MAIL_WORK)
	{
		if (!is_queued(MAIL_WORK_PLAYED, (void *)port))
		{
			work[work_count].type = MAIL_WORK_PLAYED;
			work[work_count].value = (void *)port;
			work_count++;
		}
	}
}

// Queues the end of a mail that was recorded.
// @retail 0x3343ec
void c_mail_mode::queue_recording_end(c_local_talker *talker)
{
	if (work_count < MAX_MAIL_WORK)
	{
		if (!is_queued(MAIL_WORK_RECORDED, talker))
		{
			work[work_count].type = MAIL_WORK_RECORDED;
			work[work_count].value = talker;
			work_count++;
		}
	}
}

// Opens the mode with its sound. An error of a step is returned after everything was freed.
// @retail 0x33442a
HRESULT c_mail_mode::open()
{
	HRESULT result = c_mode::open();
	if (SUCCEEDED(result))
	{
		g_opens_headphones = 1;
		result = open_sound();
		memset(work, 0, sizeof(work));
		memset(done, 0, sizeof(done));
		work_count = 0;
	}
	if (FAILED(result))
		shut_down();
	return result;
}

// Queues a frame for encoding, or ends the mail if it has reached its duration.
// @retail 0x334476
void c_mail_mode::queue_frame(c_local_talker *talker)
{
	if (talker->count_mail_frame())
	{
		if (work_count < MAX_MAIL_WORK)
		{
			work[work_count].type = MAIL_WORK_FRAME;
			work[work_count].value = talker;
			work_count++;
		}
	}
	else
	{
		talker->stop_mail();
		queue_recording_end(talker);
	}
}

// Queues what is to be done when the title ends a mail: the title is told, and a recording is finished.
// @retail 0x3344bc
void c_mail_mode::queue_stop(c_local_talker *talker)
{
	if (work_count < MAX_MAIL_WORK)
	{
		if (talker->mail_state == MAIL_RECORDING)
		{
			if (!is_queued(MAIL_WORK_STOPPED, talker))
			{
				work[work_count].type = MAIL_WORK_STOPPED;
				work[work_count].value = talker;
				work_count++;
			}
			queue_recording_end(talker);
		}
		else if (!is_queued(MAIL_WORK_PLAYED, (void *)talker->port))
		{
			work[work_count].type = MAIL_WORK_PLAYED;
			work[work_count].value = (void *)talker->port;
			work_count++;
		}
	}
}

// A local talker leaves the mode; a mail that is being recorded ends.
// @retail 0x334531
void c_mail_mode::remove_talker(c_local_talker *talker)
{
	DWORD state = talker->mail_state;
	talker->stop_mail();
	talker->mail_state = MAIL_OFF;
	if (state == MAIL_RECORDING)
		queue_stop(talker);
	c_mode::remove_talker(talker);
}

// Ends recording and playing at a port. With `notify` the title is told by do_work. Returns 0.
// @retail 0x334563
HRESULT c_mail_mode::stop_mail(c_local_talker *talker, BOOL notify)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (notify)
		queue_stop(talker);
	HRESULT result = talker->stop_mail();
	if (SUCCEEDED(result))
		remotes[talker->port].stop_mail();
	KfLowerIrql(irql);
	return result;
}

// Takes a frame of all who record, and looks which mails have been played to their end.
// @retail 0x3345b5
void c_mail_mode::process_frame()
{
	DWORD i;
	for (i = 0; i < talker_count; i++)
	{
		c_local_talker *talker = talkers[i];
		if (talker->process_mail_frame())
			queue_frame(talker);
	}
	for (i = 0; i < PORT_COUNT; i++)
		if (remotes[i].state == MAIL_ENDING)
			queue_playback_end(i);
}
