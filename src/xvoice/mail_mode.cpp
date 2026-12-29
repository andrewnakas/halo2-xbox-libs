// The mail mode of the voice engine: recording and playing voice mail. record_mail and play_mail begin, process_frame queues
// the work every 20 ms, and do_work, in the title's thread, does it.
// @flags /O1 /Oi
#include "xhv_lib.h"
using namespace XHVNamespace;

// Makes what a local talker needs for voice mail: the headphone's buffer, and the mail encoder with its buffers. Returns E_OUTOFMEMORY without
// memory.
// @retail 0x3340db
HRESULT c_mail_mode::prepare_talker(c_local_talker *talker)
{
	return talker->prepare_mail();
}

// Deletes the mail encoder of a local talker.
// @retail 0x3340e7
void c_mail_mode::release_talker(c_local_talker *talker)
{
	talker->shut_down_mail();
}

// Returns true if the same work is queued already.
// @retail 0x3340f3
BOOL c_mail_mode::is_queued(DWORD type, void *value)
{
	DWORD i;
	for (i = 0; i < work_count; i++)
		if (work[i].type == type && work[i].value == value)
			break;
	return i != work_count;
}

// Queues work that must not be in the queue twice. The caller has looked whether there is room. A macro, since each use reads `value` again.
#define QUEUE_ONCE(kind, what) \
	if (!is_queued(kind, what)) \
	{ \
		work[work_count].type = kind; \
		work[work_count].value = what; \
		work_count++; \
	}

// Returns 0 if this is the engine's mail mode, else E_FAIL.
// @retail 0x334127
HRESULT c_mail_mode::check_enabled()
{
	return this == g_voice_engine->GetProcessingMode(k_mode_mail) ? 0 : E_FAIL;
}

// Makes for each port a remote talker that plays mails in its headphone. Returns E_OUTOFMEMORY, also without a sound device;
// E_FAIL if the title gave no map of its effects; or the error of a stream. The caller frees what was made.
// @retail 0x334148
HRESULT c_mail_mode::open_sound()
{
	HRESULT result = 0;
	_DSMIXBINS mixbins = {0};
	s_mixbin_volume entries[k_port_count];

	sound_create_device(0, &device, 0);
	if (device == 0)
		result = E_OUTOFMEMORY;
	else
	{
		if (!get_headphone_mixbins(entries))
			return E_FAIL;
		mixbins.count = 1;
		remotes = new c_remote_talker[k_port_count];
		if (remotes == 0)
			result = E_OUTOFMEMORY;
		else
			for (DWORD i = 0; i < k_port_count && SUCCEEDED(result); i++)
			{
				mixbins.entries = &entries[i];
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
		for (DWORD i = 0; i < k_port_count; i++)
			remotes[i].shut_down_mail();
		delete[] remotes;
		remotes = 0;
	}
}

// Does the queued work: encodes frames, finishes mails, and tells the title about mails that have ended. process_frame has queued it, or
// stop_mail or remove_talker. If a talker was unregistered meanwhile, _mail_work_stopped gives the title k_not_used as the port.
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
		case _mail_work_frame:
			talker->encode_mail();
			break;
		case _mail_work_stopped:
			g_voice_engine->title->mail_stopped(talker->port);
			break;
		case _mail_work_played:
			remotes[port].finish_mail();
			g_voice_engine->title->mail_stopped(port);
			break;
		case _mail_work_recorded:
			talker->finish_mail();
			break;
		}
	}
}

// Returns the number of this mode.
// @retail 0x334304
DWORD c_mail_mode::get_id()
{
	return k_mode_mail;
}

// Returns true: the mode uses the headphone, whatever the title wanted for the inactive mode; a mail can also go to the center speaker.
// @retail 0x334308
BOOL c_mail_mode::uses_headphone()
{
	return 1;
}

// Takes a local talker into the mode, who can record from now on.
// @retail 0x33430c
void c_mail_mode::add_talker(c_local_talker *talker)
{
	c_mode::add_talker(talker);
	talker->mail_state = _mail_idle;
}

// Ends what the port does and begins to record into `buffer`, see c_local_talker::start_mail. A mail that was being recorded
// is finished first. The title is not told that the old one was stopped, but it gets the finished mail.
// @retail 0x334322
HRESULT c_mail_mode::record_mail(c_local_talker *talker, DWORD duration, DWORD size, byte *buffer)
{
	DWORD state = talker->mail_state;
	HRESULT result = stop_mail(talker, 0);
	if (state == _mail_recording)
		talker->finish_mail();
	if (SUCCEEDED(result))
		result = talker->start_mail(duration, size, buffer);
	return result;
}

// Begins to play a mail in the headphone or, with `speakers`, in the center speaker, see c_remote_talker::play_mail. For the
// headphone, what the port records or plays ends first. As in the original a recording that ends because the port begins to play
// a mail is never finished: its header keeps the size 0, and the title gets no report. For the speakers a recording goes on; a
// mail that this port is still playing goes on too, and the new one fails with E_FAIL.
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

// Queues the end of a mail that was played. If the queue is full, process_frame tries again in the next frame; for all other
// kinds of work a full queue means that the new entry is lost.
// @retail 0x3343ae
void c_mail_mode::queue_playback_end(DWORD port)
{
	if (work_count < k_max_mail_work)
	{
		QUEUE_ONCE(_mail_work_played, (void *)port)
	}
}

// Queues the end of a mail that was recorded. As in the original the end of a recording is lost if the queue is full at that moment:
// the mail is never finished then, its header keeps the size 0, and the title gets no report. The eight places are for all ports; one
// recording fills them in 160 ms if the title does not call DoWork.
// @retail 0x3343ec
void c_mail_mode::queue_recording_end(c_local_talker *talker)
{
	if (work_count < k_max_mail_work)
	{
		QUEUE_ONCE(_mail_work_recorded, talker)
	}
}

// Opens the mode with its sound. An error of a step is returned after everything was freed; if it comes from the sound,
// g_opens_headphones stays set.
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

// Counts a frame of a mail and queues it for encoding; the first one beyond the mail's duration ends the recording instead. If the queue is
// full the frame is dropped, but it counts for the duration. Frames that are still in the queue at the end are not encoded anymore.
// @retail 0x334476
void c_mail_mode::queue_frame(c_local_talker *talker)
{
	if (talker->count_mail_frame())
	{
		if (work_count < k_max_mail_work)
		{
			work[work_count].type = _mail_work_frame;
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

// Queues what is to be done when the title ends a mail. If the talker records, the title is told that the mail was stopped,
// and then the recording is finished; else the title hears that a played mail has ended, whether there was one or not. The
// two steps of a recording are two entries: if the queue has room for one only, the recording is never finished.
// @retail 0x3344bc
void c_mail_mode::queue_stop(c_local_talker *talker)
{
	if (work_count < k_max_mail_work)
	{
		if (talker->mail_state == _mail_recording)
		{
			QUEUE_ONCE(_mail_work_stopped, talker)
			queue_recording_end(talker);
		}
		else
		{
			QUEUE_ONCE(_mail_work_played, (void *)talker->port)
		}
	}
}

// Takes a local talker out of the mode; a mail that is being recorded ends. As in the original mail_state is cleared before
// queue_stop looks at it, which then takes the recording for a mail that was played: if a headset is pulled out while a mail is
// recorded, the title only hears that it was stopped; what was recorded is not finished, and its header still has the size 0.
// @retail 0x334531
void c_mail_mode::remove_talker(c_local_talker *talker)
{
	DWORD state = talker->mail_state;
	talker->stop_mail();
	talker->mail_state = _mail_off;
	if (state == _mail_recording)
		queue_stop(talker);
	c_mode::remove_talker(talker);
}

// Ends recording and playing at a port. With `notify` do_work finishes a recording and tells the title, if the queue has room;
// without it the caller must finish a recording with c_local_talker::finish_mail. Returns 0.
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

// Takes the next frame of all talkers in the mode and queues those that belong to a recording; then looks which mails have been
// played to their end.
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
	for (i = 0; i < k_port_count; i++)
		if (remotes[i].state == _mail_ending)
			queue_playback_end(i);
}
