// The hardware side of a voice: how it sounds. The settings become values of the processor's registers: begin with update_mixbins
// and update_pitch. Then come the oscillators, envelopes and filters, the 3-D sound (update_3d), and the buffer into which the
// voice plays.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// The registers of a processor voice take eight volumes in three values: `n`, 0 to 2, has two of the first six, 12 bits each, and four bits
// each of the last two, the lowest ones in value 0.
#define PACKED_VOLUMES(n) (values[2 * n + 1] << 20 | (values[7] >> 4 * n & 0xf) << 16 | (values[2 * n] & 0xfff) << 4 | values[6] >> 4 * n & 0xf)

#define k_register_silent 0xfff      // the registers take a volume in 12 bits: how many 1/64 of a decibel it lies below full strength

// The filter for both ears when there is no 3-D result or 3-D sound is disabled.
extern const s_head_filter g_plain_head_filter;

// Packs the numbers of the eight mix bins into two register values, five bits each. The voice's own come first, as they are in
// the settings, also those that are there twice; each place that is left gets the lowest number that is not there yet. `bins`
// gets six of them, three in each half. The last two go into the low ten bits of `more_bins`, whose other bits stay.
// @retail 0x380ae6
void c_hardware_voice::compute_mixbins(dword *bins, dword *more_bins)
{
	dword used[k_mixbins_per_voice];
	dword count, i;
	for (count = 0; count < settings->mixbin_count; count++)
		used[count] = settings->mixbins[count];
	for (dword mixbin = 0; count < k_mixbins_per_voice; mixbin++)
	{
		for (i = 0; i < count; i++)
		{
			if (mixbin == used[i])
				break;
		}
		if (i >= count)
			used[count++] = mixbin;
	}
	// three numbers from bit 0 on, three from bit 16 on, and the last two from bit 0 on in the other value
	*bins = 0;
	for (i = 0; i < 3; i++)
		*bins |= used[i] << i * k_mixbin_number_bits;
	for (; i < 6; i++)
		*bins |= used[i] << i * k_mixbin_number_bits + 1;
	*more_bins &= ~k_format_last_mixbins;
	for (; i < k_mixbins_per_voice; i++)
		*more_bins |= used[i] << (i - 6) * k_mixbin_number_bits;
}

// True if the voice has a result of the 3-D sound, with k_voice_has_result set. A macro, because an inline function gives other code.
#define HAS_3D_RESULT(settings) ((settings)->result_3d && ((settings)->flags & k_voice_has_result))

// Calculates the volumes in the eight mix bins as the registers take them, three values for each processor voice (see
// WRITE_VOLUMES). Each processor voice plays only into the mix bins of its own channels and is silent in the others. As in the
// original a volume that comes to more than 0 in the end makes the voice silent, too: the values have no sign.
// @retail 0x380b97
void c_hardware_voice::compute_volumes(dword *volumes)
{
	dword values[k_mixbins_per_voice];
	long has_result = 0;          // the voice has a result of the 3-D sound: then these are its volumes for each kind of mix bin
	long common, front, rear, center, reverb;
	if (HAS_3D_RESULT(settings))
	{
		common = settings->result_3d->cone_volume + settings->result_3d->distance_volume;
		common = limit(common, k_volume_silent, 0);
		front = settings->result_3d->direct_volume + settings->result_3d->beside_center_volume + settings->result_3d->front_volume + common;
		front = limit(front, k_volume_silent, 0);
		rear = settings->result_3d->direct_volume + settings->result_3d->rear_volume + common;
		rear = limit(rear, k_volume_silent, 0);
		center = settings->result_3d->direct_volume + settings->result_3d->center_volume + settings->result_3d->front_volume + common;
		center = limit(center, k_volume_silent, 0);
		reverb = settings->result_3d->reverb_volume + common;
		reverb = limit(reverb, k_volume_silent, 0);
		has_result = 1;
	}

	// `v` is the processor voice and `i` indexes its mix bin slots. The bin number is settings->mixbins[i].
	dword bins_per_voice = settings->mixbin_count / voice_count;
	for (dword v = 0; v < voice_count; v++)
	{
		for (dword i = 0; i < k_mixbins_per_voice; i++)
		{
			if (i >= v * bins_per_voice && i < (v + 1) * bins_per_voice)
			{
				values[i] = -(settings->volumes[settings->mixbins[i]] + settings->volume);
				if (has_result)
				{
					switch (settings->mixbins[i])
					{
					default:
						values[i] -= common;
						break;
					case _mixbin_3d_front:
					case _mixbin_3d_front + 1:
						values[i] -= front;
						break;
					case _mixbin_3d_rear:
					case _mixbin_3d_rear + 1:
						values[i] -= rear;
						break;
					case _mixbin_reverb:
						values[i] -= reverb;
						break;
					case _mixbin_front_center:
						values[i] -= center;
						break;
					}
				}
				values[i] = values[i] * 64 / 100;     // from 1/100 of a decibel to 1/64
				if (values[i] > k_register_silent)
					values[i] = k_register_silent;
			}
			else
				values[i] = k_register_silent;
		}
		volumes[v] = PACKED_VOLUMES(0);
		volumes[v + k_max_processor_voices] = PACKED_VOLUMES(1);
		volumes[v + 2 * k_max_processor_voices] = PACKED_VOLUMES(2);
	}
}

// Calculates the pitch as the register takes it: the title's pitch and the Doppler effect, and if the voice plays into a buffer,
// the same two of that buffer. A buffer that reads a mix bin gets 0: its pitch goes to the voices that play into it.
// @retail 0x380deb
void c_hardware_voice::compute_pitch(dword *pitch)
{
	long value;
	if (settings->flags & k_voice_reads_mixbin)
		value = 0;
	else
	{
		value = settings->pitch;
		if (HAS_3D_RESULT(settings))
			value += settings->result_3d->doppler_pitch;
		if (settings->output && settings->output->hardware)
		{
			c_hardware_buffer *output = settings->output->hardware;
			value += output->settings->pitch;
			if (output->settings->result_3d)
				value += output->settings->result_3d->doppler_pitch;
		}
		value = limit(value, k_lowest_pitch, k_highest_pitch);
	}
	*pitch = value << 16;
}

// Locks processor voice `i` and writes its mix bins, format and volumes. The caller goes on with other registers and unlocks it.
#define LOCK_AND_WRITE_MIX(i) \
	APU(VOICE) = voices[i]; \
	APU(VOICE_LOCK) = 1; \
	APU(VOICE_MIXBINS) = bins; \
	APU(VOICE_FORMAT) = voice_format(i); \
	WRITE_VOLUMES(volumes, i);

// Sends routing and volumes to assigned processor
// voices, otherwise leaving the settings for allocation.
// @retail 0x381c23
HRESULT c_hardware_voice::update_mixbins()
{
	c_irql_lock lock;
	if (flags & k_state_has_voices)
	{
		dword bins, volumes[k_volume_values];
		compute_mixbins(&bins, &format_bits);
		compute_volumes(volumes);
		wait_for_room(voice_count * 8);
		for (dword i = 0; i < voice_count; i++)
		{
			LOCK_AND_WRITE_MIX(i)
			APU(VOICE_LOCK) = 0;
		}
	}
	return 0;
}

// Sends each assigned processor voice its mix bin levels and does nothing when no voices are assigned.
// @retail 0x381ce4
HRESULT c_hardware_voice::update_volumes()
{
	c_irql_lock lock;
	if (flags & k_state_has_voices)
	{
		dword volumes[k_volume_values];
		compute_volumes(volumes);
		wait_for_room(voice_count * 6);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			WRITE_VOLUMES(volumes, i);
			APU(VOICE_LOCK) = 0;
		}
	}
	return 0;
}

// Sends the pitch to the processor. For a buffer that reads a mix bin it sends the pitch of all voices that play into it, whether
// the buffer has processor voices or not.
// @retail 0x381d7c
HRESULT c_hardware_voice::update_pitch()
{
	c_irql_lock lock;
	if (settings->flags & k_voice_reads_mixbin)
	{
		for (s_list *entry = inputs.next; entry != &inputs; entry = entry->next)
			input_voice(entry)->update_pitch();
	}
	else if (flags & k_state_has_voices)
	{
		dword pitch;
		compute_pitch(&pitch);
		wait_for_room(voice_count * 2);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_PITCH) = pitch;
		}
	}
	return 0;
}

// Sets one of the two oscillators: number 0 moves pitch, filter and volume, number 1 only the pitch. With any other index the
// settings stay as they are; if there are processor voices they are sent anyway.
// @retail 0x38144f
HRESULT c_hardware_voice::set_oscillator(const s_oscillator *values)
{
	c_irql_lock lock;
	if (values->index == 0)
	{
		lfo_restarts = values->delay != 0;
		lfo_delay = values->delay;
		lfo_delta = values->delta;
		lfo_volume = (byte)values->volume;
		lfo_pitch = (byte)values->pitch;
		lfo_filter = (byte)values->filter;
	}
	else if (values->index == 1)
	{
		lfo_2_restarts = values->delay != 0;
		lfo_2_delay = values->delay;
		lfo_2_delta = values->delta;
		lfo_2_pitch = (byte)values->pitch;
	}
	if (flags & k_state_has_voices)
	{
		wait_for_room(voice_count * 7);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			APU(VOICE_MODES) = mode_bits;
			APU(VOICE_LFO_DELAY) = lfo_delay_bits;
			APU(VOICE_LFO_DELTA) = lfo_delta_bits;
			APU(VOICE_LFO_AMOUNT) = lfo_amount_bits;
			APU(VOICE_LOCK) = 0;
		}
	}
	return 0;
}

// Sets one of the two envelopes. The amounts `pitch` and `filter` only count for number 0. With any other index than 0 and 1 the
// settings stay as they are; if there are processor voices they are sent anyway.
// @retail 0x38157e
HRESULT c_hardware_voice::set_envelope(const s_envelope *values)
{
	c_irql_lock lock;
	if (values->index == 0)
	{
		envelope_mode = values->mode;
		envelope_release = values->release;
		envelope_pitch = values->pitch;
		envelope_attack = values->attack;
		envelope_delay = values->delay;
		envelope_filter = values->filter;
		envelope_decay = values->decay;
		envelope_hold = values->hold;
		envelope_sustain = values->sustain;
	}
	else if (values->index == 1)
	{
		envelope_2_mode = values->mode;
		envelope_2_release = values->release;
		envelope_2_attack = values->attack;
		envelope_2_delay = values->delay;
		envelope_2_decay = values->decay;
		envelope_2_hold = values->hold;
		envelope_2_sustain = values->sustain;
	}
	if (flags & k_state_has_voices)
	{
		wait_for_room(voice_count * 9);      // as many writes for each voice
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			APU(VOICE_MODES) = mode_bits;
			APU(VOICE_ENVELOPE_2_ATTACK) = envelope_2_attack_bits;
			APU(VOICE_ENVELOPE_2_DECAY) = envelope_2_decay_bits;
			APU(VOICE_ENVELOPE_ATTACK) = envelope_attack_bits;
			APU(VOICE_ENVELOPE_DECAY) = envelope_decay_bits;
			APU(VOICE_LFO_DELTA) = lfo_delta_bits;
			APU(VOICE_LOCK) = 0;
		}
	}
	return 0;
}

// Sets the filter. If `in` is null it sets the old values again. If the voice has a result of the 3-D sound, the low-pass filters
// of that take the place of the last two coefficients.
// @retail 0x381710
HRESULT c_hardware_voice::set_filter(const s_filter *in)
{
	s_filter values;
	c_irql_lock lock;
	if (in)
		values = *in;
	else
	{
		values.mode = filter_mode;
		values.quality = filter_quality;
		values.coefficients[0] = filter_0;
		values.coefficients[1] = filter_1;
		values.coefficients[2] = filter_2;
		values.coefficients[3] = filter_3;
	}
	// the first 64 voices need their filter for the reverb, so it cannot be switched off
	if ((settings->flags & k_voice_first_64) && values.mode == k_filter_off)
		values.mode = k_filter_for_reverb;
	// the values as the registers take them, two in each
	filter_mode = values.mode;
	filter_quality = values.quality;
	filter_bits = values.coefficients[0] & 0xffff;
	filter_bits |= values.coefficients[1] << 16;
	if (HAS_3D_RESULT(settings))
	{
		filter_bits_2 = settings->result_3d->direct_filter & 0xffff;
		filter_bits_2 |= settings->result_3d->reverb_filter << 16;
	}
	else
	{
		filter_bits_2 = values.coefficients[2] & 0xffff;
		filter_bits_2 |= values.coefficients[3] << 16;
	}
	if (flags & k_state_has_voices)
	{
		wait_for_room(voice_count * 6);
		for (dword i = 0; i < voice_count; i++)
		{
			APU(VOICE) = voices[i];
			APU(VOICE_LOCK) = 1;
			APU(VOICE_MODES) = mode_bits;
			APU(VOICE_FILTER_0) = filter_bits;
			APU(VOICE_FILTER_1) = filter_bits_2;
			APU(VOICE_LOCK) = 0;
		}
	}
	return 0;
}

// Sends the head filters for the voice's direction to the processor. A voice without a result of the 3-D sound, or with
// DS3DMODE_DISABLE, gets g_plain_head_filter for both ears. For each of the two parameters null stands for what the voice itself
// has. The voice has two places for the filters and uses these in turn, so that the one in use never changes.
// @retail 0x3812e0
void c_hardware_voice::update_head_filter(const s_voice_3d *voice, const s_voice_3d_result *result)
{
	c_irql_lock lock;
	const s_head_filter *filters[2];
	if (!voice && settings->voice_3d)
		voice = settings->voice_3d;
	if (!result && settings->result_3d)
		result = settings->result_3d;
	if (result && (!voice || voice->values.mode != DS3DMODE_DISABLE))
		sound_3d_head_filters(result->azimuth, result->elevation, HAS_REAR_SPEAKERS ? 1 : 0, filters);
	else
		filters[0] = filters[1] = &g_plain_head_filter;
	dword number = voices[0] * k_head_filters_per_voice + filter_set;     // the place that is not in use
	filter_set = !filter_set;
	APU_WAIT((k_head_filter_pairs + 4) * 4);
	number &= 0xffff;
	APU(HEAD_FILTER) = number;
	const s_head_filter *left = filters[0];
	const s_head_filter *right = filters[1];
	dword i;
	for (i = 0; i < k_head_filter_pairs; i++)
		(&APU(HEAD_FILTER_VALUES))[i] = right->values[i * 2 + 1] << 24 | left->values[i * 2 + 1] << 16 | right->values[i * 2] << 8 | left->values[i * 2];
	dword last = right->values[i * 2] << 8 | left->values[i * 2];
	long delay;
	if (result)
		delay = result->azimuth >= 0.0f ? left->delay : -right->delay;
	else
		delay = 0;
	APU(HEAD_FILTER_LAST) = delay << k_head_filter_delay_shift | last;
	APU(VOICE) = voices[0];
	APU(VOICE_HEAD_FILTER) = number;
}

// Reads the volumes and the pitch that the processor uses at the moment for the first of the voice's processor voices. What the
// 3-D sound contributes to them is in fields of its own, which are 0 if the voice has no result of the 3-D sound. Fails if
// the voice has no processor voices. As in the original the volume of the eighth mix bin comes back wrong: its middle four bits are those of
// the seventh.
// @retail 0x3818e5
HRESULT c_hardware_voice::get_levels(s_voice_levels *levels)
{
	HRESULT result = 0;
	if (!(flags & k_state_has_voices))
		result = k_dserr_invalidcall;
	else
	{
		// takes apart what PACKED_VOLUMES puts together
		dword values[k_mixbins_per_voice];
		dword volumes_0 = PROCESSOR_VOICES[voices[0]].volumes[0];
		dword volumes_1 = PROCESSOR_VOICES[voices[0]].volumes[1];
		dword volumes_2 = PROCESSOR_VOICES[voices[0]].volumes[2];
		dword pitch = PROCESSOR_VOICES[voices[0]].next_and_pitch;
		dword i;
		values[0] = volumes_0 >> 4 & 0xfff;
		values[1] = volumes_0 >> 20;
		values[2] = volumes_1 >> 4 & 0xfff;
		values[3] = volumes_1 >> 20;
		values[4] = volumes_2 >> 4 & 0xfff;
		values[5] = volumes_2 >> 20;
		values[6] = volumes_0 & 0xf;
		values[7] = volumes_0 >> 16 & 0xf;
		values[6] |= (volumes_1 & 0xf) << 4;
		values[7] |= (volumes_1 & 0xf) << 4;  // as in the original not volumes_1 >> 16, see above
		values[6] |= (volumes_2 & 0xf) << 8;
		values[7] |= (volumes_2 >> 16 & 0xf) << 8;
		for (dword k = 0; k < k_mixbins_per_voice; k++)
			values[k] = values[k] * 100 >> 6;   // from 1/64 of a decibel to 1/100
		// the voice's own mix bins, then empty places
		levels->mixbin_count = settings->mixbin_count;
		for (i = 0; i < settings->mixbin_count; i++)
		{
			levels->volumes[i].mixbin = settings->mixbins[i];
			levels->volumes[i].volume = -(long)values[i];
		}
		for (; i < k_mixbins_per_voice; i++)
		{
			levels->volumes[i].mixbin = k_mixbin_none;
			levels->volumes[i].volume = k_volume_silent;
		}
		levels->pitch = (short)(pitch >> 16);
		if (HAS_3D_RESULT(settings))
		{
			levels->distance_volume = settings->result_3d->distance_volume;
			levels->cone_volume = settings->result_3d->cone_volume;
			levels->doppler_pitch = settings->result_3d->doppler_pitch;
			levels->direct_volume = settings->result_3d->direct_volume;
			levels->reverb_volume = settings->result_3d->reverb_volume;
		}
		else
		{
			levels->distance_volume = 0;
			levels->cone_volume = 0;
			levels->doppler_pitch = 0;
			levels->direct_volume = 0;
			levels->reverb_volume = 0;
		}
	}
	return result;
}

// Calculates the 3-D sound of the voice again and sends what has changed to the processor. Does nothing before the voice is started;
// its own changes stay marked until then. A voice that is paused counts as started.
// @retail 0x382032
void c_hardware_voice::update_3d()
{
	c_fpu_state state;
	if ((flags & k_state_plays) == k_state_plays)
	{
		sound_3d_locate(&processor->settings->listener, settings->voice_3d);
		sound_3d_compute(&processor->settings->listener, settings->voice_3d, &processor->settings->reverb, &settings->voice_3d->reverb, settings->result_3d);
		settings->voice_3d->dirty = 0;
		settings->voice_3d->reverb.dirty = 0;
		apply_3d();
	}
}

// Sends to the processor what the 3-D result marks as changed: volumes, pitch, head filters, and the low-pass filters. Then the
// marks are cleared.
// @retail 0x381e2a
void c_hardware_voice::apply_3d()
{
	if (settings->result_3d->dirty & k_result_volumes)
		update_volumes();
	if (settings->result_3d->dirty & k_result_doppler)
		update_pitch();
	if (settings->result_3d->dirty & k_result_angles)
		update_head_filter(0, 0);
	if (settings->result_3d->dirty & k_result_filters)
		set_filter(0);
	settings->result_3d->dirty = 0;
}

// Sends to the processor all that depends on the buffer that the voice plays into: mix bins, volumes and pitch.
__forceinline void c_hardware_voice::write_output_registers()
{
	if (flags & k_state_has_voices)
	{
		dword bins, pitch, volumes[k_volume_values];
		compute_mixbins(&bins, &format_bits);
		compute_volumes(volumes);
		compute_pitch(&pitch);
		wait_for_room(voice_count * 9);
		for (dword i = 0; i < voice_count; i++)
		{
			LOCK_AND_WRITE_MIX(i)
			APU(VOICE_PITCH) = pitch;
			APU(VOICE_LOCK) = 0;
		}
	}
}

// Lets the voice play into the buffer that the settings name as its output. That buffer must be there and must have its hardware
// side: the function goes on even if it finds none. If the voice plays it is stopped before. Always returns 0.
// @retail 0x3820b7
HRESULT c_hardware_voice::connect_output()
{
	c_irql_lock lock;
	c_hardware_buffer *output;
	if (!settings->output)
		output = 0;
	else
		output = settings->output->hardware;
	if ((flags & k_state_plays) == k_state_plays)
		stop_voice(0);
	list_insert_before(&output->inputs, &input_entry);
	write_output_registers();
	return 0;
}

// Takes the voice out of the inputs of the buffer into which it plays; if it plays it is stopped before. Does nothing without
// such a buffer. As in the original the settings still name the buffer when the registers are written: mix bins, volumes and pitch are
// those for that buffer again, and its pitch stays in that of the voice until that is set the next time. Always returns 0.
// @retail 0x3821c4
HRESULT c_hardware_voice::disconnect_output()
{
	c_irql_lock lock;
	if (settings->output && settings->output->hardware)
	{
		if ((flags & k_state_plays) == k_state_plays)
			stop_voice(0);
		list_unlink(&input_entry);
		write_output_registers();
	}
	return 0;
}
