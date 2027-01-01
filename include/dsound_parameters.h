// What the title can set of the listener, the reverb and the voices, the formats of samples, and the settings that keep all this.
// Begin with c_device_settings for what all voices share and c_voice_settings for a single voice. s_buffer_description and
// s_stream_description are what the title supplies. Included by dsound_lib.h.
#pragma once
#include "layout_checks.h"

struct s_vector { float x, y, z; };
CHECK_SIZE(s_vector, 0xc);

// 3-D sound: a voice in space is heard relative to the listener. What the title sets is marked in `dirty`; what follows from it is
// calculated again when it is asked for (sound_3d_locate, sound_3d_compute). The low half of the bits belongs to the listener, the
// high half to the voice.
#define k_changed_listener_position     0x00000001
#define k_changed_listener_velocity     0x00000002
#define k_changed_listener_orientation  0x00000004
#define k_changed_all_distance_factors  0x00000008
#define k_changed_all_rolloff_factors   0x00000010
#define k_changed_all_doppler_factors   0x00000020
#define k_changed_listener_right        0x00000040      // calculated, not set by the title
#define k_changed_position              0x00010000
#define k_changed_velocity              0x00020000
#define k_changed_cone_size             0x00040000
#define k_changed_cone_orientation      0x00080000
#define k_changed_cone_outside_volume   0x00100000
#define k_changed_min_max_distance      0x00200000
#define k_changed_mode                  0x00400000
#define k_changed_distance_factor       0x00800000
#define k_changed_rolloff_factor        0x01000000
#define k_changed_doppler_factor        0x02000000
#define k_changed_speakers              0x04000000      // the k_space_ flags
#define k_changed_offset                0x08000000      // this one and the next four are calculated
#define k_changed_distance              0x10000000
#define k_changed_angles                0x20000000
#define k_changed_cone_angle            0x40000000
#define k_changed_speed                 0x80000000

#define k_changed_listener              0x0000003f      // all that the title sets of the listener
#define k_changed_listener_half         0x0000007f
#define k_changed_voice                 0x07ff0000      // all that the title sets of the voice
#define k_changed_voice_half            0xffff0000

// The same for the reverb. The low twelve bits belong to the listener's reverb: one for each value of s_reverb_values, in this
// order. The seven bits of the voice are always set together.
#define k_changed_reverb_rolloff        0x00000004
#define k_changed_reverb_hf_reference   0x00000800
#define k_changed_reverb                0x00000fff
#define k_changed_voice_reverb          0x007f0000

// s_voice_3d::flags
#define k_space_rear_speakers           1               // the voice uses the rear speakers
#define k_space_center_speaker          2               // and the one in the center
#define k_space_mute_far                4               // it is silent at its maximum distance

// s_voice_3d_result::dirty
#define k_result_distance_volume        0x01
#define k_result_cone_volume            0x02
#define k_result_front_and_rear         0x04
#define k_result_center                 0x08
#define k_result_reverb                 0x10
#define k_result_volumes                0x1f            // all of these
#define k_result_doppler                0x20
#define k_result_angles                 0x40
#define k_result_filters                0x80

// public names of DirectSound
#define DS3DMODE_NORMAL               0
#define DS3DMODE_HEADRELATIVE         1               // the position is relative to the listener
#define DS3DMODE_DISABLE              2
// The change is only marked and reaches the processor later, with all others that are marked: with commit_deferred_settings, or with the
// next change that is not deferred. If that changes a value of the listener, all voices that play are brought up to date; if it changes one
// of a voice, only that voice is. A voice that does not play takes its own changes when it starts, but may miss those of the listener
// (c_device::commit_deferred_settings).
#define k_ds3d_deferred                 1

struct s_listener_values          // 0x3c bytes; distances in units of the title's space, speeds in such units a second
{
	s_vector position;            // 0x0
	s_vector velocity;            // 0xc
	s_vector front;               // 0x18
	s_vector top;                 // 0x24
	float distance_factor;        // 0x30: meters in a unit of the title's space
	float rolloff_factor;         // 0x34: 1 gives about 6 dB less per doubling on the usual curve when the voice factor is also 1
	float doppler_factor;         // 0x38: how strong the Doppler effect is, 1 = as in nature
};
CHECK_SIZE(s_listener_values, 0x3c);

struct s_sized_listener_values { dword size; s_listener_values values; };      // as in the title's calls: with its size in front
CHECK_SIZE(s_sized_listener_values, 0x40);
extern const s_sized_listener_values g_default_listener;

struct s_listener                 // 0x50 bytes
{
	dword dirty;                  // k_changed_ bits
	dword known;                  // k_changed_ bits of the calculated values that were calculated at least once
	s_listener_values values;     // 0x8
	s_vector right;               // 0x44: top crossed with front
};
CHECK_SIZE(s_listener, 0x50);

// The reverb values are those of the public guideline I3DL2 for interactive 3-D sound. Volumes are in hundredths of a decibel;
// "high frequencies" are those from hf_reference on, and their volumes come on top of the other ones.
struct s_reverb_values            // 0x30 bytes: the room around the listener
{
	long room;                    // volume of the whole effect
	long room_hf;                 // volume of its high frequencies
	float room_rolloff_factor;    // multiplied by the voice's room_rolloff_factor and its distance for the reverb level
	float decay_time;             // seconds
	float decay_hf_ratio;         // of high frequencies, relative to decay_time
	long reflections;             // volume of the early reflections
	float reflections_delay;      // seconds
	long reverb;                  // volume of the late reverb
	float reverb_delay;           // seconds
	float diffusion;              // percent
	float density;                // percent
	float hf_reference;           // the frequency that counts as high, in hertz
};
CHECK_SIZE(s_reverb_values, 0x30);

struct s_reverb { dword dirty; s_reverb_values values; };
CHECK_SIZE(s_reverb, 0x34);

struct s_voice_reverb_values      // 0x24 bytes: a voice in that room
{
	long direct;                  // volume of the direct sound
	long direct_hf;               // volume of its high frequencies
	long room;                    // volume of what goes to the reverb
	long room_hf;                 // volume of its high frequencies. The library stores it but leaves it out of the calculation
	float room_rolloff_factor;    // the voice's multiplier for the listener's room rolloff
	long obstruction;             // something between voice and listener: volume of the high frequencies
	float obstruction_lf_ratio;   // the part of it that also holds for low frequencies
	long occlusion;               // a wall between them: the same, but the reverb is also dampened
	float occlusion_lf_ratio;     // fraction of the occlusion applied to low frequencies, also in the reverb
};
CHECK_SIZE(s_voice_reverb_values, 0x24);

struct s_voice_reverb { dword dirty; s_voice_reverb_values values; };
CHECK_SIZE(s_voice_reverb, 0x28);

struct s_voice_3d_values          // 0x48 bytes
{
	s_vector position;            // 0x0: in the title's units, relative to the listener in DS3DMODE_HEADRELATIVE
	s_vector velocity;            // 0xc: in those units per second
	dword inside_cone;            // 0x18: the full angles of the two cones around cone_orientation, in degrees
	dword outside_cone;           // 0x1c
	s_vector cone_orientation;    // 0x20
	long cone_outside_volume;     // 0x2c: hundredths of a decibel
	float min_distance;           // 0x30: full volume up to this distance in the title's units
	float max_distance;           // 0x34: volume stops falling here. k_space_mute_far silences the voice at this distance
	dword mode;                   // 0x38, a DS3DMODE_ number
	float distance_factor;        // 0x3c: these three are multiplied by those of the listener
	float rolloff_factor;         // 0x40
	float doppler_factor;         // 0x44
};
CHECK_SIZE(s_voice_3d_values, 0x48);

struct s_sized_voice_3d_values { dword size; s_voice_3d_values values; };      // as in the title's calls: with its size in front
CHECK_SIZE(s_sized_voice_3d_values, 0x4c);

struct s_voice_3d                 // 0x7c bytes
{
	dword dirty;                  // k_changed_ bits
	dword known;                  // k_changed_ bits of the calculated values that were calculated at least once
	s_voice_3d_values values;     // 0x8
	float *rolloff_points;        // 0x50: amplitude factors at equal steps from min_distance to max_distance. Null or zero count selects the usual curve
	dword rolloff_count;          // 0x54: number of steps. The starting factor of 1 is implicit
	dword flags;                  // 0x58: k_space_ bits
	s_vector offset;              // 0x5c: the direction from the listener to the voice, of length 1 (flat_3d_offset names the exceptions)
	float distance;               // 0x68: in the title's units, ignoring height in flat_3d_offset
	float speed;                  // 0x6c: relative speed in those units per second, positive away from the listener
	float cone_angle;             // 0x70: the full angle of the cone on whose rim the listener stands, in degrees
	float azimuth;                // 0x74: direction in degrees, 0 ahead and 90 to the right
	float elevation;              // 0x78: height in degrees, always 0 in flat_3d_angles
};
CHECK_SIZE(s_voice_3d, 0x7c);

struct s_voice_space : s_voice_3d // 0xa4 bytes: all that a voice in space needs
{
	s_voice_reverb reverb;        // 0x7c
};
CHECK_SIZE(s_voice_space, 0xa4);

struct s_voice_3d_result          // 0x38 bytes: what the parameters come to. The volumes are in hundredths of a decibel
{
	dword dirty;                  // k_result_ bits
	long distance_volume;         // 0x4
	long cone_volume;             // 0x8
	long front_volume;            // 0xc
	long rear_volume;             // 0x10
	long beside_center_volume;    // of the front speakers beside the center
	long center_volume;
	long direct_volume;           // what the reverb values leave of the direct sound
	long reverb_volume;           // of what goes to the reverb
	long doppler_pitch;           // 0x24: pitch change in units of 1/4096 octave
	float azimuth;                // 0x28: degrees, positive to the right
	float elevation;              // 0x2c: degrees above the listener's horizontal plane
	long direct_filter;           // low-pass filter of the direct sound, which dampens the high frequencies: see low_pass_pole
	long reverb_filter;           // and of what goes to the reverb
};
CHECK_SIZE(s_voice_3d_result, 0x38);

// ---- the chosen 3-D functions; flat_3d_install sets them

struct s_head_filter              // what one ear hears of a sound from some direction
{
	byte values[2 * k_head_filter_pairs + 1];     // they go into the processor's registers as they are
	byte delay;                   // how much later the sound comes to the ear that is turned away. In the register it is below 0 if
	                              // that is the right ear
};
CHECK_SIZE(s_head_filter, 0x20);

typedef void (__stdcall *offset_function)(dword mode, const s_vector *listener, const s_vector *voice, s_vector *offset, float *distance);
typedef void (__stdcall *angles_function)(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset,
	float distance, float *azimuth, float *elevation);
typedef void (__stdcall *cone_angle_function)(const s_vector *orientation, const s_vector *offset, float *angle);
typedef void (__stdcall *speed_function)(dword mode, const s_vector *listener_velocity, const s_vector *voice_velocity, const s_vector *offset,
	float *speed);
typedef void (__stdcall *distance_volume_function)(float rolloff, float min_distance, float max_distance, const float *points, dword count,
	float distance, dword mute, long *volume);
typedef void (__stdcall *cone_volume_function)(dword inside, dword outside, long outside_volume, float angle, long *volume);
typedef void (__stdcall *front_and_rear_function)(float distance_factor, float distance, float azimuth, float elevation, dword surround,
	long *front, long *rear);
typedef void (__stdcall *center_function)(float azimuth, float elevation, long *beside_center, long *center);
typedef void (__stdcall *doppler_function)(float distance_factor, float doppler_factor, float speed, long *pitch);
typedef void (__stdcall *head_filter_function)(float azimuth, float elevation, dword surround, const s_head_filter **out);

extern offset_function g_offset_function;
extern angles_function g_angles_function;
extern cone_angle_function g_cone_angle_function;
extern speed_function g_speed_function;
extern distance_volume_function g_distance_volume_function;
extern cone_volume_function g_cone_volume_function;
extern front_and_rear_function g_front_and_rear_function;
extern center_function g_center_function;
extern doppler_function g_doppler_function;
extern head_filter_function g_head_filter_function;

void __stdcall sound_3d_locate(s_listener *listener, s_voice_3d *voice);
void __stdcall sound_3d_compute(const s_listener *listener, const s_voice_3d *voice, const s_reverb *reverb, const s_voice_reverb *voice_reverb,
	s_voice_3d_result *out);
void __stdcall sound_3d_angles(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset,
	float distance, float *azimuth, float *elevation);
void __stdcall sound_3d_head_filters(float azimuth, float elevation, dword surround, const s_head_filter **out);
void __stdcall sound_3d_reverb(float distance, float room_rolloff, float hf_reference, const s_voice_reverb *reverb,
	long *direct_volume, long *reverb_volume, long *direct_filter, long *reverb_filter);
void __stdcall cross_product(const s_vector *a, const s_vector *b, s_vector *product);
float __stdcall vector_length(const s_vector *vector);
float __stdcall normalize_on_ground(s_vector *vector);
void flat_3d_install();

// The processor mixes all voices into 32 sums, the mix bins; a voice plays into up to eight of them. The first six go to the
// speakers, in the order of the channel mask of the public wave format.
enum e_mixbin
{
	_mixbin_front_left, _mixbin_front_right, _mixbin_front_center, _mixbin_low_frequency, _mixbin_back_left, _mixbin_back_right,
	_mixbin_3d_front,              // 6 and 7: voices in space, left and right
	_mixbin_3d_rear = 8,           // 8 and 9
	_mixbin_reverb = 10,           // what goes to the reverb
	_mixbin_returns = 11,          // the first one whose sum the effects return
	_mixbin_mixing = 31,           // where buffers with k_voice_mixes read
	k_mixbin_count
};
#define k_mixbin_none       0xffffffff          // s_mixbin_volume::mixbin of a place that is not used
#define k_mixbin_number_bits 5                  // that a mix bin's number takes in a register,
#define k_mixbin_number_mask (k_mixbin_count - 1) // and what they can hold
#define k_mixbins_per_voice 8

struct s_mixbins { dword count; s_mixbin_volume *entries; };
CHECK_SIZE(s_mixbins, 0x8);
extern s_mixbins g_space_mixbins;               // those that a voice in space plays into, without the reverb

struct s_effect_map               // which effects of the title's image have a purpose for the library
{
	dword reverb;                 // number of the effect that is the listener's reverb, or k_effect_none
	dword unknown_4;              // the title gives it, k_effect_none without a map; nothing here reads it
};
CHECK_SIZE(s_effect_map, 0x8);
#define k_effect_none 0xffffffff

// public names of Windows, but for the last one
#define WAVE_FORMAT_EXTENSIBLE 0xfffe
#define WAVE_FORMAT_PACKED     0x69           // the console's compressed format: ADPCM, four bits a sample in blocks of 64
#define k_packed_block_samples   64

struct s_wave_format              // the public wave format (WAVEFORMATEX), and the first two that WAVEFORMATEXTENSIBLE adds
{
	word tag;                     // WAVE_FORMAT_PCM, WAVE_FORMAT_PACKED or WAVE_FORMAT_EXTENSIBLE
	word channels;
	dword rate;                   // 0x4: samples per second
	dword bytes_per_second;       // 0x8
	word block_size;              // 0xc: bytes of one sample of all channels; of WAVE_FORMAT_PACKED of a block of 64
	word bits;                    // 0xe: of a sample
	word extra_size;              // 0x10: bytes that follow
	word samples_per_block;       // 0x12: from here on only with WAVE_FORMAT_EXTENSIBLE
	dword channel_mask;           // 0x14: speaker bits in channel order, low bit first
};
CHECK_SIZE(s_wave_format, 0x18);

struct s_voice_format             // 0xc bytes
{
	word tag;                     // WAVE_FORMAT_PCM or WAVE_FORMAT_PACKED, also for an extensible input
	byte channels;               // low byte of the channel count
	byte bits;                    // 8, 16, 24 or 32 bits per PCM sample, 4 for WAVE_FORMAT_PACKED
	dword rate;                   // samples per channel per second
	dword block_size;             // bytes for all channels, one sample each or 64 compressed. Only the low byte is copied
};
CHECK_SIZE(s_voice_format, 0xc);

struct s_position_event           // the library signals `event` when a buffer passes this position
{
	dword position;               // bytes from the play start, or k_dsbpn_offsetstop
	void *event;
};
CHECK_SIZE(s_position_event, 0x8);
#define k_dsbpn_offsetstop 0xffffffff           // signals when the buffer stops (public name of DirectSound)

// ---- what the title can set of a voice. The numbers of oscillators, envelopes and filters are packed into registers, each into a
// ---- field of 2 to 16 bits (see c_hardware_voice): higher bits are lost. Their units show in the game: a delay counts in 1/1500 s,
// ---- the speed of an oscillator is 43.69 for each hertz, and the attack and the release of an envelope count in blocks of 512
// ---- samples at 48 kHz, 1/93.75 s

// One of the two oscillators (LFO), which move a voice up and down slowly and regularly. The first can move the pitch, the filter
// and the volume, the second only the pitch.
struct s_oscillator
{
	dword index;                  // 0 or 1
	dword delay;                  // low 15 bits. Any nonzero delay sets the restart bit
	dword delta;                  // low 10 bits
	long pitch;                   // low byte of each amount
	long filter;
	long volume;
};
CHECK_SIZE(s_oscillator, 0x18);

// One of the two envelopes, which move a voice once from its start to its end. The first can move the pitch and the filter. The
// names of the times follow the usual order of an envelope; the code only shows which two share a register.
struct s_envelope
{
	dword index;                  // 0 or 1
	dword mode;                   // low four bits go to the start register
	dword delay;
	dword attack;
	dword hold;
	dword decay;
	dword release;                // the last part: it begins when the title asks for it
	dword sustain;                // the level at which the envelope stays until then
	long pitch;                   // low byte of each amount
	long filter;
};
CHECK_SIZE(s_envelope, 0x28);

// quality: how narrow the filter is, 0 to 7; the game computes it so. The low 16 bits of each coefficient count. For a voice with a
// result of the 3-D sound the last two are not used.
struct s_filter { dword mode; dword quality; dword coefficients[4]; };
CHECK_SIZE(s_filter, 0x18);
#define k_filter_off        0                   // s_filter::mode; other numbers than these two come from the title
#define k_filter_for_reverb 3                   // what the library sets for the first 64 processor voices in place of k_filter_off

struct s_voice_levels             // 0x5c bytes. The first processor voice supplies bin levels and pitch. Volumes are in hundredths of a decibel
{
	dword mixbin_count;
	s_mixbin_volume volumes[k_mixbins_per_voice]; // unused slots have k_mixbin_none. The eighth level takes four bits from the seventh
	long pitch;                   // 0x44: signed, 4096 per octave above or below 48 kHz
	long distance_volume;         // 0x48: from here on what the voice's place comes to, 0 for others
	long cone_volume;
	long doppler_pitch;           // change in the same units as pitch
	long direct_volume;
	long reverb_volume;
};
CHECK_SIZE(s_voice_levels, 0x5c);

// ---- settings

extern dword g_speaker_configuration;         // which speakers the console plays for, as k_speakers_ bits
extern dword g_forced_speaker_configuration;  // the same, forced by the title, or k_speakers_from_console

#define k_speakers_from_console 0xffffffff      // the title forces nothing
#define k_speakers_kind         0xffff          // one of the next three
#define k_speakers_stereo       0
#define k_speakers_mono         1
#define k_speakers_surround     2
#define k_speakers_encoded      0x10000         // the digital output gets an encoded stream for all speakers, not plain stereo
#define k_speakers_valid        0x3ffff         // bits that a title may force
#define k_speakers_no_rear      0x80000000      // voices in space do not use the rear speakers

// true if there are speakers behind the listener
#define HAS_REAR_SPEAKERS     ((g_speaker_configuration & k_speakers_kind) == k_speakers_surround || (g_speaker_configuration & k_speakers_encoded))

class c_buffer;

// The settings that apply to all voices.
// @symbol ??_7c_device_settings@@6B@ 0x4170e4
// @symbol ??_Gc_device_settings@@UAEPAXI@Z 0x37ccf9
// @symbol ??0c_device_settings@@QAE@XZ 0x37cc6a
class c_device_settings : public c_object      // 0xb4 bytes
{
public:
	s_effect_map effect_map;      // 0x8
	byte headroom[k_mixbin_count];  // 0x10: 0 to 7 for each mix bin; the code does not show in which unit
	s_listener listener;          // 0x30
	s_reverb reverb;              // 0x80

	c_device_settings();
	void set_effect_map(const s_effect_map *map);
};
CHECK_SIZE(c_device_settings, 0xb4);

// Flags of a buffer or stream. The title gives them, but for k_voice_has_result and k_voice_borrows_data, which the library sets.
// Names in brackets are the public ones of DirectSound.
#define k_voice_3d              0x10            // the voice is placed in space (DSBCAPS_CTRL3D)
#define k_voice_mixes           0x2000          // a buffer that mixes what other voices play into it
#define k_voice_mute_far        0x20000         // silent from the maximum distance on (DSBCAPS_MUTE3DATMAXDISTANCE)
#define k_voice_takes_late      0x40000         // takes processor voices only to play, and gives them back then (DSBCAPS_LOCDEFER)
#define k_voice_plays_return    0x80000         // a buffer that plays what the effects return in a mix bin; voices can play into it, too
#define k_voice_plays_return_only 0x100000      // the same, but other voices cannot play into it
#define k_voice_takes_first_64  0x200000        // takes a processor voice that can be placed in space
#define k_voice_wants_result    0x400000        // has an s_voice_3d_result though it is not placed in space
#define k_voice_has_result      0x1000000       // there is an s_voice_3d_result; the library sets this, even if it finds no memory for one
#define k_voice_packet_per_part 0x20000000      // a stream: each part of the list has only one packet
                                              // 0x40000000: k_voice_packets_at_once, see media_objects.h
#define k_voice_borrows_data    0x80000000      // the samples are memory of the title or of the effects, so the buffer does not free them

#define k_voice_plays_returns   (k_voice_plays_return | k_voice_plays_return_only)
#define k_voice_reads_mixbin    (k_voice_mixes | k_voice_plays_returns)
#define k_voice_is_output       (k_voice_mixes | k_voice_plays_return)              // other voices can play into it
#define k_voice_first_64        (k_voice_3d | k_voice_takes_first_64)

// The settings that buffers and streams have in common.
// @symbol ??_7c_voice_settings@@6B@ 0x417130
// @symbol ??_Gc_voice_settings@@UAEPAXI@Z 0x37cdaf
// @symbol ??1c_voice_settings@@UAE@XZ 0x37c7d8
class c_voice_settings : public c_object       // 0xbc bytes
{
public:
	dword flags;                  // 0x8: k_voice_ bits, including those the library adds
	s_voice_format format;        // 0xc
	long pitch;                   // 0x18: 0 at 48 kHz, 4096 more per octave before Doppler and output buffer adjustments
	long volume;                  // 0x1c: hundredths of a decibel with headroom already subtracted
	long headroom;                // 0x20: how far the voice always stays below its volume, in hundredths of a decibel
	dword mixbin_count;           // 0x24
	byte mixbins[k_mixbins_per_voice];   // 0x28: up to eight slots split among processor voices in order. Bin numbers can repeat
	long volumes[k_mixbin_count]; // 0x30: hundredths of a decibel indexed by bin number, shared by repeated entries
	c_buffer *output;             // 0xb0, the buffer that it plays into
	s_voice_space *voice_3d;      // 0xb4: allocated for k_voice_3d
	s_voice_3d_result *result_3d; // 0xb8: requested by k_voice_3d or k_voice_wants_result

	virtual ~c_voice_settings();
	// The bytes of one sample of all channels, rounded down: 0 for one channel of the compressed format, which has 4 bits.
	dword sample_size() const { return (dword)format.bits * format.channels / 8; }
	byte processor_voices() const { return (byte)(((format.channels - 1) >> 1) + 1); }   // how many the format needs
	void set_mixbin_volumes(const s_mixbins *volumes);
	void fill_mixbins(dword mixbin);
	void set_mixbins(const s_mixbins *mixbins);
	void set_output(c_buffer *output);
	HRESULT open_voice(dword flags, const s_wave_format *format, const s_mixbins *mixbins);
	long set_format(const s_wave_format *format, long take_speakers);        // true: the mix bins are set, too
};
CHECK_SIZE(c_voice_settings, 0xbc);

struct s_buffer_description       // 0x18 bytes, what the title gives
{
	dword size;                   // of this structure
	dword flags;                  // k_voice_ bits
	dword bytes;                  // sample bytes to allocate now. With 0 the title or the effects can supply data later
	const s_wave_format *format;  // not used if the buffer reads a mix bin
	const s_mixbins *mixbins;     // 0 = the usual ones
	dword input_mixbin;           // which one it reads, with k_voice_plays_returns
};
CHECK_SIZE(s_buffer_description, 0x18);

// The settings of a buffer.
// @symbol ??_7c_buffer_settings@@6B@ 0x41718c
// @symbol ??_Gc_buffer_settings@@UAEPAXI@Z 0x37d4a3
// @symbol ??1c_buffer_settings@@UAE@XZ 0x37cecc
class c_buffer_settings : public c_voice_settings   // 0xe0 bytes
{
public:
	void *data;                   // 0xbc
	dword size;                   // 0xc0: this one and the next four in bytes; the loop counts from play_start on
	dword play_start;             // 0xc4
	dword play_length;            // 0xc8
	dword loop_start;             // 0xcc
	dword loop_length;            // 0xd0
	dword input_mixbin;           // 0xd4: _mixbin_mixing for a mixer, the title's bin for a return
	s_position_event *position_events;   // 0xd8: sorted copy of the title's positions, stop events last
	dword position_event_count;   // 0xdc

	c_buffer_settings() {}
	virtual ~c_buffer_settings();
	HRESULT set_position_events(dword count, const s_position_event *events);
	void set_play_region(dword start, dword length);
	HRESULT set_data(void *data, dword size);
	HRESULT open(const s_buffer_description *description);
};
CHECK_SIZE(c_buffer_settings, 0xe0);

struct s_stream_description       // 0x18 bytes, what the title gives
{
	dword flags;                  // k_voice_ bits
	dword packet_count;           // how many packets may wait at the same time
	const s_wave_format *format;
	packet_function callback;     // called for each finished packet. Without it the packet context is an event if set
	void *callback_context;       // is handed to it
	const s_mixbins *mixbins;     // null lets the format or the usual routing choose the bins
};
CHECK_SIZE(s_stream_description, 0x18);

// The settings of a stream.
// @symbol ??_7c_stream_settings@@6B@ 0x41719c
// @symbol ??_Gc_stream_settings@@UAEPAXI@Z 0x37d03d
class c_stream_settings : public c_voice_settings   // 0xc8 bytes
{
public:
	dword packet_count;           // 0xbc: number of packet records allocated when the stream opens
	packet_function callback;     // the title's function for finished packets, 0 = none
	void *callback_context;       // is handed to it

	c_stream_settings() {}
	virtual ~c_stream_settings() {}
	HRESULT open(const s_stream_description *description);
};
CHECK_SIZE(c_stream_settings, 0xc8);
