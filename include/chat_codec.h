// The low-rate speech codec of voice chat: 8000 samples of 16 bits per second become 3200 bits per second. A frame of 160 samples (20 ms)
// is sent as 8 bytes. The encoder describes the voice instead of its samples, and the decoder makes a voice from the description:
//
//   pitch      the period of the voice in samples. At 8000 samples per second, 80 is 100 Hz. Two for a frame, but only the second one is sent
//   voicing    0 (a hiss, as in s or f) to 1 (a pure voice). Two for a frame
//   gain       loudness of the frame, a binary logarithm
//   filter     of linear prediction: 12 factors with which a sample can be estimated from the 12 samples before it. They describe the
//              resonances of mouth and throat
//   reflection coefficients  the same filter as 12 numbers between -1 and 1
//   spectrum parameters      the arc sines of these. The encoder sends codes for pairs of them.
//   half       a frame has two halves of 80 samples, each with its own pitch and voicing
//   block      80 samples, what the decoder makes at once: one for each half
//   spectrum   how strong each frequency from 0 to 4000 Hz is, at 256 places or, in the decoder, 64. Its values are called energies when
//              they are squares, else levels; those are often binary logarithms. Phases go with them
//   envelope   a smooth curve over the peaks of the spectrum: the resonances without the pitch
//   cepstrum   the logarithm of an envelope put together from cosines; its values say how much of each cosine
//   harmonics  the multiples of the voice's frequency; the decoder can split an unvoiced harmonic into several sines
//   creak      a voice in which every second pulse is weak, so that its period seems to be twice as long
//   code book  a table of values. The encoder sends the index of the entry it chooses.
//   onset      where in the frame the voice changes; the encoder moves its window away from it
//   effect     a change the encoder makes to the voice. It can change pitch or resonances, make a robot voice or make a whisper.
//              The title calls this a voice mask. The four settings run from 0 to 1. Larger values act like 1.
//              A negative value stands for no such change.
//
// chat_codec_encode and chat_codec_decode (chat_codec.c) do a frame each; begin there. The voice engine calls chat_codec_encode_16khz, which
// takes a frame with twice as many samples and leaves out every second one.
#pragma once
#include "ipps_lib.h"
#include "layout_checks.h"

typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;

#define k_chat_codec_magic 0xface
#define k_chat_codec_encoder 10
#define k_chat_codec_decoder 11
#define k_chat_codec_field_4 0x3000003   // two numbers of an encoder; what they say is not known, and nothing reads them
#define k_chat_codec_field_8 0x3010003

#define k_chat_codec_frame 160           // samples of a frame
#define k_chat_codec_block 80            // samples of half a frame, and of a block of the decoder
#define k_chat_codec_frame_bits 64
#define k_chat_codec_frame_bytes 8
#define k_frame_ends 0                   // the last bit of a frame, the highest one of its last byte: 0 says that it ends there
#define k_chat_codec_rate 8000           // samples per second
#define k_chat_codec_delay 145           // samples: the middle of the encoder's window lies this far before the newest one
#define k_chat_codec_order 12            // coefficients of the prediction filter
#define k_envelope_circle 128            // values of the transforms that make the filter from an envelope, and in the decoder an envelope from the filter
#define k_envelope_order 7               // the binary logarithm of that number
#define k_envelope_size 64               // the decoder's envelope has this many levels, and as many phases, up to 4000 Hz
#define k_chat_codec_levels (k_envelope_size + 1) // with the last one once more, as harmonics_get_levels needs it
#define k_pitch_window 291               // samples in which the pitch is searched
#define k_spectrum_order 9               // the encoder transforms 2^9 = 512 values
#define k_spectrum_circle 512            // this many places of the spectrum are 8000 Hz: the harmonics of a pitch are 512 / pitch places apart
#define k_spectrum_size 256              // and this many are used, up to 4000 Hz
#define k_max_peaks 100                  // of a spectrum, that are looked at
#define k_low_levels 97                  // values of the spectrum in which peaks_select looks, up to 1500 Hz
#define k_max_low_peaks 48               // that it can find there
#define k_peak_scale 2048.0f             // places of peaks are handed to pitch_search times this, as whole numbers
#define k_pitch_count 89                 // pitches that are tried
#define k_initial_pitch 100.0f           // samples: stands for the pitch of the last frame when there was none
#define k_pitch_minimum 8.0f             // samples: 1000 Hz
#define k_pitch_maximum 160.0f           // samples: 50 Hz
#define k_longest_window 261             // samples: the most that window_length_for_pitch gives
#define k_split_harmonics 8              // harmonics whose phases harmonics_split_phases looks at

#define k_two_pi 6.283185482f
#define k_turns_per_radian 0.159154937f        // 1 / (2 pi)
#define k_circle_per_radian 40.743663788f      // 256 / (2 pi): the tables of sines have 256 values for a circle
#define k_circle_mask 0xff                     // makes a place in these tables out of any whole number

enum
{
	k_chat_codec_error_memory = 6000,
	k_chat_codec_error_processor = 6005,    // not of family 6, or without SSE
	k_chat_codec_error_handle = 6100,       // not a codec
	k_chat_codec_error_not_encoder = 6110,
	k_chat_codec_error_not_decoder = 6115,
	k_chat_codec_error_samples = 6125,      // these are wrong members of s_chat_codec_io
	k_chat_codec_error_bits = 6130,
	k_chat_codec_error_read_bit = 6135,
	k_chat_codec_error_write_bit = 6140,
	k_chat_codec_error_read_byte = 6145,
	k_chat_codec_error_write_byte = 6150,
	k_chat_codec_error_no_frame = 6155,     // the ring does not hold a whole frame
	k_chat_codec_error_pointer = 6170,
	k_chat_codec_error_lost = 6185,         // no end of a frame was found
	k_chat_codec_error_check_sum = 6602,
	k_chat_codec_error_mask = 6650,
	k_chat_codec_error_effect = 6651
};

// Who has a block of memory, see chat_codec_allocate.
enum
{
	k_chat_memory_shared = 0x24,            // work space of the transforms, input
	k_chat_memory_overlap = 0x8002,
	k_chat_memory_output = 0x8003,
	k_chat_memory_last_frame = 0x8004,
	k_chat_memory_decoder = 0x8005,
	k_chat_memory_creak = 0x8006,
	k_chat_memory_creak_cepstrum = 0x8007,
	k_chat_memory_encoder = 0x8008,
	k_chat_memory_effect = 0x8009,
	k_chat_memory_onset = 0x800a,
	k_chat_memory_concealment = 0x800b,
	k_chat_memory_noise = 0x800c,
	k_chat_memory_phases = 0x800d,
	k_chat_memory_pitch = 0x800e,
	k_chat_memory_codec = 0x8010,
	k_chat_memory_packet = 0x8011,
	k_chat_memory_functions = 0x8012
};

typedef struct s_chat_codec_io         // 0x18 bytes: one call of the encoder or decoder
{
	void *samples;                     // 0x0   read by the encoder, written by the decoder
	dword sample_count;                // 0x4   the decoder writes the lower half only, so the caller clears it before
	byte *bits;                        // 0x8   the encoded frames, a ring; empty if the decoder reads where the data ends, so one byte stays free
	word size;                         // 0xc   of `bits`, bytes
	word read_byte;                    // 0xe   where the decoder reads
	byte read_bit;                     // 0x10  0 to 7 from the low bit
	byte pad_11;
	word write_byte;                   // 0x12  where the encoder writes, and where the data for the decoder ends
	byte write_bit;                    // 0x14  0 to 7 from the low bit
	byte pad_15[3];
} s_chat_codec_io;
CHECK_SIZE(s_chat_codec_io, 0x18);

// Leaves the function with an error if a member of an s_chat_codec_io is wrong.
#define CHECK_IO(io) \
	if ((io) == 0) \
		return k_chat_codec_error_pointer; \
	if ((io)->bits == 0) \
		return k_chat_codec_error_bits; \
	if ((io)->samples == 0) \
		return k_chat_codec_error_samples; \
	if ((io)->read_byte >= (io)->size) \
		return k_chat_codec_error_read_byte; \
	if ((io)->write_byte >= (io)->size) \
		return k_chat_codec_error_write_byte; \
	if ((io)->read_bit > 7) \
		return k_chat_codec_error_read_bit; \
	if ((io)->write_bit > 7) \
		return k_chat_codec_error_write_bit;

typedef struct s_chat_codec_info       // 0x4c bytes: what the codec is, see chat_codec_get_info. Nothing here asks for it
{
	word field_0;                      // 4; what this constant and those below without a name say is not known
	char version[34];                  // 0x2
	dword field_24, field_28;          // k_chat_codec_field_4 and k_chat_codec_field_8
	word samples_per_second;           // 0x2c
	word bits_per_sample;              // 0x2e
	word samples_per_frame;            // 0x30
	word field_32, field_34;           // 0x32  1 and 1
	word pad_36;
	dword bits_per_second;             // 0x38
	dword bits_per_frame;              // 0x3c
	dword field_40, field_44;          // 0x40  64 and 64, as bits_per_frame
	word delay_frames;                 // 0x48  the delay of 145 samples in whole frames, rounded up: 1
	word delay_rest;                   // 0x4a  what these are longer than the delay: 15 samples
} s_chat_codec_info;
CHECK_SIZE(s_chat_codec_info, 0x4c);

typedef struct s_voice_effect          // 0x54 bytes: a voice effect as the encoder uses it
{
	word kind;                         // 0x0   0x1811; this and `version` are constants, which nothing compares
	word pad_2;
	dword check_sum;                   // 0x4   the sum of `kind` and the two numbers of `version`
	word version[2];                   // 0x8   0x100, 3
	float pitch_factor;                // 0xc   0.5 to 3.5: the voice's frequency is multiplied by it
	float unset_0, unset_1, unset_2, unset_3, unset_4, unset_5, unset_6;    // 0x10  copied with the effect. No setting changes these values
	dword unknown_2c[3];               // nothing uses them, and the caller's form does not have them
	float envelope_scale;              // 0x38  0.65 to 1.5: the envelope is read at the frequency times this, so above 1 the resonances
	                                   //       move down
	float gain_change;                 // 0x3c  what that does to the gain, as a factor of its logarithm
	word is_scaled;                    // 0x40  the mask sets pitch_factor, envelope_scale, or both; the other one is 1 then
	word is_robot;                     // 0x42  a robot uses its own frequency instead of pitch_factor unless whispering
	word is_whisper;                   // 0x44  multiplies voicing by whisper_voicing and leaves pitch alone, even for a robot
	word pad_46;
	float robot_frequency;             // 0x48  Hz, 50 to 500
	float robot_factor;                // 0x4c  how much of the real frequency is added to it: 0
	float whisper_voicing;             // 0x50  0 to 1, how much voicing is left
} s_voice_effect;
CHECK_SIZE(s_voice_effect, 0x54);

typedef struct s_voice_effect_block    // 0x48 bytes: the same as the caller keeps it
{
	word kind;                         // 0x0   this, check_sum and `version` as in s_voice_effect
	word pad_2;
	dword check_sum;                   // 0x4
	word version[2];                   // 0x8
	float pitch_factor;                // 0xc
	float unset_0;                     // 0x10  copied with unset_1 through unset_6. No setting changes these values
	float envelope_scale;              // 0x14
	float gain_change;                 // 0x18
	float unset_1, unset_2, unset_3, unset_4, unset_5, unset_6;    // 0x1c
	word is_scaled;                    // 0x34
	word is_robot;                     // 0x36
	word is_whisper;                   // 0x38
	word pad_3a;
	float robot_frequency;             // 0x3c
	float robot_factor;                // 0x40
	float whisper_voicing;             // 0x44
} s_voice_effect_block;
CHECK_SIZE(s_voice_effect_block, 0x48);

typedef struct s_voice_mask            // 0x10 bytes: each 0 to 1, or negative: no such change
{
	float spectrum;                    // 0x0   where the resonances of the voice lie: 0 high, as with a small head, 1 low, as with a large one
	float pitch;                       // 0x4   0 low, 1 high
	float whisper;                     // 0x8   how much voicing is left
	float robot;                       // 0xc   the one pitch that a robot always speaks with, 0 low, 1 high
} s_voice_mask;
CHECK_SIZE(s_voice_mask, 0x10);

#define k_frame_code_count 17
typedef struct s_frame_codes           // 0x44 bytes: the 17 numbers that are packed for a frame
{
	int gain;                          // 0x0   index in g_gains, 0 to 63
	int voicing;                       // 0x4   low three bits code the second half. Bit 3 gives the first half this value instead of the old one
	int pitch;                         // 0x8   second half only, 0 to 255 from longest period to shortest
	int spectrum[13];                  // 0xc   two for each of the first four pairs, then one and a 0 for each of the last two; the 13th is 0
	int check;                         // 0x40  0: the last bit of a frame, by which ring_find_frame_end knows its end
} s_frame_codes;
CHECK_SIZE(s_frame_codes, 0x44);

typedef struct s_half_frame            // 0x28 bytes
{
	float pitch;                       // 0x0   period in samples at 8000 Hz
	float voicing[9];                  // 0x4   only the first value is used
} s_half_frame;
CHECK_SIZE(s_half_frame, 0x28);

typedef struct s_frame_parameters      // 0xb4 bytes: how a frame sounds
{
	s_half_frame first;                // 0x0
	s_half_frame second;               // 0x28
	float gain;                        // 0x50
	float spectrum[k_chat_codec_order]; // 0x54  arc sines of the reflection coefficients
	float exact_spectrum[k_chat_codec_order]; // 0x84  `spectrum` before it was quantized; nothing reads it
} s_frame_parameters;
CHECK_SIZE(s_frame_parameters, 0xb4);

typedef struct s_complex
{
	float re, im;
} s_complex;
CHECK_SIZE(s_complex, 0x8);

typedef struct s_sample_ring           // 0xc bytes
{
	int size;                          // 0x0   samples
	int position;                      // 0x4   next sample to write
	float *samples;                    // 0x8
} s_sample_ring;
CHECK_SIZE(s_sample_ring, 0xc);

typedef struct s_high_pass             // 0xc bytes
{
	float input;                       // 0x0   last sample
	float output;                      // 0x4   last filtered sample
	float factor;                      // 0x8   share of that sample added to the next input difference
} s_high_pass;
CHECK_SIZE(s_high_pass, 0xc);

typedef struct s_pitch_finder          // 8 bytes
{
	float pitch;                       // 0x0   of the last frame in samples
	float score;                       // 0x4   how well it explained that frame, see pitch_rate
} s_pitch_finder;
CHECK_SIZE(s_pitch_finder, 0x8);

typedef struct s_creak_detector        // 0xc bytes
{
	float pitch;                       // 0x0   smoothed period of the last frame in samples, or k_no_pitch
	float steadiness;                  // 0x4   after a pitch jump, the voicing or 0. Add one for a steady pitch and one for matching halves
	float *cepstrum;                   // 0x8   13 values: the gain and the shape of the spectrum, see filter_to_cepstrum
} s_creak_detector;
CHECK_SIZE(s_creak_detector, 0xc);

typedef struct s_onset_finder          // 0x30 bytes
{
	float energy[4];                   // 0x0   smoothed, of the last four pairs of samples
	float correlation[4];              // 0x10  the same for the product of both samples
	float energy_sum;                  // 0x20  of the four
	float correlation_sum;             // 0x24
	int index;                         // 0x28  newest of the four
	int best;                          // 0x2c  even index from 0 to 158 of the strongest qualifying change in the frame, or 0 if none qualifies
} s_onset_finder;
CHECK_SIZE(s_onset_finder, 0x30);

typedef struct s_encoder_state         // 0x54 bytes
{
	s_sample_ring *input;              // 0x0
	s_high_pass *preprocess;           // 0x4
	float voicing_state;               // 0x8   what voicing_find found in the last frame
	int unknown_c;                     // nothing uses it
	s_pitch_finder *pitch_state;       // 0x10
	s_creak_detector *creak;           // 0x14
	s_onset_finder *onset;             // 0x18
	float last_peak;                   // 0x1c  how much the last frame resembled itself one period later
	int encode_mask;                   // 0x20  1, and nothing changes it; no frame is encoded unless this and frame_flags have a bit in common
	int last_frame_flags;              // 0x24  frame_flags at the last frame; nothing reads it
	int frame_flags;                   // 0x28  1, and nothing changes it
	float energy;                      // 0x2c  of the last frame; nothing reads it
	float last_voicing;                // 0x30  of the last frame
	float last_pitch;                  // 0x34   period of the previous frame in samples before quantization
	float sent_voicing;                // 0x38  second half of the last frame, as decoded
	float sent_pitch;                  // 0x3c   period in samples after quantization
	dword codec_field_18;              // 0x40  s_chat_codec::field_18; nothing reads it
	int uses_effect;                   // 0x44   the caller supplied an effect, even if all changes are off
	s_voice_effect *effect;            // 0x48
	int unknown_4c[2];                 // nothing uses them
} s_encoder_state;
CHECK_SIZE(s_encoder_state, 0x54);

typedef struct s_concealment           // 0x14 bytes: see conceal_frame
{
	int is_good;                       // 0x0   0: the current frame is missing
	int was_good;                      // 0x4   the same for the frame before
	float gain;                        // 0x8   loudness of the pauses
	float *spectrum;                   // 0xc   how the pauses sound, 12 values
	int countdown;                     // 0x10  set to 1 on return from a missing frame, then decremented before it scales the gain
} s_concealment;
CHECK_SIZE(s_concealment, 0x14);

typedef struct s_harmonic_phases       // 0x14 bytes
{
	float phase;                       // 0x0   of the fundamental, end of the last block
	float offset;                      // 0x4   what all harmonics have in common
	float offset_change;               // 0x8   these two: from the phases of a frame to those that go on without a jump
	float phase_change;                // 0xc
	float spacing;                     // 0x10  distance of the harmonics, in steps of a spectrum with 512 values
} s_harmonic_phases;
CHECK_SIZE(s_harmonic_phases, 0x14);

typedef struct s_decoder_state         // 0x94 bytes
{
	s_concealment *concealment;        // 0x0
	byte *packet;                      // 0x4   9 bytes: the frame that is decoded, and a 0 that code_bits_copy writes after it
	s_harmonic_phases *phases;         // 0x8
	float *overlap;                    // 0xc   80 samples that fade out in the next block
	float *output;                     // 0x10  160 samples: the blocks that are made
	int held;                          // 0x14  samples in `output` that wait for the next call: none, as all frames have the same length
	int seed;                          // 0x18  for the random phases
	float *last_levels;                // 0x1c  65 values
	float *last_phases;                // 0x20  65 values
	float last_first_pitch;            // 0x24   pitch of the first half of the previous frame. Nothing reads it
	s_half_frame last_half;            // 0x28  the second half of the last frame
	dword codec_field_18;              // 0x50  s_chat_codec::field_18; nothing reads it
	int unknown_54;                    // nothing uses it
	float next_time_scale;             // 0x58  always 1; another value would make the voice slower or faster
	float time_scale;                  // 0x5c
	int needs_frame;                   // 0x60  the parameters are used up
	float position;                    // 0x64  in the frame, samples: the end of the block that is made next, at first 80
	int unknown_68;                    // nothing uses it
	int restart_requested;             // 0x6c  the phases start over with the next frame; never set
	int last_restart_requested;        // 0x70  its value for this frame; nothing reads it
	int next_frame_marked;             // 0x74  a mark that nothing sets, see decoder_begin_frame
	int marked_frames;                 // 0x78  how many frames in a row had the mark
	int restarts_phases;               // 0x7c  the phases start over with the next block; never set, and without effect, see harmonics_synthesize
	int gives_parameters;              // 0x80  return 25 floats with the samples, the gain followed by 12 filter and 12 reflection coefficients
	int last_block_counts[2];          // 0x84  blocks made with each half of the last frame,
	int block_counts[2];               // 0x8c  and of this one; decoder_keep_frame moves them up, and nothing else reads them
} s_decoder_state;
CHECK_SIZE(s_decoder_state, 0x94);

struct s_codec_setup                   // what the caller may attach to a codec
{
	byte unknown_00[0x44];             // nothing here reads it
	int *steps;                        // 0x44  where a frame may end: steps in bytes, tried one after the other, 0 at the end
};

struct s_chat_codec;
typedef struct s_chat_codec_functions  // 0x1c bytes: the entries of the codec
{
	int (*get_info)(s_chat_codec_info *);
	int (*encode)(struct s_chat_codec *, s_chat_codec_io *, const s_voice_effect_block *);
	int (*decode)(struct s_chat_codec *, s_chat_codec_io *, float *);
	int (*init_encode)(struct s_chat_codec **, dword);
	int (*init_decode)(struct s_chat_codec **, dword);
	int (*free_encode)(struct s_chat_codec **);
	int (*free_decode)(struct s_chat_codec **);
} s_chat_codec_functions;
CHECK_SIZE(s_chat_codec_functions, 0x1c);

typedef struct s_chat_codec            // 0x2c bytes
{
	dword magic;                       // 0x0   k_chat_codec_magic
	dword field_4, field_8;            // 0x4   k_chat_codec_field_4 and _8 in an encoder, 0 in a decoder; nothing reads them
	byte type;                         // 0xc   k_chat_codec_encoder or k_chat_codec_decoder
	union
	{
		s_encoder_state *encoder;
		s_decoder_state *decoder;
	} state;                           // 0x10
	int unknown_14;                    // nothing uses it
	dword field_18;                    // handed on to the state, where nothing reads it; nothing sets it, so it is 0
	s_chat_codec_io *io;               // 0x1c  of the last call of the decoder
	int unknown_20;                    // nothing uses it
	s_chat_codec_functions *functions; // 0x24   filled by chat_codec_list_functions. No caller here uses the table
	struct s_codec_setup *setup;       // 0x28  null here, so chat_codec_seek uses g_frame_steps
} s_chat_codec;
CHECK_SIZE(s_chat_codec, 0x2c);

typedef struct s_bit_ring              // 0x18 bytes: a place in a ring of bits
{
	byte *data;                        // 0x0
	word size;                         // 0x4   bytes
	word *read_byte;                   // 0x8   next byte to read
	byte *read_bit;                    // 0xc   bit 0 to 7, low bit first
	word *write_byte;                  // 0x10  next byte to write
	byte *write_bit;                   // 0x14   bit 0 to 7, low bit first
} s_bit_ring;
CHECK_SIZE(s_bit_ring, 0x18);

typedef struct s_pair_code_book        // 0x20 bytes: for two values of the spectrum at once, see pair_quantize
{
	int count;                         // 0x0   first stage
	const float *pairs;                // 0x4
	const float *rotations;            // 0x8   a complex number for each pair: its angle turns the second stage, its size scales it
	int count_2;                       // 0xc   second stage
	const float *pairs_2;              // 0x10
	const float *special_pairs_2;      // 0x14  second stage for some pairs of the first
	int special_count;                 // 0x18  how many these are
	const int *specials;               // 0x1c  their numbers
} s_pair_code_book;
CHECK_SIZE(s_pair_code_book, 0x20);

typedef struct s_small_code_book       // 8 bytes: with one stage
{
	int count;                         // 0x0
	const float *values;               // 0x4
} s_small_code_book;
CHECK_SIZE(s_small_code_book, 0x8);

// Rounds to the nearest integer: ROUND from one variable to another, round_to_int as a part of an expression.
#define ROUND(to, from) \
	__asm fld from \
	__asm fistp to

static __inline int round_to_int(float value)
{
	int result;

	__asm fld value
	__asm fistp result
	return result;
}

// Places between two values of a spectrum are often counted in fixed-point numbers with 15 bits after the point.
#define TO_FIXED(place) round_to_int((place) * 32768.0f)
#define ROUND_FIXED(fixed) (((fixed) + 0x4000) >> 15)

// entries: chat_codec.c
int chat_codec_get_info(s_chat_codec_info *info);
int chat_codec_encode(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect);
int chat_codec_encode_16khz(s_chat_codec *codec, s_chat_codec_io *io, const s_voice_effect_block *effect);
int chat_codec_decode(s_chat_codec *codec, s_chat_codec_io *io, float *parameters);
int chat_encoder_delete(s_chat_codec **codec);
int chat_decoder_delete(s_chat_codec **codec);
int chat_encoder_create(s_chat_codec **codec, dword mode);
int chat_decoder_create(s_chat_codec **codec, dword want_parameters);
short chat_codec_list_functions(s_chat_codec_functions **functions);

// changing a voice: chat_effect_settings.c
word voice_effect_from_mask(s_voice_effect_block *effect, const s_voice_mask *mask);
word voice_effect_set(const s_voice_mask *mask, s_voice_effect *effect);
word voice_effect_copy(s_voice_effect *to, const s_voice_effect *from);
word voice_effect_export(const s_voice_effect *from, s_voice_effect_block *to);
word voice_effect_import(const s_voice_effect_block *from, s_voice_effect *to);

// the numbers of a frame and the bits they are sent as: chat_codes.c, chat_bits.c; a number for each value: chat_value_codes.c,
// chat_spectrum_codes.c, chat_pair_codes.c, chat_tables.c
void frame_codes_pack(s_frame_codes *codes, byte *data, word *position, byte *bit, int size, int check);
void frame_codes_unpack(s_frame_codes *codes, byte *data, word *position, byte *bit, word size, word *check);
void frame_quantize(s_frame_codes *codes, s_encoder_state *encoder, s_frame_parameters *params);
void frame_dequantize(s_frame_codes *codes, s_decoder_state *decoder, s_frame_parameters *params);
int frame_gain_quantize(float gain);
float frame_gain_dequantize(int index);
void code_bits_write(s_bit_ring *buffer, int value, int count);
void code_bits_read(s_bit_ring *buffer, byte *value, int count);
void spectrum_quantize(float *spectrum, int *codes, int count, float voicing);
void spectrum_dequantize(int *codes, float *spectrum, int count, float voicing);
int pitch_quantize(float pitch);
float pitch_dequantize(int code);
float pitch_of_first_half(float previous_pitch, float pitch, float previous_voicing, float voicing);
int voicing_quantize(float previous, float first, float second);
void voicing_dequantize(int code, float previous, float *first, float *second);
int table_find_nearest(float value, const float *table, int count);
float table_get(const float *table, int count, int index);
int pair_find_nearest(const float *values, const float *table, int count);
void pair_get(dword code, const float *table, dword count, float *values);
void pair_dequantize(int *codes, float *values, int count, const float *table, const float *rotations, int count_2,
	const float *table_2, const float *special_table_2, int special_count, const int *special);
void pair_quantize(int *codes, float *values, int kept, int count, const float *table, const float *rotations, int count_2,
	const float *table_2, const float *special_table_2, int special_count, const int *special);

// encoder and decoder: chat_encoder.c, chat_decoder.c, chat_concealment.c
short encoder_state_create(s_encoder_state **out, dword codec_field_18, dword mode);
short encoder_state_free(s_encoder_state **state);
short encoder_analyze_frame(const void *input, s_encoder_state *encoder, s_frame_parameters *params, int halve);
void conceal_frame(s_concealment *concealment, s_frame_parameters *frame);
word concealment_create(s_concealment **out);
word concealment_free(s_concealment **concealment);
int concealment_is_frame_good(s_concealment *concealment);
void concealment_note_frame(s_concealment *concealment, int needs_frame);
word decoder_state_create(s_decoder_state **out, int codec_field_18, int want_parameters);
word decoder_state_free(s_decoder_state **out);
void decoder_synthesize_frame(s_decoder_state *decoder, s_frame_parameters *params, short *out, dword *written, float *reflections,
	float *filter);
void code_bits_copy(byte *data, word *position, byte *bit, int size, dword count, byte *out);
dword chat_codec_seek(s_chat_codec *codec, s_chat_codec_io *io, word count, word *position, byte *bit);
byte decoder_needs_frame(s_decoder_state *decoder);
float decoder_get_last_voicing(s_decoder_state *decoder);
float decoder_get_last_pitch(s_decoder_state *decoder);
word ring_find_frame_end(byte *data, int read, int write, int size, int count, int *steps);

// memory: chat_memory.c
void *chat_codec_allocate(dword size, dword tag);
void chat_codec_free(void *pointer, dword tag);

// transforms and vectors: chat_fft.c, chat_window.c, chat_math.c, chat_processor.c; vector_compress is in chat_voicing.c
void fft_forward(float *data, int order);
void fft_inverse(float *data, int order, int division);
int fft_create_tables(void);
void fft_free_tables(void);
float vector_dot_product(const float *a, const float *b, int count);
int processor_check(void);
void fft_centered(const float *in, int count, float *out, int order);
void window_symmetric(const float *in, const float *window, float *out, int count);
void pairs_split(const float *in, float *first, float *second, int count);
void window_cosine(float *samples, int count, float a, float b);
void window_hamming(float *samples, int count);
void vector_scale(const float *in, int count, float factor, float *out);
int window_length_for_pitch(float pitch);
void spectrum_energies(const float *real, const float *imaginary, int count, float *out);
void spectrum_energies_of_pairs(const float *in, int count, float *out);
void vector_compress(const float *in, int count, float scale, float *out);
float log2_fast(float value);
float exp2_fast(float value);
float root4_fast(float value);

// input: chat_input.c, chat_onset.c, chat_creak.c
void input_high_pass(const short *input, float *output, int count, s_high_pass *state, int halve);
short input_high_pass_create(s_high_pass **state, float factor);
void input_high_pass_free(s_high_pass **state);
int sample_ring_create(int size, s_sample_ring **out);
void sample_ring_free(s_sample_ring **buffer);
void sample_ring_put(s_sample_ring *buffer, int offset, int count, const float *samples);
void sample_ring_get(s_sample_ring *buffer, int offset, int count, float *samples);
int onset_find(s_onset_finder *state, s_sample_ring *buffer, int offset, int count, float *samples);
short onset_finder_create(s_onset_finder **out);
short onset_finder_free(s_onset_finder **state);
void creak_note_frame(s_frame_parameters *params, s_creak_detector *state);
short creak_detector_create(s_creak_detector **out);
short creak_detector_free(s_creak_detector **out);
int creak_detect(s_frame_parameters *params, s_creak_detector *state, const float *coefficients, int order);

// pitch: chat_pitch.c, chat_pitch_list.c, chat_pitch_refine.c; for the voicing_ functions chat_voicing.c, for peaks_select
// chat_peaks.c, for spectrum_compress chat_math.c
void pitch_get_table(const float **table, int *count);
short pitch_finder_create(s_pitch_finder **state);
short pitch_finder_free(s_pitch_finder **state);
float pitch_find(const float *spectrum, s_pitch_finder *state);
float voicing_of_pitch(float pitch, const s_complex *spectrum, int band);
int voicing_get_band(int count, float pitch);
int pitch_list_candidates(const float *levels, int count, const int *peaks, int peak_count, float *pitches, float *pitch_scores,
	float last_pitch, float last_score, int *chosen);
float spectrum_compress(float value);
void peaks_select(const float *energies, int count, int *peaks, int *peak_count, float largest);
float pitch_rate(float pitch, const int *peaks, int peak_count, const float *levels, int count, float scale);
void pitch_rate_all(float *scores, const int *peaks, int peak_count, const float *levels, int count, float scale);
float pitch_between(float previous_pitch, float pitch, float previous_voicing, float voicing);
float pitch_refine_in_time(const float *samples, int count, float pitch, float *peak, float share);
short pitch_refine_in_spectrum(float pitch, const float *heights, const float *frequencies, int count, float *sum, float *refined,
	float *explained);
void peaks_add_differences(const float *heights, const float *frequencies, int count, float limit, float *out_heights,
	float *out_frequencies, int *out_count);
void pitch_search(float step, float low, float high, float *best, int count, const float *heights, float total, const int *frequencies,
	float *pitch);

// voicing: chat_voicing.c
float voicing_correct(float peak, float voicing, float previous_voicing, float pitch, float previous_pitch);
void voicing_find(float *state, float *envelope, float *pitch, float *voicing, float *heights, float *frequencies, int count);
void encoder_find_first_half(s_encoder_state *encoder, s_frame_parameters *params, int offset, int unused_frame_flags, float peak, int creak);

// envelope and filter: chat_envelope.c, chat_filter.c; peaks: chat_peaks.c, and chat_math.c for parabola_find_peak
void envelope_to_filter(float *envelope, int order, float *gain, float *coefficients, float *reflections);
void envelope_interpolate(float spacing, float *envelope, int count);
void envelope_from_peaks(const float *in, const float *heights, const float *frequencies, int count, float *out, float spacing);
void spectrum_find_peaks(const float *real, const float *imaginary, float *envelope, float *heights, float *frequencies, int *count);
float parabola_find_peak(float before, float middle, float after, float *height);
void spectrum_warp(const float *in, float *out);
float frequency_warp(float frequency);
void peaks_pick(const float *values, int from, int to, int limit, int *peaks, int *count);
void spectrum_to_envelope(const float *parameters, float gain, float *levels, float *phases, float *reflections, float *filter);
void envelope_sharpen(float *levels, float gain, const float *reflections);
void cepstrum_to_envelope(const float *cepstrum, int count, int order, float *spectrum);
void filter_to_cepstrum(float gain, const float *filter, int order, float *cepstrum, int count);
void reflections_to_angles(int count, const float *in, float *out);
void reflections_from_angles(int count, const float *in, float *out);
void filter_from_correlation(const float *correlation, int order, float *coefficients, float *reflections, float *error);
void filter_from_reflections(const float *reflections, float *filter, int order);
void filter_widen(const float *in, float *out, int order, float factor);

// synthesis: chat_harmonics.c, chat_phases.c, chat_cycle.c, chat_output.c, chat_random.c
short harmonic_phases_create(s_harmonic_phases **out);
void harmonic_phases_free(s_harmonic_phases **state);
void harmonics_make_phases(s_harmonic_phases *state, float *phases, float spacing, const float *levels, const float *offsets,
	int count, float *phase_out, float *offset_out, int keep_phase, int steps, int restart);
void output_give_held(const float *in, int count, short *out);
void output_give_new(float *buffer, int *held, int count, short *out, short *written);
void decoder_synthesize_halves(s_decoder_state *decoder, s_frame_parameters *params, float *output, float *levels, float *phases,
	int *count);
void harmonics_synthesize(s_harmonic_phases *state, int keep_phase, float *output, float *work, float *overlap, float pitch, float voicing,
	float *spectrum_levels, float *old_levels, float *spectrum_phases, float *old_phases, float position, int restart, int *seed);
void harmonics_overlap_add(float *amplitudes, float spacing, float *phases, int count, int length, float *output, float *overlap);
void phases_randomize(float *phases, int total, int voiced, int *seed);
void harmonics_get_levels(float factor, float spacing, float *levels, float *phases, int count, int voiced, float *spectrum_levels,
	const float *old_levels, float *spectrum_phases, const float *old_phases, float position);
void harmonics_split(float *amplitudes, float *phases, int count, int total, int parts, int voiced);
void phases_disperse(float pitch, float *phases, int regenerated, int count);
void phases_add_excitation(float fundamental_phase, float common_offset, float *residual_phases, float *phases, int count, int regenerated);
float unvoiced_get_level(float pitch, float spacing);
void overlap_add(const float *a, const float *b, int count, int size, float *out);
float cycle_resample(float *out, int count, float *cycle, int order, float step, float start);
void cycle_from_harmonics(const float *amplitudes, const int *phases, int count, float *out, int order, const float *corrections,
	const float *sines, const float *cosines);
int random_next(int *seed);

// tables
extern const float g_gains[64];                       // for the gain of a frame
extern const float g_voicings[8];
extern const float g_pitches[k_pitch_count];          // samples, from short to long
extern const short g_frame_code_bits[k_frame_code_count]; // how many bits each number of s_frame_codes has
extern int g_frame_steps[];                           // the usual s_codec_setup::steps
extern const float *const g_sine_table;               // 256 values for a circle
extern const float *const g_cosine_table;
extern const float g_cepstrum_scale[];                // 1 / (2 n ln 2)
