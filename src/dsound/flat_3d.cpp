// The 3-D functions for a flat world, which know no height: flat_3d_install, at the end, chooses them.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"
#include "layout_checks.h"

extern "C"
{
	double log10(double);
	double fabs(double);
	double sqrt(double);
}

const float k_speed_of_sound = 342.0f;   // meters a second

#define k_largest_float 3.4028235e+38f   // the largest finite number

struct s_range { float from, to; };
CHECK_SIZE(s_range, 0x8);

inline float dot(const s_vector *a, const s_vector *b) { return (a->x * b->x) + (a->y * b->y) + (a->z * b->z); }

// For a voice whose position is relative to the listener: its axes are to the right, and ahead as g_default_listener has it.
extern const s_vector g_to_the_right;

extern const s_head_filter g_head_filters[];   // two for each three degrees, from straight behind (180) to straight ahead (0)

extern dword g_3d_functions_installed;   // which functions these are: 2 for those of this file; nothing here reads it

// Returns the volume that is left when the distance has grown by this factor of the minimum distance: about -600, six decibels,
// for 1. Below 0 it is the full volume, 0.
// @retail 0x37db07
long __stdcall rolloff_to_volume(float factor)
{
	if (factor >= 0.0f)
		return float_to_long((float)log10(factor + 1.0f) * -k_volume_per_power_of_ten);
	return 0;
}

// Turns a share of the sound's power, from 0 to 1, into a volume in hundredths of a decibel; half the power is about -300.
// @retail 0x37db3e
long __stdcall share_to_volume(float factor)
{
	if (factor <= 0.0f)
		return k_volume_silent;
	if (factor >= 1.0f)
		return 0;
	return float_to_long((float)log10(factor) * 1000.0f);   // power: 10 decibels for each power of ten
}

// Calculates the cross product of b and a, in this order.
// @retail 0x37db87
void __stdcall cross_product(const s_vector *a, const s_vector *b, s_vector *product)
{
	product->x = (b->y * a->z) - (b->z * a->y);
	product->y = (b->z * a->x) - (b->x * a->z);
	product->z = (b->x * a->y) - (b->y * a->x);
}

// Sets the height to 0 and makes the rest a vector of length 1. Returns how long the rest was. There are two exceptions, in which
// only the height changes: if the rest is 0 the function returns 0, and if it has the largest float in it the function returns
// that.
// @retail 0x380168
float __stdcall normalize_on_ground(s_vector *vector)
{
	vector->y = 0.0f;
	if (vector->x == 0.0f && vector->z == 0.0f)
		return 0.0f;
	if (k_largest_float == vector->x || k_largest_float == vector->z)
		return k_largest_float;
	float distance = (float)sqrt(vector->x * vector->x + vector->z * vector->z);
	float scale = 1.0f / distance;
	vector->x *= scale;
	vector->z *= scale;
	return distance;
}

// Calculates the direction from the listener to a voice, as a vector of length 1, and the distance. Height does not count. If
// both are at one place the direction and the distance are 0; if the way along one of the two axes is the largest float, the
// direction stays as long as it is and the distance is the largest float. With DS3DMODE_HEADRELATIVE the voice's position is the
// way already.
// @retail 0x37debf
void __stdcall flat_3d_offset(dword mode, const s_vector *listener, const s_vector *voice, s_vector *offset, float *distance)
{
	offset->x = voice->x;
	offset->z = voice->z;
	if (mode != DS3DMODE_HEADRELATIVE)
	{
		offset->x -= listener->x;
		offset->z -= listener->z;
	}
	*distance = normalize_on_ground(offset);
}

// Calculates the direction in which the listener hears a voice, in degrees: 0 is ahead, 90 to the right, -90 to the left, and 0
// also if both are at one place. The elevation is always 0. In each eighth of the circle a straight line replaces the arc
// tangent.
// @retail 0x37def9
void __stdcall flat_3d_angles(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset,
	float distance, float *azimuth, float *elevation)
{
	const s_vector *z_axis, *x_axis;
	if (mode != DS3DMODE_HEADRELATIVE)
	{
		x_axis = right;
		z_axis = front;
	}
	else
	{
		x_axis = &g_to_the_right;
		z_axis = &g_default_listener.values.front;
	}
	s_vector local;
	local.z = dot(z_axis, offset);
	local.x = dot(x_axis, offset);
	*elevation = 0.0f;
	if (distance != 0.0f)
	{
		float forward = (float)fabs(local.z);
		float sideways = (float)fabs(local.x);
		if (forward > sideways)
			*azimuth = sideways / forward * 45.0f;
		else if (sideways == 0.0f)
			*azimuth = 0.0f;
		else
			*azimuth = 90.0f - forward / sideways * 45.0f;
	}
	else
		*azimuth = 0.0f;
	if (local.z < 0.0f)
		*azimuth = 180.0f - *azimuth;
	if (local.x < 0.0f)
		*azimuth = -*azimuth;
}

// Calculates the full angle of the cone on whose rim the listener stands: 0 degrees if the cone points straight at the listener,
// 360 if it points away. Both vectors must have the length 1. A straight line replaces the arc tangent.
// @retail 0x37dbc4
void __stdcall flat_3d_cone_angle(const s_vector *cone_axis, const s_vector *listener_to_voice, float *angle)
{
	s_vector v;
	v.x = cone_axis->x - listener_to_voice->x;
	v.y = cone_axis->y - listener_to_voice->y;
	v.z = cone_axis->z - listener_to_voice->z;
	float difference = vector_length(&v);
	v.x = cone_axis->x + listener_to_voice->x;
	v.y = listener_to_voice->y + cone_axis->y;
	v.z = listener_to_voice->z + cone_axis->z;
	float sum = vector_length(&v);
	// If a is the angle between the axis and the way from the voice to the listener, `sum` is 2 sin(a / 2) and `difference` 2 cos(a / 2). So
	// the full angle, 2a, is 4 times the arc tangent of sum / difference
	if (sum < difference)
		*angle = 4.0f * (sum / difference * 45.0f);
	else
		*angle = 4.0f * (90.0f - difference / sum * 45.0f);
}

// Calculates how fast a voice moves away from the listener, in units of the title's space a second; below 0 it comes closer. With
// DS3DMODE_HEADRELATIVE the voice's velocity is already relative to the listener.
// @retail 0x37dc5a
void __stdcall flat_3d_speed(dword mode, const s_vector *listener_velocity, const s_vector *voice_velocity, const s_vector *offset, float *speed)
{
	if (mode == DS3DMODE_HEADRELATIVE)
		*speed = voice_velocity->z * offset->z + voice_velocity->y * offset->y + voice_velocity->x * offset->x;
	else
		*speed = (voice_velocity->z - listener_velocity->z) * offset->z + (voice_velocity->y - listener_velocity->y) * offset->y
			+ (voice_velocity->x - listener_velocity->x) * offset->x;
}

// Calculates the volume that is left at a distance. Up to the minimum distance it is the full one, 0. From the maximum distance
// on it stays the same, or with `mute` the voice is silent. In between it follows the title's points if there are any, else the
// usual curve.
// @retail 0x37dca5
void __stdcall flat_3d_distance_volume(float rolloff, float min_distance, float max_distance, const float *points, dword count,
	float distance, dword mute, long *volume)
{
	if (distance > min_distance)
	{
		if (mute && distance >= max_distance)
			*volume = k_volume_silent;
		else
		{
			if (distance > max_distance)
				distance = max_distance;
			if (points && count)   // the points are at equal distances, and factors between them on a straight line
			{
				float position = distance - min_distance;
				float step = (max_distance - min_distance) / count;
				dword index = (dword)(position / step);
				if (index >= count)
					index = count - 1;
				s_range range;
				float offset;
				if (index == 0)
				{
					range.from = 1.0f;
					range.to = points[0];
					offset = position;
				}
				else
				{
					range.from = points[index - 1];
					range.to = points[index];
					offset = position - index * step;
				}
				float share = offset / step;
				*volume = factor_to_volume(share * (range.to - range.from) + range.from);
			}
			else
				*volume = rolloff_to_volume((distance / min_distance - 1.0f) * rolloff);
		}
	}
	else
		*volume = 0;
}

// Calculates the volume that is left at an angle to a voice's cone: all of it inside, `outside_volume` outside, and in between a
// straight line. The angles are full ones, in degrees, and `outside` should be the larger one: if both are equal each degree
// beyond them takes `outside_volume` off.
// @retail 0x37ddb6
void __stdcall flat_3d_cone_volume(dword inside, dword outside, long outside_volume, float angle, long *volume)
{
	if (angle <= (float)inside)
		*volume = 0;
	else if (inside < outside && angle >= (float)outside)
		*volume = outside_volume;
	else
	{
		*volume = float_to_long((angle - (float)inside) * outside_volume / (1 > outside - inside ? 1 : outside - inside));
	}
}

// Shares a voice between the front and the rear speakers. Within half a meter around the listener both come closer to one half.
// As in the original a voice straight behind the listener with surround sound jumps from all rear at half a meter to
// just under 5/8 rear and just over 3/8 front just inside that distance. Without `surround` all goes to the front.
// @retail 0x37dfe1
void __stdcall flat_3d_front_and_rear(float distance_factor, float distance, float azimuth, float elevation, dword surround, long *front, long *rear)
{
	if (surround)
	{
		float meters = distance_factor * distance;
		float angle = (float)fabs(azimuth);
		// All is front up to 45 degrees, and rear from 135 on. From the inside out: -1 is ahead and 1 behind; the same from 0 to 1; twice as steep,
		// so that it goes beyond both ends. It is one expression because the original rounds only the result to a float
		float share = 2.0f * ((angle * RECIPROCAL(90.0f) - 1.0f + 1.0f) * 0.5f) - 0.5f;
		if (share > 1.0f)
			share = 1.0f;
		else if (share < 0.0f)
			share = 0.0f;
		if (meters < 0.5f)
			share = ((share - 0.5f) * meters + 1.0f) * 0.5f;
		*front = share_to_volume(1.0f - share);
		*rear = share_to_volume(share);
	}
	else
	{
		*front = 0;
		*rear = k_volume_silent;
	}
}

// Leaves the center speaker silent.
// @retail 0x37e112
void __stdcall flat_3d_center(float, float, long *beside_center, long *center)
{
	*beside_center = 0;
	*center = k_volume_silent;
}

// Calculates how much the Doppler effect changes the pitch of a voice. A positive speed means that the voice moves away. The
// speed times the two factors is what counts, in meters a second: from the speed of sound (342) on, a voice that moves away gets
// the lowest pitch, and one that comes closer goes up by an octave.
// @retail 0x37de46
void __stdcall flat_3d_doppler(float distance_factor, float doppler_factor, float speed, long *pitch)
{
	float value = distance_factor * doppler_factor * speed;
	if (value == 0.0f)
		*pitch = 0;
	else if (value >= k_speed_of_sound)
		*pitch = k_lowest_pitch;
	else if (value <= -k_speed_of_sound)
		*pitch = k_pitch_octave;
	else
		*pitch = factor_to_pitch(1.0f - value * RECIPROCAL(k_speed_of_sound));
}

// Chooses the two head filters of a direction, for the left and for the right ear, by the nearest multiple of three degrees. With
// rear speakers (`surround`) the filters of the front are also used for the rear.
// @retail 0x37e098
void __stdcall flat_3d_head_filters(float azimuth, float elevation, dword surround, const s_head_filter **out)
{
	long angle = float_to_long((float)fabs(azimuth) + 1.5f) / 3 * 3;
	if (surround && angle > 90)
		angle = 180 - angle;
	if (angle > 180)
		angle = 0;
	long index = (180 - angle) / 3;
	index *= 2;
	if (azimuth >= 0.0f)
	{
		out[0] = &g_head_filters[index];
		out[1] = &g_head_filters[index + 1];
	}
	else
	{
		out[1] = &g_head_filters[index];
		out[0] = &g_head_filters[index + 1];
	}
}

// Installs the functions for flat 3-D sound. The direction calculation sets elevation to zero.
// @retail 0x37e126
void flat_3d_install()
{
	g_offset_function = flat_3d_offset;
	g_angles_function = flat_3d_angles;
	g_cone_angle_function = flat_3d_cone_angle;
	g_speed_function = flat_3d_speed;
	g_distance_volume_function = flat_3d_distance_volume;
	g_cone_volume_function = flat_3d_cone_volume;
	g_front_and_rear_function = flat_3d_front_and_rear;
	g_center_function = flat_3d_center;
	g_doppler_function = flat_3d_doppler;
	g_head_filter_function = flat_3d_head_filters;
	g_3d_functions_installed = 2;
}
