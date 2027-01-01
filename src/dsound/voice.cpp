// What the title's buffers and streams have in common. Begin with c_voice::attach. Most changes go into the settings, and the
// hardware side brings them to the processor; those of oscillators, envelopes and filters go to the hardware side alone, which
// keeps them. These methods do not take the library's lock: those of buffers and streams have done that.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Takes a reference to the device; the voice is in no list yet. attach gives it its hardware side and its settings.
// @retail 0x37be27
c_voice::c_voice(c_device *in)
{
	LIST_INIT(entry);
	device = SHARE(c_device, in);
}

// Leaves the device's list and gives back hardware side, settings and device.
// @retail 0x37a56e
c_voice::~c_voice()
{
	list_unlink(&entry);
	RELEASE(voice);
	RELEASE(settings);
	RELEASE(device);
}

// Ties the voice to its hardware side and its settings, with a reference to each. A voice in space also joins the device's list
// of these.
// @retail 0x37be6c
void __stdcall c_voice::attach(c_hardware_voice *in_voice, c_voice_settings *in_settings)
{
	voice = SHARE(c_hardware_voice, in_voice);
	settings = SHARE(c_voice_settings, in_settings);
	if (settings->flags & k_voice_3d)
	{
		list_insert_before(&device->voices, &entry);
		if (HAS_REAR_SPEAKERS && !(g_speaker_configuration & k_speakers_no_rear))
		{
			settings->voice_3d->flags |= k_space_rear_speakers;
			settings->voice_3d->dirty |= k_changed_speakers;
		}
		if (settings->flags & k_voice_mute_far)
		{
			settings->voice_3d->flags |= k_space_mute_far;
			settings->voice_3d->dirty |= k_changed_speakers;
		}
	}
}

// Sets the pitch: 0 = 48,000 samples a second, and 4096 more or less for each octave above or below. Always returns 0.
// @retail 0x37a5bb
HRESULT __stdcall c_voice::set_pitch(long pitch)
{
	settings->pitch = pitch;
	return voice->update_pitch();
}

// Sets the pitch by how many samples of each channel are played in a second; 0 = as many as the format says.
// @retail 0x37bf03
HRESULT __stdcall c_voice::set_rate(dword rate)
{
	if (!rate)
		rate = settings->format.rate;
	return set_pitch(rate_to_pitch(rate));
}

// Sets the volume in hundredths of a decibel, 0 or below. The voice's headroom is taken off it. Always returns 0.
// @retail 0x37a5d4
HRESULT __stdcall c_voice::set_volume(long volume)
{
	settings->volume = volume - settings->headroom;
	return voice->update_volumes();
}

// Sets by how much the voice always stays below its volume, in hundredths of a decibel. The volume that the title has set stays
// the same. Always returns 0.
// @retail 0x37a629
HRESULT __stdcall c_voice::set_headroom(dword headroom)
{
	c_voice_settings *s = settings;
	long old = s->headroom;
	s->headroom = headroom;
	s->volume += old - headroom;
	return voice->update_volumes();
}

// Sets the volumes in single mix bins, in hundredths of a decibel. The mix bins to which the voice plays stay as they are.
// @retail 0x37a64c
HRESULT __stdcall c_voice::set_mixbin_volumes(const s_mixbins *volumes)
{
	settings->set_mixbin_volumes(volumes);
	return voice->update_volumes();
}

// Sets the mix bins that the channels go to, with their volumes; null = the usual ones for this kind of voice.
// @retail 0x37bf7b
HRESULT __stdcall c_voice::set_mixbins(const s_mixbins *mixbins)
{
	settings->set_mixbins(mixbins);
	return voice->update_mixbins();
}

// Lets the voice play into another buffer, null = no longer into any. A voice that plays is stopped first. Does nothing if it is
// the same buffer as before.
// @retail 0x37bf27
HRESULT __stdcall c_voice::set_output(s_buffer *in)
{
	c_buffer *output = static_cast<c_buffer *>(in);
	HRESULT result = 0;
	if (output != settings->output)
	{
		if (settings->output)
			result = voice->disconnect_output();
		if (SUCCEEDED(result))
		{
			settings->set_output(output);
			if (output)
				result = voice->connect_output();
		}
	}
	return result;
}

// Sets a voice oscillator. Oscillator 0 controls volume, pitch and filter. Oscillator 1 controls only pitch.
// @retail 0x37a5f0
HRESULT __stdcall c_voice::set_oscillator(const s_oscillator *oscillator)
{
	return voice->set_oscillator(oscillator);
}

// Sets a voice envelope. Only envelope 0 uses the pitch and filter settings.
// @retail 0x37a603
HRESULT __stdcall c_voice::set_envelope(const s_envelope *envelope)
{
	return voice->set_envelope(envelope);
}

// Sets the filter; null = send the old one again.
// @retail 0x37a616
HRESULT __stdcall c_voice::set_filter(const s_filter *filter)
{
	return voice->set_filter(filter);
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of the voice's processor voices. The volume of an
// eighth mix bin comes back wrong, see c_hardware_voice::get_levels. Fails if the voice has no processor voices.
// @retail 0x37a67a
HRESULT __stdcall c_voice::get_levels(s_voice_levels *levels)
{
	return voice->get_levels(levels);
}

// Marks 3-D values of the voice as changed; `bits` holds k_changed_ bits. Without k_ds3d_deferred in `deferred` it also brings all
// marked changes to the processor, if the voice plays (update_3d).
__forceinline void c_voice::mark_3d_change(dword bits, dword deferred)
{
	settings->voice_3d->dirty |= bits;
	if (!(deferred & k_ds3d_deferred))
		update_3d();
}

// Sets where the voice is, in units of the title's space. This function and those below need a voice with k_voice_3d, because only
// that has the values. With k_ds3d_deferred in `deferred` the change is only marked and waits for the next update_3d; else it
// reaches the processor at once, with all others that are marked, or when the voice starts if it does not play. All of these
// functions return 0.
// @retail 0x37c031
HRESULT __stdcall c_voice::set_3d_position(float x, float y, float z, dword deferred)
{
	settings->voice_3d->values.position.x = x;
	settings->voice_3d->values.position.y = y;
	settings->voice_3d->values.position.z = z;
	mark_3d_change(k_changed_position, deferred);
	return 0;
}

// Sets the volume outside of the cone, in hundredths of a decibel.
// @retail 0x37bf98
HRESULT __stdcall c_voice::set_cone_outside_volume(long volume, dword deferred)
{
	settings->voice_3d->values.cone_outside_volume = volume;
	mark_3d_change(k_changed_cone_outside_volume, deferred);
	return 0;
}

// Sets the maximum distance. From there on the voice gets no quieter, or with k_voice_mute_far it is silent.
// @retail 0x37bfcb
HRESULT __stdcall c_voice::set_max_distance(float distance, dword deferred)
{
	settings->voice_3d->values.max_distance = distance;
	mark_3d_change(k_changed_min_max_distance, deferred);
	return 0;
}

// Sets the minimum distance. Up to there the voice is at its full volume.
// @retail 0x37bffe
HRESULT __stdcall c_voice::set_min_distance(float distance, dword deferred)
{
	settings->voice_3d->values.min_distance = distance;
	mark_3d_change(k_changed_min_max_distance, deferred);
	return 0;
}

// Sets how strong the Doppler effect is for this voice, 1 = as in nature. The listener's factor is multiplied with it.
// @retail 0x37c083
HRESULT __stdcall c_voice::set_doppler_factor(float factor, dword deferred)
{
	settings->voice_3d->values.doppler_factor = factor;
	mark_3d_change(k_changed_doppler_factor, deferred);
	return 0;
}

// Sets how fast the voice gets quieter with the distance. The listener's factor is multiplied with it.
// @retail 0x37c0b6
HRESULT __stdcall c_voice::set_rolloff_factor(float factor, dword deferred)
{
	settings->voice_3d->values.rolloff_factor = factor;
	mark_3d_change(k_changed_rolloff_factor, deferred);
	return 0;
}

// Sets how the voice takes part in the listener's reverb. The nine assignments copy the whole record; they are written out only for the
// compiler.
// @retail 0x37c0e9
HRESULT __stdcall c_voice::set_reverb(const s_voice_reverb_values *reverb, dword deferred)
{
	settings->voice_3d->reverb.values.direct = reverb->direct;
	settings->voice_3d->reverb.values.direct_hf = reverb->direct_hf;
	settings->voice_3d->reverb.values.room = reverb->room;
	settings->voice_3d->reverb.values.room_hf = reverb->room_hf;
	settings->voice_3d->reverb.values.room_rolloff_factor = reverb->room_rolloff_factor;
	settings->voice_3d->reverb.values.obstruction = reverb->obstruction;
	settings->voice_3d->reverb.values.obstruction_lf_ratio = reverb->obstruction_lf_ratio;
	settings->voice_3d->reverb.values.occlusion = reverb->occlusion;
	settings->voice_3d->reverb.values.occlusion_lf_ratio = reverb->occlusion_lf_ratio;
	settings->voice_3d->reverb.dirty |= k_changed_voice_reverb;
	if (!(deferred & k_ds3d_deferred))
		update_3d();
	return 0;
}

// Brings the changes that are marked to the processor, those of the place and those of the reverb. A voice that does not play
// keeps them for its start. Always returns 0.
// @retail 0x37a669
HRESULT __stdcall c_voice::update_3d()
{
	voice->update_3d();
	return 0;
}
