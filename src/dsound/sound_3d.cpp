// 3-D sound. Begin with sound_3d_locate, which calculates where a voice is relative to the listener, and then
// sound_3d_compute: what that comes to in volumes, pitch and filters. Before them are small functions that call the 3-D
// functions which the title has chosen (see flat_3d.cpp).
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Compares the bits, not the numbers: 0 and -0 differ.
inline bool bits_differ(const s_vector *a, const s_vector *b) { return memcmp(a, b, sizeof(s_vector)) != 0; }

// Calls the chosen function for the direction in which the listener hears a voice.
// @retail 0x379da1
void __stdcall sound_3d_angles(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset,
	float distance, float *azimuth, float *elevation)
{
	g_angles_function(mode, front, top, right, offset, distance, azimuth, elevation);
}

// Calls the chosen function for the volume that is left at a distance.
// @retail 0x379dca
void __stdcall sound_3d_distance_volume(float rolloff, float min_distance, float max_distance, const float *points, dword count,
	float distance, dword mute, long *volume)
{
	g_distance_volume_function(rolloff, min_distance, max_distance, points, count, distance, mute, volume);
}

// Calls the chosen function for the volume that is left at an angle to a voice's cone.
// @retail 0x379e01
void __stdcall sound_3d_cone_volume(dword inside, dword outside, long outside_volume, float angle, long *volume)
{
	g_cone_volume_function(inside, outside, outside_volume, angle, volume);
}

// Calls the chosen function that shares a voice between the front and the rear speakers.
// @retail 0x379e21
void __stdcall sound_3d_front_and_rear(float distance_factor, float distance, float azimuth, float elevation, dword surround, long *front, long *rear)
{
	g_front_and_rear_function(distance_factor, distance, azimuth, elevation, surround, front, rear);
}

// Calls the chosen function that shares the front between the center speaker and the two beside it.
// @retail 0x379e55
void __stdcall sound_3d_center(float azimuth, float elevation, long *beside_center, long *center)
{
	g_center_function(azimuth, elevation, beside_center, center);
}

// Calls the chosen function for the Doppler effect: the change of the pitch when voice and listener come closer or move apart.
// @retail 0x379e77
void __stdcall sound_3d_doppler(float distance_factor, float doppler_factor, float speed, long *pitch)
{
	g_doppler_function(distance_factor, doppler_factor, speed, pitch);
}

// Calls the chosen function for the two head filters of a direction.
// @retail 0x3808c2
void __stdcall sound_3d_head_filters(float azimuth, float elevation, dword surround, const s_head_filter **out)
{
	g_head_filter_function(azimuth, elevation, surround, out);
}

// Calculates again where a voice is relative to the listener, as far as a changed parameter asks for it. `voice` may be null:
// then only the listener's right axis is calculated. There are two sets of k_changed_ bits: `changed` has the parameters that were
// set and the results that have become different, `known` the results that were calculated at least once. Each step runs if
// something on which it depends is in `changed`, or if its own result is not known yet; if the result is different from the old
// one, it marks that in `changed` for the steps after it. The order is: the listener's right axis, offset and distance, the
// angles in which the listener hears the voice, the angle to the voice's cone, and the speed.
// @retail 0x37ca0a
void __stdcall sound_3d_locate(s_listener *listener, s_voice_3d *voice)
{
	c_fpu_state state;
	s_listener new_listener;
	s_voice_3d new_voice;
	dword changed = listener->dirty;
	dword known = listener->known;
	if (voice)
	{
		changed |= voice->dirty;
		known |= voice->known;
	}

	// the listener's right axis
	if ((changed & k_changed_listener_orientation) || !(known & k_changed_listener_right))
	{
		cross_product(&listener->values.front, &listener->values.top, &new_listener.right);
		if (bits_differ(&new_listener.right, &listener->right))
		{
			changed |= k_changed_listener_right;
			listener->right = new_listener.right;
		}
		known |= k_changed_listener_right;
	}

	// a new mode changes everything; without 3-D sound nothing else counts
	if (changed & k_changed_mode)
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
			changed |= k_changed_voice;
		else
			changed &= k_changed_mode;
	}
	if (voice && voice->values.mode != DS3DMODE_DISABLE)
	{
		// offset and distance
		if ((changed & (k_changed_position | k_changed_listener_position | k_changed_mode)) ||
			(known & (k_changed_offset | k_changed_distance)) != (k_changed_offset | k_changed_distance))
		{
			g_offset_function(voice->values.mode, &listener->values.position, &voice->values.position, &new_voice.offset, &new_voice.distance);
			if (bits_differ(&new_voice.offset, &voice->offset))
			{
				changed |= k_changed_offset;
				voice->offset = new_voice.offset;
			}
			if (new_voice.distance != voice->distance)
			{
				changed |= k_changed_distance;
				voice->distance = new_voice.distance;
			}
			known |= k_changed_offset | k_changed_distance;
		}
		// the direction in which the listener hears the voice
		if ((changed & (k_changed_offset | k_changed_distance | k_changed_listener_orientation | k_changed_listener_right | k_changed_mode)) ||
			(known & k_changed_angles) != k_changed_angles)
		{
			sound_3d_angles(voice->values.mode, &listener->values.front, &listener->values.top, &listener->right, &voice->offset, voice->distance,
				&new_voice.azimuth, &new_voice.elevation);
			if (new_voice.azimuth != voice->azimuth || new_voice.elevation != voice->elevation)
			{
				changed |= k_changed_angles;
				voice->azimuth = new_voice.azimuth;
				voice->elevation = new_voice.elevation;
			}
			known |= k_changed_angles;
		}
		// the angle to the voice's cone
		if ((changed & (k_changed_offset | k_changed_cone_orientation)) || (known & k_changed_cone_angle) != k_changed_cone_angle)
		{
			g_cone_angle_function(&voice->values.cone_orientation, &voice->offset, &new_voice.cone_angle);
			if (new_voice.cone_angle != voice->cone_angle)
			{
				changed |= k_changed_cone_angle;
				voice->cone_angle = new_voice.cone_angle;
			}
			known |= k_changed_cone_angle;
		}
		// the speed on the line between the two
		if ((changed & (k_changed_offset | k_changed_velocity | k_changed_listener_velocity | k_changed_mode)) || (known & k_changed_speed) != k_changed_speed)
		{
			g_speed_function(voice->values.mode, &listener->values.velocity, &voice->values.velocity, &voice->offset, &new_voice.speed);
			if (new_voice.speed != voice->speed)
			{
				changed |= k_changed_speed;
				voice->speed = new_voice.speed;
			}
			known |= k_changed_speed;
		}
	}

	// the low half of the bits goes back to the listener, the high half to the voice
	if (changed & k_changed_listener_half)
		listener->dirty = changed & k_changed_listener_half;
	if (known & k_changed_listener_half)
		listener->known = known & k_changed_listener_half;
	if (changed & k_changed_voice_half)
		voice->dirty = changed & k_changed_voice_half;
	if (known & k_changed_voice_half)
		voice->known = known & k_changed_voice_half;
}

// Calculates what the 3-D parameters come to in volumes, pitch and filters. Each step runs only if a value on which it depends
// has changed; a new mode counts as a change of everything. In the mode DS3DMODE_DISABLE each step gives 0. If the result of a
// step is not what it was, it goes into `out`, and `out->dirty` gets its k_result_ bit. `reverb` and `voice_reverb` may be null:
// then the last step is left out.
// @retail 0x37ae57
void __stdcall sound_3d_compute(const s_listener *listener, const s_voice_3d *voice, const s_reverb *reverb, const s_voice_reverb *voice_reverb,
	s_voice_3d_result *out)
{
	c_fpu_state state;
	s_voice_3d_result now;
	dword changed = listener->dirty | voice->dirty;
	if (changed & k_changed_mode)
		changed |= k_changed_voice_half;

	// the volume that is left at this distance
	if (changed & (k_changed_distance | k_changed_min_max_distance | k_changed_rolloff_factor | k_changed_all_rolloff_factors | k_changed_speakers))
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
			sound_3d_distance_volume(listener->values.rolloff_factor * voice->values.rolloff_factor, voice->values.min_distance,
				voice->values.max_distance, voice->rolloff_points, voice->rolloff_count, voice->distance, (voice->flags & k_space_mute_far) != 0,
				&now.distance_volume);
		else
			now.distance_volume = 0;
		if (now.distance_volume != out->distance_volume)
		{
			out->dirty |= k_result_distance_volume;
			out->distance_volume = now.distance_volume;
		}
	}

	// the volume that is left beside the voice's cone
	if (changed & (k_changed_cone_angle | k_changed_cone_size | k_changed_cone_outside_volume))
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
			sound_3d_cone_volume(voice->values.inside_cone, voice->values.outside_cone, voice->values.cone_outside_volume, voice->cone_angle, &now.cone_volume);
		else
			now.cone_volume = 0;
		if (now.cone_volume != out->cone_volume)
		{
			out->dirty |= k_result_cone_volume;
			out->cone_volume = now.cone_volume;
		}
	}

	// the shares of the front and the rear speakers
	if (changed & (k_changed_angles | k_changed_distance | k_changed_distance_factor | k_changed_all_distance_factors | k_changed_speakers))
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
			sound_3d_front_and_rear(listener->values.distance_factor * voice->values.distance_factor, voice->distance, voice->azimuth, voice->elevation,
				voice->flags & k_space_rear_speakers, &now.front_volume, &now.rear_volume);
		else
		{
			now.front_volume = 0;
			now.rear_volume = 0;
		}
		if (now.front_volume != out->front_volume || now.rear_volume != out->rear_volume)
		{
			out->dirty |= k_result_front_and_rear;
			out->front_volume = now.front_volume;
			out->rear_volume = now.rear_volume;
		}
	}

	// the shares of the center speaker and of those beside it
	if (changed & (k_changed_angles | k_changed_speakers))
	{
		if (voice->values.mode != DS3DMODE_DISABLE && (voice->flags & k_space_center_speaker))
			sound_3d_center(voice->azimuth, voice->elevation, &now.beside_center_volume, &now.center_volume);
		else
		{
			now.beside_center_volume = 0;
			now.center_volume = 0;
		}
		if (now.beside_center_volume != out->beside_center_volume || now.center_volume != out->center_volume)
		{
			out->dirty |= k_result_center;
			out->beside_center_volume = now.beside_center_volume;
			out->center_volume = now.center_volume;
		}
	}

	// the Doppler effect
	if (changed & (k_changed_speed | k_changed_distance_factor | k_changed_all_distance_factors | k_changed_doppler_factor | k_changed_all_doppler_factors))
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
			sound_3d_doppler(listener->values.distance_factor * voice->values.distance_factor, listener->values.doppler_factor * voice->values.doppler_factor,
				voice->speed, &now.doppler_pitch);
		else
			now.doppler_pitch = 0;
		if (now.doppler_pitch != out->doppler_pitch)
		{
			out->dirty |= k_result_doppler;
			out->doppler_pitch = now.doppler_pitch;
		}
	}

	// the direction, for the head filters
	if (changed & k_changed_angles)
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
		{
			now.azimuth = voice->azimuth;
			now.elevation = voice->elevation;
		}
		else
		{
			now.azimuth = 0;
			now.elevation = 0;
		}
		if (now.azimuth != out->azimuth || now.elevation != out->elevation)
		{
			out->dirty |= k_result_angles;
			out->azimuth = now.azimuth;
			out->elevation = now.elevation;
		}
	}

	// the direct sound, and what goes to the reverb: volumes and low-pass filters
	if (reverb && voice_reverb && ((changed & (k_changed_distance | k_changed_speakers)) ||
		((reverb->dirty | voice_reverb->dirty) & (k_changed_voice_reverb | k_changed_reverb_rolloff | k_changed_reverb_hf_reference))))
	{
		if (voice->values.mode != DS3DMODE_DISABLE)
		{
			sound_3d_reverb(voice->distance, reverb->values.room_rolloff_factor, reverb->values.hf_reference, voice_reverb,
				&now.direct_volume, &now.reverb_volume, &now.direct_filter, &now.reverb_filter);
			if (voice->flags & k_space_center_speaker)
				now.reverb_filter = now.direct_filter;
		}
		else
		{
			now.direct_volume = 0;
			now.reverb_volume = 0;
			now.direct_filter = 0;
			now.reverb_filter = 0;
		}
		if (now.direct_volume != out->direct_volume || now.reverb_volume != out->reverb_volume)
		{
			out->dirty |= k_result_reverb;
			out->direct_volume = now.direct_volume;
			out->reverb_volume = now.reverb_volume;
		}
		if (now.direct_filter != out->direct_filter || now.reverb_filter != out->reverb_filter)
		{
			out->dirty |= k_result_filters;
			out->direct_filter = now.direct_filter;
			out->reverb_filter = now.reverb_filter;
		}
	}
}
