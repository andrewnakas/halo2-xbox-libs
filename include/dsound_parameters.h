// What the title can set of the listener, the reverb and the voices, the formats of samples, and the settings that keep all this.
// Begin with c_device_settings for what all voices share and c_voice_settings for a single voice. s_buffer_description and
// s_stream_description are what the title supplies. Included by dsound_lib.h.
#pragma once

struct s_vector { float x, y, z; };

// 3-D sound: a voice in space is heard relative to the listener. What the title sets is marked in `dirty`; what follows from it is
// calculated again when it is asked for (sound_3d_locate, sound_3d_compute). The low half of the bits belongs to the listener, the
// high half to the voice.
#define CHANGED_LISTENER_POSITION     0x00000001
#define CHANGED_LISTENER_VELOCITY     0x00000002
#define CHANGED_LISTENER_ORIENTATION  0x00000004
#define CHANGED_ALL_DISTANCE_FACTORS  0x00000008
#define CHANGED_ALL_ROLLOFF_FACTORS   0x00000010
#define CHANGED_ALL_DOPPLER_FACTORS   0x00000020
#define CHANGED_LISTENER_RIGHT        0x00000040      // calculated, not set by the title
#define CHANGED_POSITION              0x00010000
#define CHANGED_VELOCITY              0x00020000
#define CHANGED_CONE_SIZE             0x00040000
#define CHANGED_CONE_ORIENTATION      0x00080000
#define CHANGED_CONE_OUTSIDE_VOLUME   0x00100000
#define CHANGED_MIN_MAX_DISTANCE      0x00200000
#define CHANGED_MODE                  0x00400000
#define CHANGED_DISTANCE_FACTOR       0x00800000
#define CHANGED_ROLLOFF_FACTOR        0x01000000
#define CHANGED_DOPPLER_FACTOR        0x02000000
#define CHANGED_SPEAKERS              0x04000000      // the SPACE_ flags
#define CHANGED_OFFSET                0x08000000      // this one and the next four are calculated
#define CHANGED_DISTANCE              0x10000000
#define CHANGED_ANGLES                0x20000000
#define CHANGED_CONE_ANGLE            0x40000000
#define CHANGED_SPEED                 0x80000000

#define CHANGED_LISTENER              0x0000003f      // all that the title sets of the listener
#define CHANGED_LISTENER_HALF         0x0000007f
#define CHANGED_VOICE                 0x07ff0000      // all that the title sets of the voice
#define CHANGED_VOICE_HALF            0xffff0000

// The same for the reverb. The low twelve bits belong to the listener's reverb: one for each value of s_reverb_values, in this
// order. The seven bits of the voice are always set together.
#define CHANGED_REVERB_ROLLOFF        0x00000004
#define CHANGED_REVERB_HF_REFERENCE   0x00000800
#define CHANGED_REVERB                0x00000fff
#define CHANGED_VOICE_REVERB          0x007f0000

// s_voice_3d::flags
#define SPACE_REAR_SPEAKERS           1               // the voice uses the rear speakers
#define SPACE_CENTER_SPEAKER          2               // and the one in the center
#define SPACE_MUTE_FAR                4               // it is silent at its maximum distance

// s_voice_3d_result::dirty
#define RESULT_DISTANCE_VOLUME        0x01
#define RESULT_CONE_VOLUME            0x02
#define RESULT_PAN                    0x04
#define RESULT_CENTER                 0x08
#define RESULT_REVERB                 0x10
#define RESULT_VOLUMES                0x1f            // all of these
#define RESULT_DOPPLER                0x20
#define RESULT_ANGLES                 0x40
#define RESULT_FILTERS                0x80

// public names of DirectSound
#define DS3DMODE_NORMAL               0
#define DS3DMODE_HEADRELATIVE         1               // the position is relative to the listener
#define DS3DMODE_DISABLE              2
#define DS3D_DEFERRED                 1               // the change waits for commit_deferred_settings

struct s_listener_values          // 0x3c bytes; distances in units of the title's space, speeds in such units a second
{
	s_vector position;            // 0x0
	s_vector velocity;            // 0xc
	s_vector front;               // 0x18
	s_vector top;                 // 0x24
	float distance_factor;        // 0x30: meters in a unit of the title's space
	float rolloff_factor;         // 0x34: how fast voices get quieter, 1 = by six decibels with each doubling of the distance
	float doppler_factor;         // 0x38: how strong the Doppler effect is, 1 = as in nature
};

struct s_listener                 // 0x50 bytes
{
	dword dirty;                  // CHANGED_ bits
	dword known;                  // CHANGED_ bits of the calculated values that were calculated at least once
	s_listener_values values;     // 0x8
	s_vector right;               // 0x44: follows from front and top
};

// The reverb values are those of the public guideline I3DL2 for interactive 3-D sound. Volumes are in hundredths of a decibel;
// "high frequencies" are those from hf_reference on, and their volumes come on top of the other ones.
struct s_reverb_values            // 0x30 bytes: the room around the listener
{
	long room;                    // volume of the whole effect
	long room_hf;                 // volume of its high frequencies
	float room_rolloff_factor;
	float decay_time;             // seconds
	float decay_hf_ratio;         // of high frequencies, relative to decay_time
	long reflections;             // volume of the early reflections
	float reflections_delay;      // seconds
	long reverb;                  // volume of the late reverb
	float reverb_delay;           // seconds
	float diffusion;              // percent
	float density;                // percent
	float hf_reference;           // the frequency that counts as high
};

struct s_reverb { dword dirty; s_reverb_values values; };

struct s_voice_reverb_values      // 0x24 bytes: a voice in that room
{
	long direct;                  // volume of the direct sound
	long direct_hf;               // volume of its high frequencies
	long room;                    // volume of what goes to the reverb
	long room_hf;                 // volume of its high frequencies; nothing here reads it
	float room_rolloff_factor;
	long obstruction;             // something between voice and listener: volume of the high frequencies
	float obstruction_lf_ratio;   // the part of it that also holds for low frequencies
	long occlusion;               // a wall between them: the same, but the reverb is also dampened
	float occlusion_lf_ratio;
};

struct s_voice_reverb { dword dirty; s_voice_reverb_values values; };

struct s_voice_3d_values          // 0x48 bytes
{
	s_vector position;            // 0x0
	s_vector velocity;            // 0xc
	dword inside_cone;            // 0x18: the full angles of the two cones around cone_orientation, in degrees
	dword outside_cone;           // 0x1c
	s_vector cone_orientation;    // 0x20
	long cone_outside_volume;     // 0x2c
	float min_distance;           // 0x30
	float max_distance;           // 0x34
	dword mode;                   // 0x38, a DS3DMODE_ number
	float distance_factor;        // 0x3c: these three are multiplied by those of the listener
	float rolloff_factor;         // 0x40
	float doppler_factor;         // 0x44
};

struct s_voice_3d                 // 0x7c bytes
{
	dword dirty;                  // CHANGED_ bits
	dword known;                  // CHANGED_ bits of the calculated values that were calculated at least once
	s_voice_3d_values values;     // 0x8
	float *rolloff_points;        // 0x50: a curve of the title's own, 0 = none
	dword rolloff_count;          // 0x54
	dword flags;                  // 0x58: SPACE_ bits
	s_vector offset;              // 0x5c: the direction from the listener to the voice, of length 1
	float distance;               // 0x68
	float speed;                  // how fast it moves away from the listener
	float cone_angle;             // 0x70: the full angle of the cone on whose rim the listener stands, in degrees
	float azimuth;                // 0x74: the direction in which the listener hears the voice, in degrees: 0 = ahead, 90 = right,
	float elevation;              // 0x78: and the height of that direction
};

struct s_voice_space : s_voice_3d // 0xa4 bytes: all that a voice in space needs
{
	s_voice_reverb reverb;        // 0x7c
};

struct s_voice_3d_result          // 0x38 bytes: what the parameters come to in the units of the processor
{
	dword dirty;                  // RESULT_ bits
	long distance_volume;         // 0x4
	long cone_volume;             // 0x8
	long front_volume;            // 0xc
	long rear_volume;             // 0x10
	long beside_center_volume;    // of the front speakers beside the center
	long center_volume;
	long direct_volume;           // what the reverb values leave of the direct sound
	long reverb_volume;           // of what goes to the reverb
	long doppler_pitch;           // 0x24
	float azimuth;                // 0x28
	float elevation;              // 0x2c
	long direct_filter;           // low-pass filter of the direct sound, which dampens the high frequencies: see low_pass_pole
	long reverb_filter;           // and of what goes to the reverb
};

// ---- the chosen 3-D functions; flat_3d_install sets them

struct s_head_filter              // what one ear hears of a sound from some direction
{
	byte values[31];              // the values and the delay go into the processor's registers as they are
	byte delay;                   // how much later the sound comes to the ear that is turned away
};

typedef void (__stdcall *offset_function)(dword mode, const s_vector *listener, const s_vector *voice, s_vector *offset, float *distance);
typedef void (__stdcall *angles_function)(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset, float distance, float *azimuth, float *elevation);
typedef void (__stdcall *cone_angle_function)(const s_vector *orientation, const s_vector *offset, float *angle);
typedef void (__stdcall *speed_function)(dword mode, const s_vector *listener, const s_vector *voice, const s_vector *offset, float *speed);
typedef void (__stdcall *distance_volume_function)(float rolloff, float min_distance, float max_distance, const float *points, dword count, float distance, dword mute, long *volume);
typedef void (__stdcall *cone_volume_function)(dword inside, dword outside, long outside_volume, float angle, long *volume);
typedef void (__stdcall *pan_function)(float distance_factor, float distance, float azimuth, float elevation, dword surround, long *front, long *rear);
typedef void (__stdcall *center_function)(float azimuth, float elevation, long *beside_center, long *center);
typedef void (__stdcall *doppler_function)(float distance_factor, float doppler_factor, float speed, long *pitch);
typedef void (__stdcall *head_filter_function)(float azimuth, float elevation, dword surround, const s_head_filter **out);

extern offset_function g_offset_function;
extern angles_function g_angles_function;
extern cone_angle_function g_cone_angle_function;
extern speed_function g_speed_function;
extern distance_volume_function g_distance_volume_function;
extern cone_volume_function g_cone_volume_function;
extern pan_function g_pan_function;
extern center_function g_center_function;
extern doppler_function g_doppler_function;
extern head_filter_function g_head_filter_function;

void __stdcall sound_3d_locate(s_listener *listener, s_voice_3d *voice);
void __stdcall sound_3d_compute(const s_listener *listener, const s_voice_3d *voice, const s_reverb *reverb, const s_voice_reverb *voice_reverb, s_voice_3d_result *out);
void __stdcall sound_3d_angles(dword mode, const s_vector *front, const s_vector *top, const s_vector *right, const s_vector *offset, float distance, float *azimuth, float *elevation);
void __stdcall sound_3d_head_filters(float azimuth, float elevation, dword surround, const s_head_filter **out);
void __stdcall sound_3d_reverb(float distance, float room_rolloff, float hf_reference, const s_voice_reverb *reverb, long *direct_volume, long *reverb_volume, long *direct_filter, long *reverb_filter);
void __stdcall cross_product(const s_vector *a, const s_vector *b, s_vector *product);
float __stdcall vector_length(const s_vector *vector);
float __stdcall normalize_on_ground(s_vector *vector);
void flat_3d_install();

// The processor mixes all voices into 32 sums, the mix bins; a voice plays into up to eight of them. The first six go to the
// speakers, in the order of the channel mask of the public wave format.
enum
{
	MIXBIN_FRONT_LEFT, MIXBIN_FRONT_RIGHT, MIXBIN_FRONT_CENTER, MIXBIN_LOW_FREQUENCY, MIXBIN_BACK_LEFT, MIXBIN_BACK_RIGHT,
	MIXBIN_3D_FRONT,              // 6 and 7: voices in space, left and right
	MIXBIN_3D_REAR = 8,           // 8 and 9
	MIXBIN_REVERB = 10,           // what goes to the reverb
	MIXBIN_RETURNS = 11,          // the first one whose sum the effects return
	MIXBIN_MIXING = 31,           // where buffers with VOICE_MIXES read
	MIXBIN_COUNT
};
#define MIXBIN_NONE       0xffffffff          // s_mixbin_volume::mixbin of a place that is not used
#define MIXBINS_PER_VOICE 8

struct s_mixbin_volume { dword mixbin; long volume; };
struct s_mixbins { dword count; s_mixbin_volume *entries; };

struct s_effect_map               // which effects of the title's image have a purpose for the library
{
	dword reverb;                 // number of the effect that is the listener's reverb, or EFFECT_NONE
	dword field_4;
};
#define EFFECT_NONE 0xffffffff

// public names of Windows, but for the last one
#define WAVE_FORMAT_PCM        1
#define WAVE_FORMAT_EXTENSIBLE 0xfffe
#define WAVE_FORMAT_PACKED     0x69           // the console's compressed format: ADPCM, four bits a sample in blocks of 64
#define PACKED_BLOCK_SAMPLES   64

struct s_wave_format              // the public wave format header
{
	word tag;
	word channels;
	dword rate;
	dword bytes_per_second;
	word block_size;
	word bits;
	word extra_size;
	word samples_per_block;
	dword channel_mask;
};

struct s_voice_format             // 0xc bytes
{
	word tag;
	byte channels;
	byte bits;
	dword rate;
	dword block_size;             // bytes in a block: one sample of all channels, or 64 samples of compressed data
};

struct s_position_event           // the library signals `event` when a buffer passes this position
{
	dword position;               // in bytes, or DSBPN_OFFSETSTOP
	dword event;
};
#define DSBPN_OFFSETSTOP 0xffffffff           // signals when the buffer stops (public name of DirectSound)

// ---- what the title can set of a voice. The values of oscillators, envelopes and filters go into the processor's registers as they
// ---- are; nothing here shows their units

// One of the two oscillators (LFO), which move a voice up and down slowly and regularly. The first can move the pitch, the filter
// and the volume, the second only the pitch.
struct s_oscillator
{
	dword index;                  // 0 or 1
	dword delay;                  // before it starts
	dword delta;                  // how fast it goes
	long pitch;                   // how much it moves the three
	long filter;
	long volume;
};

// One of the two envelopes, which move a voice once from its start to its end. The first can move the pitch and the filter. The
// names of the times follow the usual order of an envelope; the code only shows which two share a register.
struct s_envelope
{
	dword index;                  // 0 or 1
	dword mode;
	dword delay;
	dword attack;
	dword hold;
	dword decay;
	dword release;                // the last part: it begins when the title asks for it
	dword sustain;                // the level at which the envelope stays until then
	long pitch;
	long filter;
};

struct s_filter { dword mode; dword kind; dword coefficients[4]; };
#define FILTER_OFF        0                   // s_filter::mode; other numbers than these two come from the title
#define FILTER_FOR_REVERB 3                   // what the library sets for the first 64 processor voices in place of FILTER_OFF

struct s_voice_levels             // 0x5c bytes: what the processor uses at the moment
{
	dword mixbin_count;
	s_mixbin_volume volumes[MIXBINS_PER_VOICE];
	long pitch;                   // 0x44
	long distance_volume;         // 0x48: from here on what the voice's place comes to, 0 for others
	long cone_volume;
	long doppler_pitch;
	long direct_volume;
	long reverb_volume;
};

// ---- settings

extern dword g_speaker_configuration;         // which speakers the console plays for, as SPEAKERS_ bits
extern dword g_forced_speaker_configuration;  // the same, forced by the title; 0xffffffff = take that of the console

#define SPEAKERS_KIND         0xffff          // one of the next three
#define SPEAKERS_STEREO       0
#define SPEAKERS_MONO         1
#define SPEAKERS_SURROUND     2
#define SPEAKERS_ENCODED      0x10000         // the digital output gets an encoded stream for all speakers, not plain stereo
#define SPEAKERS_VALID        0x3ffff         // bits that a title may force
#define SPEAKERS_NO_REAR      0x80000000      // voices in space do not use the rear speakers

// true if there are speakers behind the listener
#define HAS_REAR_SPEAKERS     ((g_speaker_configuration & SPEAKERS_KIND) == SPEAKERS_SURROUND || (g_speaker_configuration & SPEAKERS_ENCODED))

class c_buffer;

// What holds for all voices.
// @symbol ??_7c_device_settings@@6B@ 0x4170e4
// @symbol ??_Gc_device_settings@@UAEPAXI@Z 0x37ccf9
// @symbol ??0c_device_settings@@QAE@XZ 0x37cc6a
class c_device_settings : public c_object      // 0xb4 bytes
{
public:
	s_effect_map effect_map;      // 0x8
	byte headroom[MIXBIN_COUNT];  // 0x10: 0 to 7 for each mix bin; the code does not show in which unit
	s_listener listener;          // 0x30
	s_reverb reverb;              // 0x80

	c_device_settings();
	void set_effect_map(const s_effect_map *map);
};

// flags of a buffer or stream, as the title gives them; those with a name in brackets are public ones of DirectSound
#define VOICE_3D              0x10            // the voice is placed in space (DSBCAPS_CTRL3D)
#define VOICE_MIXES           0x2000          // a buffer that mixes what other voices play into it
#define VOICE_MUTE_FAR        0x20000         // silent from the maximum distance on (DSBCAPS_MUTE3DATMAXDISTANCE)
#define VOICE_TAKES_LATE      0x40000         // takes processor voices only to play, and gives them back then (DSBCAPS_LOCDEFER)
#define VOICE_PLAYS_RETURN    0x80000         // a buffer that plays what the effects return in a mix bin; voices can play into it, too
#define VOICE_PLAYS_RETURN_ONLY 0x100000      // the same, but other voices cannot play into it
#define VOICE_TAKES_FIRST_64  0x200000        // takes a processor voice that can be placed in space
#define VOICE_WANTS_RESULT    0x400000        // has an s_voice_3d_result though it is not placed in space
#define VOICE_HAS_RESULT      0x1000000       // set by the library when there is one
#define VOICE_PACKET_PER_PART 0x20000000      // a stream: each part of the list has only one packet
#define VOICE_PACKETS_AT_ONCE 0x40000000      // a stream: packets go back to the title in the interrupt, not in sound_run_events
#define VOICE_DATA_OF_TITLE   0x80000000      // the samples are memory of the title

#define VOICE_PLAYS_RETURNS   (VOICE_PLAYS_RETURN | VOICE_PLAYS_RETURN_ONLY)
#define VOICE_READS_MIXBIN    (VOICE_MIXES | VOICE_PLAYS_RETURNS)
#define VOICE_IS_OUTPUT       (VOICE_MIXES | VOICE_PLAYS_RETURN)              // other voices can play into it
#define VOICE_FIRST_64        (VOICE_3D | VOICE_TAKES_FIRST_64)

// What buffers and streams have in common.
// @symbol ??_7c_voice_settings@@6B@ 0x417130
// @symbol ??_Gc_voice_settings@@UAEPAXI@Z 0x37cdaf
// @symbol ??1c_voice_settings@@UAE@XZ 0x37c7d8
class c_voice_settings : public c_object       // 0xbc bytes
{
public:
	dword flags;                  // 0x8
	s_voice_format format;        // 0xc
	long pitch;                   // 0x18
	long volume;                  // 0x1c, the headroom is taken off already
	long headroom;                // 0x20: how far the voice always stays below its volume, in hundredths of a decibel
	dword mixbin_count;           // 0x24
	byte mixbins[MIXBINS_PER_VOICE];   // 0x28
	long volumes[MIXBIN_COUNT];   // 0x30
	c_buffer *output;             // 0xb0, the buffer that it plays into
	s_voice_space *voice_3d;      // 0xb4
	s_voice_3d_result *result_3d; // 0xb8

	virtual ~c_voice_settings();
	dword sample_size() const { return (dword)format.bits * format.channels / 8; }   // bytes, one sample of all channels
	byte processor_voices() const { return (byte)(((format.channels - 1) >> 1) + 1); }   // how many the format needs
	void set_mixbin_volumes(const s_mixbins *volumes);
	void fill_mixbins(dword mixbin);
	void set_mixbins(const s_mixbins *mixbins);
	void set_output(c_buffer *output);
	HRESULT open_voice(dword flags, const s_wave_format *format, const s_mixbins *mixbins);
	long set_format(const s_wave_format *format, long take_speakers);
};

struct s_buffer_description       // 0x18 bytes, what the title gives
{
	dword size;                   // of this structure
	dword flags;                  // VOICE_ bits
	dword bytes;                  // of the samples, 0 = sound_buffer_set_data comes later
	const s_wave_format *format;  // not used if the buffer reads a mix bin
	const s_mixbins *mixbins;     // 0 = the usual ones
	dword input_mixbin;           // which one it reads, with VOICE_PLAYS_RETURNS
};

// @symbol ??_7c_buffer_settings@@6B@ 0x41718c
// @symbol ??_Gc_buffer_settings@@UAEPAXI@Z 0x37d4a3
// @symbol ??1c_buffer_settings@@UAE@XZ 0x37cecc
class c_buffer_settings : public c_voice_settings   // 0xe0 bytes
{
public:
	void *data;                   // 0xbc
	dword size;                   // 0xc0: this one and the next four in bytes
	dword play_start;             // 0xc4
	dword play_length;            // 0xc8
	dword loop_start;             // 0xcc
	dword loop_length;            // 0xd0
	dword input_mixbin;           // 0xd4
	s_position_event *position_events;   // 0xd8
	dword position_event_count;   // 0xdc

	c_buffer_settings() {}
	virtual ~c_buffer_settings();
	HRESULT set_position_events(dword count, const s_position_event *events);
	void set_play_region(dword start, dword length);
	HRESULT set_data(void *data, dword size);
	HRESULT open(const s_buffer_description *description);
};

struct s_stream_description       // 0x18 bytes, what the title gives
{
	dword flags;                  // VOICE_ bits
	dword packet_count;           // how many packets may wait at the same time
	const s_wave_format *format;
	dword callback;
	dword callback_context;
	const s_mixbins *mixbins;
};

// @symbol ??_7c_stream_settings@@6B@ 0x41719c
// @symbol ??_Gc_stream_settings@@UAEPAXI@Z 0x37d03d
class c_stream_settings : public c_voice_settings   // 0xc8 bytes
{
public:
	dword packet_count;           // 0xbc
	dword callback;               // the title's function for finished packets, 0 = none
	dword callback_context;       // is handed to it

	c_stream_settings() {}
	virtual ~c_stream_settings() {}
	HRESULT open(const s_stream_description *description);
};
