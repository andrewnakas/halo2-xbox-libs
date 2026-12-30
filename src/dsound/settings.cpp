// What the title has asked for: the settings of the device, of voices, buffers and streams. Begin with
// c_voice_settings::open_voice. The hardware side reads them; nothing here writes to the processor. At the end is what makes the
// library's format of samples from the public one: begin with format_from_wave.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"
#include "guid.h"

extern "C" dword __stdcall XGetAudioFlags();    // src/libcmt/audio_flags.cpp

// The mix bins that a voice goes to if the title does not choose any, all at full volume.
extern s_mixbins g_space_voice_mixbins;   // for voices in space and all others with k_voice_first_64
extern s_mixbins g_no_mixbins;                                           // none, for a voice that plays into another buffer
extern s_mixbins *g_usual_mixbins[4];                                   // by the number of channels / 2
dword __stdcall format_from_wave(s_voice_format *out, const s_wave_format *format);
// The values that the reverb and a voice in space have until the title sets others; those of the listener are in g_default_listener.
extern const s_reverb_values g_default_reverb;      // the room that the public specification of this reverb (I3DL2) calls generic
extern const s_sized_voice_3d_values g_default_voice_3d;
extern const s_voice_reverb_values g_default_voice_reverb;      // the last one is occlusion_lf_ratio
// Of buffers that play a mix bin instead of samples: one channel, samples of 24 bits in four bytes.
extern const s_wave_format g_mixing_format;

// Where the center speaker is in the mix bins of a voice in space, if the title wants one: after the four other speakers.
#define k_center_place 4

struct s_wave_format_extensible { s_wave_format format; s_guid kind; };
CHECK_SIZE(s_wave_format_extensible, 0x28);
// the GUIDs that Windows has for the WAVE_FORMAT_ numbers
extern const s_guid g_pcm_guid;     // plain samples
extern const s_guid g_adpcm_guid;   // compressed

inline long same(const s_guid *a, const s_guid *b) { return !memcmp(a, b, sizeof(s_guid)); }

// Returns the number of the lowest bit that is set. The mask must not be 0.
// @retail 0x379d9d
static dword __fastcall lowest_set_bit(dword mask)
{
	__asm bsf eax, ecx
}

// Sets all to its first value and finds out which speakers the console plays for: those that the title forces, if that is a valid
// choice, else those of the console's settings.
// @retail 0x37cc6a
c_device_settings::c_device_settings()
{
	listener.values = g_default_listener.values;
	listener.dirty = k_changed_listener;
	reverb.dirty = k_changed_reverb;
	reverb.values = g_default_reverb;
	listener.dirty = k_changed_listener;     // these two are set a second time, without effect
	reverb.dirty = k_changed_reverb;
	dword configuration = g_forced_speaker_configuration;
	if ((configuration & k_speakers_kind) > k_speakers_surround || (configuration & ~k_speakers_valid))
		configuration = XGetAudioFlags();
	g_speaker_configuration = configuration;
	for (dword i = 0; i < _mixbin_mixing; i++)
		headroom[i] = 1;
	headroom[_mixbin_mixing] = 0;
	set_effect_map(0);
}

// Notes which of the title's effects is the listener's reverb; without a map none is.
// @retail 0x37a110
void c_device_settings::set_effect_map(const s_effect_map *map)
{
	if (map)
		effect_map = *map;
	else
		memset(&effect_map, -1, sizeof(effect_map));      // all k_effect_none
}

// Takes over flags, format and mix bins, and sets all else to its first value. A voice in space (k_voice_3d) gets its values and a
// result of the 3-D sound; with k_voice_wants_result another voice gets such a result, too. Fails if there is no memory for these.
// @retail 0x37cdca
HRESULT c_voice_settings::open_voice(dword in_flags, const s_wave_format *in_format, const s_mixbins *in_mixbins)
{
	HRESULT result = 0;
	flags = in_flags;
	if (flags & k_voice_reads_mixbin)
		headroom = 0;
	else if (flags & k_voice_first_64)
		headroom = 0;
	else
		headroom = 600;               // six decibels
	if (flags & k_voice_3d)
	{
		voice_3d = (s_voice_space *)sound_allocate(k_data_tag, sizeof(s_voice_space), 1);
		result = HRESULT_FROM_POINTER(voice_3d);
		if (SUCCEEDED(result))
		{
			voice_3d->values = g_default_voice_3d.values;
			voice_3d->reverb.values = g_default_voice_reverb;
			voice_3d->dirty = k_changed_voice;
			voice_3d->reverb.dirty = k_changed_voice_reverb;
		}
	}
	if (SUCCEEDED(result) && (flags & (k_voice_3d | k_voice_wants_result)))
	{
		result_3d = (s_voice_3d_result *)sound_allocate(k_data_tag, sizeof(s_voice_3d_result), 1);
		result = HRESULT_FROM_POINTER(result_3d);
		flags |= k_voice_has_result;
	}
	if (SUCCEEDED(result))
	{
		if (!set_format(in_format, in_mixbins == 0))
			set_mixbins(in_mixbins);
		volume = -headroom;
	}
	return result;
}

// Gives back the buffer that the voice plays into, and frees the values for a voice in space.
// @retail 0x37c7d8
c_voice_settings::~c_voice_settings()
{
	if (output)
		set_output(0);
	FREE(voice_3d);
	FREE(result_3d);
}

// Sets the volumes of some mix bins, in hundredths of a decibel. The numbers of the mix bins are not checked.
// @retail 0x37a4db
void c_voice_settings::set_mixbin_volumes(const s_mixbins *in)
{
	for (dword i = 0; i < in->count; i++)
		volumes[in->entries[i].mixbin] = in->entries[i].volume;
}

// Adds a mix bin to the list until it is there once for each channel. A voice has eight places: if they do not suffice, the last
// entries make room, though this mix bin may be among them; then it is there less often in the end.
// @retail 0x37a500
void c_voice_settings::fill_mixbins(dword mixbin)
{
	dword used = 0;
	c_irql_lock lock;
	for (dword i = 0; i < mixbin_count; i++)
		if (mixbin == mixbins[i])
			used++;
	if (used < format.channels)
	{
		dword missing = format.channels - used;
		if (mixbin_count + missing > k_mixbins_per_voice)
			mixbin_count = k_mixbins_per_voice - missing;
		while (missing--)
			mixbins[mixbin_count++] = (byte)mixbin;
	}
}

// Sets the mix bins that the channels go to, with their volumes; without a list the usual ones for this kind of voice. If the
// voice plays into a buffer that others can play into, the mix bin of that is added. Worded for the compiler: it has to be in
// front of set_format, whose code comes out differently if the compiler has not seen it.
// @retail 0x37bc89
void c_voice_settings::set_mixbins(const s_mixbins *in)
{
	if (!in)
	{
		if (flags & k_voice_first_64)
			in = &g_space_voice_mixbins;
		else if (output)
			in = &g_no_mixbins;
		else
			in = g_usual_mixbins[format.channels >> 1];
	}
	for (dword i = 0; i < in->count; i++)
	{
		mixbins[i] = (byte)in->entries[i].mixbin;
		volumes[mixbins[i]] = in->entries[i].volume;
	}
	mixbin_count = in->count;
	if (output && (output->buffer_settings->flags & k_voice_is_output))
		fill_mixbins(output->buffer_settings->input_mixbin);
	if (flags & k_voice_3d)
	{
		if (mixbin_count >= k_center_place + 1 && mixbins[k_center_place] == _mixbin_front_center)
		{
			if (!(voice_3d->flags & k_space_center_speaker))
			{
				voice_3d->flags |= k_space_center_speaker;
				voice_3d->dirty |= k_changed_speakers;
			}
		}
		else if (voice_3d->flags & k_space_center_speaker)
		{
			voice_3d->flags &= ~k_space_center_speaker;
			voice_3d->dirty |= k_changed_speakers;
		}
	}
}

// Takes over a format and the pitch for its sample rate. If the format names its speakers and `take_speakers` is set, the channels
// go to these, but not those of a voice in the first 64 (k_voice_first_64). Returns true if the mix bins were set for that.
// @retail 0x37c825
long c_voice_settings::set_format(const s_wave_format *in, long take_speakers)
{
	long set_speakers = 0;
	dword mask = format_from_wave(&format, in);
	if (mask && !(flags & k_voice_first_64) && take_speakers)
	{
		s_mixbin_volume entries[k_mixbins_per_voice];
		s_mixbins bins;
		bins.count = 0;
		bins.entries = entries;
		while (mask && bins.count < k_mixbins_per_voice)
		{
			entries[bins.count].mixbin = lowest_set_bit(mask);
			entries[bins.count].volume = 0;
			mask &= ~(1 << entries[bins.count].mixbin);
			bins.count++;
		}
		set_mixbins(&bins);
		set_speakers = 1;
	}
	pitch = rate_to_pitch(format.rate);
	return set_speakers;
}

// Sets the buffer that the voice plays into, null for none. If others can play into it (k_voice_is_output), all channels go to the
// mix bin that it reads, and the volume there is shared among them. With any other buffer, or none, the mix bins stay as they
// are, but for one: that of the old buffer goes, if others could play into that.
// @retail 0x37bd54
void c_voice_settings::set_output(c_buffer *new_output)
{
	c_irql_lock lock;
	if (output)
	{
		if (output->buffer_settings->flags & k_voice_is_output)
		{
			// all mix bins but that of the old buffer
			dword mixbin = output->buffer_settings->input_mixbin;
			byte kept[k_mixbins_per_voice];
			dword count = 0;
			for (dword i = 0; i < mixbin_count; i++)
				if (mixbin != mixbins[i])
					kept[count++] = mixbins[i];
			memcpy(mixbins, kept, sizeof(kept));
			mixbin_count = count;
		}
		output->release();
		output = 0;
	}
	output = SHARE(c_buffer, new_output);
	if (output && (output->buffer_settings->flags & k_voice_is_output))
	{
		dword mixbin = output->buffer_settings->input_mixbin;
		mixbin_count = 0;
		fill_mixbins(mixbin);
		volumes[mixbin] = factor_to_volume(1.0f / format.channels);
	}
}

// Takes over the description of a buffer, with memory for its samples if it says how many bytes. Fails if there is no memory.
// @retail 0x37cef1
HRESULT c_buffer_settings::open(const s_buffer_description *description)
{
	const s_wave_format *format = &g_mixing_format;
	if (!(description->flags & k_voice_reads_mixbin))
		format = description->format;
	HRESULT result = open_voice(description->flags, format, description->mixbins);
	if (SUCCEEDED(result))
	{
		if (description->flags & k_voice_plays_returns)
			input_mixbin = description->input_mixbin;
		else if (description->flags & k_voice_mixes)
			input_mixbin = _mixbin_mixing;
		if (description->bytes)
			result = set_data(0, description->bytes);
	}
	return result;
}

// Frees the samples, unless they are the title's, and the positions.
// @retail 0x37cecc
c_buffer_settings::~c_buffer_settings()
{
	set_data(0, 0);
	set_position_events(0, 0);
}

// Sets the samples of the buffer, and that all of them are played and looped; it does not start the buffer. If `in` is not null
// the samples are the title's, which must keep the memory as long as the buffer uses it. Else memory of `in_size` bytes is
// allocated; with a size of 0 there are no samples. Fails if there is no memory.
// @retail 0x37c8ab
HRESULT c_buffer_settings::set_data(void *in, dword in_size)
{
	HRESULT result = 0;
	if (flags & k_voice_borrows_data)
		data = 0;
	else
		FREE(data);
	size = in_size;
	if (size)
	{
		if (in)
		{
			flags |= k_voice_borrows_data;
			data = in;
		}
		else
		{
			flags &= ~k_voice_borrows_data;
			data = sound_allocate(k_data_tag, size, 0);
			result = HRESULT_FROM_POINTER(data);
		}
	}
	set_play_region(0, size);
	return result;
}

// Sets which part of the samples is played, in bytes; the loop is then all of it.
// @retail 0x37c1b3
void c_buffer_settings::set_play_region(dword start, dword length)
{
	play_start = start;
	play_length = length;
	loop_start = 0;
	loop_length = length;
}

// Keeps a copy of the positions at which the title wants to be told, sorted by position. With a count of 0 there are none. Fails
// if there is no memory.
// @retail 0x37a68d
HRESULT c_buffer_settings::set_position_events(dword count, const s_position_event *in)
{
	HRESULT result = 0;
	dword i = 0;
	FREE(position_events);
	position_event_count = count;
	if (count)
	{
		dword size = count * sizeof(s_position_event);
		position_events = (s_position_event *)sound_allocate(k_data_tag, size, 0);
		result = HRESULT_FROM_POINTER(position_events);
		if (SUCCEEDED(result))
		{
			memcpy(position_events, in, size);
			// sorts them: two neighbors in the wrong order change places, and it begins again at the first one
			while (i < position_event_count - 1)
			{
				if (position_events[i].position > position_events[i + 1].position)
				{
					s_position_event moved = position_events[i];
					position_events[i] = position_events[i + 1];
					position_events[i + 1] = moved;
					i = 0;
				}
				else
					i++;
			}
		}
	}
	return result;
}

// Takes over the description of a stream. Fails if there is no memory.
// @retail 0x37d05e
HRESULT c_stream_settings::open(const s_stream_description *description)
{
	HRESULT result = open_voice(description->flags, description->format, description->mixbins);
	if (SUCCEEDED(result))
	{
		packet_count = description->packet_count;
		callback = description->callback;
		callback_context = description->callback_context;
	}
	return result;
}

// Copies a format with this tag and so many bits a sample.
#define COPY_FORMAT(new_tag, new_bits) \
	out->tag = new_tag; \
	out->channels = (byte)format->channels; \
	out->bits = new_bits; \
	out->rate = format->rate; \
	out->block_size = (byte)format->block_size;

// Takes over a format of plain samples (PCM).
// @retail 0x37d9ee
void __stdcall format_from_pcm(s_voice_format *out, const s_wave_format *format)
{
	COPY_FORMAT(WAVE_FORMAT_PCM, (byte)format->bits)
}

// Takes over a compressed format (ADPCM): four bits a sample, in blocks of 64 samples.
// @retail 0x37da17
void __stdcall format_from_adpcm(s_voice_format *out, const s_wave_format *format)
{
	COPY_FORMAT(WAVE_FORMAT_PACKED, 4)
}

// Takes over a format that names its kind by a GUID. Returns the mask of its speakers. If the kind is neither PCM nor ADPCM nothing is
// copied, but the mask comes back all the same.
// @retail 0x37da3e
dword __stdcall format_from_extensible(s_voice_format *out, const s_wave_format *format)
{
	const s_wave_format_extensible *extensible = (const s_wave_format_extensible *)format;
	if (same(&extensible->kind, &g_pcm_guid))
		format_from_pcm(out, format);
	else if (same(&extensible->kind, &g_adpcm_guid))
		format_from_adpcm(out, format);
	return format->channel_mask;
}

// Takes over the public wave format. Returns the mask of its speakers, 0 if the format has none. Of a format with another tag
// nothing is copied.
// @retail 0x37da87
dword __stdcall format_from_wave(s_voice_format *out, const s_wave_format *format)
{
	dword mask = 0;
	switch (format->tag)
	{
	case WAVE_FORMAT_EXTENSIBLE:
		mask = format_from_extensible(out, format);
		break;
	case WAVE_FORMAT_PACKED:
		format_from_adpcm(out, format);
		break;
	case WAVE_FORMAT_PCM:
		format_from_pcm(out, format);
		break;
	}
	return mask;
}
