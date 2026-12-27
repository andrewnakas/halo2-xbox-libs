// Speech codec "wmav" (encoder, decoder, rate control): formats, tables and states shared by its C sources.
//
// The words. A packet holds some superframes, a superframe one or three frames, a frame (160 samples at 8000 Hz) one
// to eight parts; speech_format.c finds the row of a format in the tables. A superframe is speech or music. Everything that belongs to music
// goes through tables of functions which are empty in this build, so only speech works.
// Speech is coded as an excitation that goes through a filter with poles. The filter comes from linear prediction and travels as line
// spectral frequencies (lsf), one set for each frame, or one joint code for a superframe; between frames it is interpolated. The excitation
// of a part is the sum of two vectors, each with a gain: the old excitation a pitch lag ago (the adaptive code, "pitch part"), and
// a new one from a code book (CODE_...): noise, or a few pulses.
// A frame's mode says how its bits are spent: parts, pitch coding, code book, pulses. The encoder first gives each part and frame a class
// (CLASS_...), then the rate control decides how many bits the frame may have, then the search codes it in some modes that fit and
// keeps the best result. An epoch is the place of a pitch pulse; in the mode with windows the new pulses stand close to the epochs only.
// The encoder needs samples behind the packet that it codes, the lookahead. The post filter works on the decoded speech and hides noise.
// Begin with speech_encoder_create and speech_encoder_encode, or with speech_decoder_create and speech_decoder_decode.
#pragma once
#include "layout_checks.h"
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef __int64 int64;
typedef long HRESULT;

// results
#define k_wmav_ok 0
#define k_wmav_nothing_left 4                             // no failure: the packet, or the whole stream, is used up
#define k_wmav_fail ((HRESULT)0x80004005)
#define k_wmav_bad_argument ((HRESULT)0x80070057)
#define k_wmav_no_memory ((HRESULT)0x8007000e)
#define k_wmav_bad_format ((HRESULT)0x80040000)
#define k_wmav_lost ((HRESULT)0x80040002)                 // the bits make no sense: the decoder starts anew
#define k_wmav_need_data ((HRESULT)0x80040004)            // the packet is used up, give the next one
#define k_wmav_unexpected ((HRESULT)0x80010004)           // a case that the encoder is not made for

#define k_wmav_tag 10                                     // s_wmav_format::tag
#define k_wmav_speech_only 1                              // s_wmav_format::mode; 0, 2 and 4 are for speech and music
#define k_wmav_most_superframes 0x640                     // that the encoder's buffer holds
#define k_wmav_superframe_bytes 0x1388                    // most bytes of a superframe of speech

// s_wmav_format::flags. Numbers between them: post filter's shape at bit 2, output's high-pass filter at bit 7 (4 bits each), kind of the
// prediction and of the mean of the line spectral frequencies at bits 13 and 14, packets of the buffer at bit 15 (4 bits)
#define k_wmav_flag_post_filter 1
#define k_wmav_flag_by_part 2                             // the post filter changes from part to part, else in the steps below
#define k_wmav_flag_tilt 0x40                             // the post filter takes the tilt out
#define k_wmav_flag_music 0x800
#define k_wmav_flag_order_16 0x1000                       // linear prediction of order 16, else 10
#define k_wmav_flag_field_30 0x80000                      // s_wmav_format::field_30 is valid
#define k_wmav_flag_20 0x100000                           // for the music decoder
#define k_wmav_flag_step_20 0x200000                      // samples in which the post filter changes
#define k_wmav_flag_step_40 0x400000
#define k_wmav_flag_step_80 0x800000

// s_wmav_superframe::type
#define k_superframe_music 0
#define k_superframe_speech 1

// class of a part or frame
#define k_class_silence 0
#define k_class_unvoiced 1
#define k_class_voiced 2
#define k_class_transition 3

// s_wmav_speech_mode::pitch_coding
#define k_pitch_none 0
#define k_pitch_frame 1                                   // one pitch at the end of the frame, a line from the last one to it
#define k_pitch_part 2                                    // each part has a lag of its own

// s_wmav_speech_mode::code_book: the new part of the excitation
#define k_code_silence 0                                  // noise, its place comes from the seed
#define k_code_noise 1                                    // noise, its place is coded
#define k_code_windows 2                                  // pulses in windows around the epochs, repeated at the pitch
#define k_code_unfinished 3                               // the encoder has branches for it, no mode uses it
#define k_code_pulses_80 4                                // pulses on five tracks, a part has 80 samples
#define k_code_pulses_40 5
#define k_code_pulses_20 6

#define k_no_epoch (-255)                                 // 0xff01 in a word

// s_wmav_encoder::state
#define k_encoder_running 1
#define k_encoder_flushing 2
#define k_encoder_new 3                                   // no packet was coded yet

// s_wmav_decoder::state
#define k_decoder_new_packet 1
#define k_decoder_finished 2
#define k_decoder_new 3                                   // no packet was read yet
#define k_decoder_needs_data 5
#define k_decoder_decoded 7
#define k_decoder_music_begins 8

// s_wmav_decoder::next_step
#define k_step_kind 0                                     // the bit for speech or music
#define k_step_speech 1
#define k_step_music 2                                    // the bit for the last superframe before speech
#define k_step_last_music 3                               // its length
#define k_step_music_data 4

typedef struct s_wmav_format    // 0x40 bytes: what a stream is made of, filled in by speech_encoder_init_format
{
	dword samples_per_second;   // 0x0
	dword bytes_per_second;     // 0x4
	word channels;              // 0x8
	word packet_size;           // 0xa  bytes
	word tag;                   // 0xc  k_wmav_tag
	word sample_bytes;          // 0xe  bytes of a sample, always 2
	word frame_samples;         // 0x10  samples of a frame, 160 at 8000 Hz
	word superframe_frames;     // 0x12  frames of a superframe
	word packet_superframes;    // 0x14  superframes of a packet
	word frame_parts;           // 0x16  parts of a frame for which the encoder analyses the pitch
	word buffer_packets;        // 0x18  packets that the decoder's buffer holds; the encoder may save bits over that many
	word unknown_1a;
	dword lookahead_samples;    // 0x1c  samples the encoder must see behind a packet before it codes the packet
	word lookahead_packets;     // 0x20  the same as buffer_packets
	word unknown_22;
	dword field_24;             // 0x24  always 0
	int mode;                   // 0x28  k_wmav_speech_only, or a mode with music
	dword decoder_buffer_bits;  // 0x2c
	word field_30;              // 0x30  only for the music decoder; valid with k_wmav_flag_field_30
	word unknown_32;
	dword flags;                // 0x34  WMAV_FLAG_...
	dword mode_tree[2];         // 0x38  how the code of a frame's mode is read: 17 counts of three bits
} s_wmav_format;
CHECK_SIZE(s_wmav_format, 0x40);

typedef struct s_wmav_layout    // how a superframe is divided
{
	word frame_samples;     // samples of a frame
	word superframe_frames; // frames of a superframe
	word packet_superframes;
	word frame_parts;
	dword pitch_window;     // samples that are compared to find the pitch
	word pitch_decimation;  // the pitch is first searched in every n-th sample
} s_wmav_layout;
CHECK_SIZE(s_wmav_layout, 0x10);

typedef struct s_wmav_analysis  // 0x10 bytes: linear prediction
{
	word order;                 // 0x0
	dword window_size;          // 0x4
	float lag_window_bandwidth; // 0x8  Hz by which the autocorrelation's window widens the peaks of the spectrum
	word mean_kind;             // 0xc  row of g_lsf_means
	word prediction_kind;       // 0xe  which table predicts the line spectral frequencies
} s_wmav_analysis;
CHECK_SIZE(s_wmav_analysis, 0x10);

typedef struct s_wmav_rate      // 0x20 bytes: one bit rate
{
	dword bits_per_second;              // 0x0
	word packet_size;                   // 0x4  bytes
	word most_buffer_packets;           // 0x6
	dword field_8;                      // 0x8
	word superframe_count_width;        // 0xc  bits of the count of superframes in a packet's head
	int left_bits_width;                // 0x10  bits of the count of bits that belong to the packet before
	word most_lookahead_packets;        // 0x14
	const s_wmav_layout *layout;        // 0x18
	const s_wmav_analysis *analysis;    // 0x1c
} s_wmav_rate;
CHECK_SIZE(s_wmav_rate, 0x20);

typedef struct s_wmav_rates     // 0xc bytes: the bit rates of a sample rate
{
	dword samples_per_second;   // 0x0
	word channels;              // 0x4
	word count;                 // 0x6
	const s_wmav_rate *rates;   // 0x8
} s_wmav_rates;
CHECK_SIZE(s_wmav_rates, 0xc);

typedef struct s_wmav_postfilter // 0x1c bytes
{
	dword bits_per_second;  // 0x0
	int speech_only;        // 0x4  the row is for k_wmav_speech_only
	dword enabled;          // 0x8
	dword by_part;          // 0xc  another filter for each part instead of one for the frame
	word shape;             // 0x10  row of g_post_filter_zeros and g_post_filter_poles
	dword tilt;             // 0x14  take the tilt out of the filter
	word high_pass;         // 0x18  the output's high-pass filter, 0 to 15, on if larger than 8
	word step_code;         // 0x1a  1, 2, 4: steps of an eighth, a quarter, half of a frame in which the filter fades over
} s_wmav_postfilter;
CHECK_SIZE(s_wmav_postfilter, 0x1c);

typedef struct s_wmav_mode_bits
{
	word mode;
	word length;    // the code has 2 * (length + 1) bits
} s_wmav_mode_bits;
CHECK_SIZE(s_wmav_mode_bits, 0x4);

typedef struct s_wmav_mode_tree // 0x4c bytes: how many bits each speech mode has
{
	dword bits_per_second;      // 0x0
	int speech_only;            // 0x4  the row is for k_wmav_speech_only
	s_wmav_mode_bits modes[17]; // 0x8
} s_wmav_mode_tree;
CHECK_SIZE(s_wmav_mode_tree, 0x4c);

typedef struct s_wmav_superframe // 0x1c bytes: a superframe of the encoder
{
	byte type;              // 0x0  SUPERFRAME_...
	int input_position;     // 0x4  first sample in the encoder's input
	int output_position;    // 0x8  first sample, counted from the start of the packet
	int samples;            // 0xc  samples it stands for
	int music_offset;       // 0x10  first sample of the music in it, -1 none
	int is_transition;      // 0x14  speech begins or ends in it
	int short_samples;      // 0x18  samples of a last superframe that is not full, negative: all
} s_wmav_superframe;
CHECK_SIZE(s_wmav_superframe, 0x1c);

typedef struct s_wmav_time_stamp // 0x10 bytes
{
	int64 sample;   // 0x0
	int64 time;     // 0x8  in units of 100 ns
} s_wmav_time_stamp;
CHECK_SIZE(s_wmav_time_stamp, 0x10);

typedef struct s_wmav_pitch_analysis       // 0x58 bytes: pitch and voicing of a frame, what lasts from frame to frame
{
	dword samples_per_second;   // 0x0
	word parts;                 // 0x4  parts of a frame
	word frame_samples;         // 0x6  samples of a frame
	int mode;                   // 0x8  the encoder's; not used
	float *filtered;            // 0xc  low-pass filtered input
	int filtered_count;         // 0x10
	float *decimated;           // 0x14
	float minimum;              // 0x18  smallest smoothed energy
	float smoothed;             // 0x1c
	float *energies;            // 0x20  ring of smoothed energies
	int voiced_count;           // 0x24  voiced parts in a row
	int hangover;               // 0x28  parts that still count as speech after the energy fell
	int active_count;           // 0x2c  parts in a row with speech
	float last_energy;          // 0x30  dB
	float noise_crossings;      // 0x34  zero crossings of the noise, a slow mean
	int energy_count;           // 0x38
	int energy_index;           // 0x3c
	int energies_seen;          // 0x40
	float speech_level;         // 0x44  dB
	float noise_level;          // 0x48  dB
	float *peaks;               // 0x4c
	float *correlation;         // 0x50
	float *unused;              // 0x54  allocated, never used
} s_wmav_pitch_analysis;
CHECK_SIZE(s_wmav_pitch_analysis, 0x58);

typedef struct s_wmav_part   // 0x138 bytes: the same, one part of a frame
{
	int type;                   // 0x0  CLASS_...
	float pitch;                // 0x4
	float single_pitch;         // 0x8  pitch, multiples excluded
	float correlation;          // 0xc  of the best pitch
	float candidates[5];        // 0x10  pitch lags, best first
	float candidate_values[5];  // 0x24  their correlations
	float costs[5];             // 0x38  of the candidates, for the pitch track
	float energy;               // 0x4c  dB
	float power;                // 0x50  mean square
	float zero_crossings;       // 0x54
	float peakiness;            // 0x58  root of the mean square over the mean magnitude
	int max_lag;                // 0x5c
	int min_lag;                // 0x60
	int step;                   // 0x64  decimation
	float *peaks;               // 0x68
	float *values;              // 0x6c  correlation per lag
	float *unused;              // 0x70
	float residual_share;       // 0x74  what the linear prediction leaves of the energy
	float filter[16];           // 0x78  linear prediction
	float lsf[16];              // 0xb8  line spectral frequencies
	float reflections[16];      // 0xf8  reflection coefficients
} s_wmav_part;
CHECK_SIZE(s_wmav_part, 0x138);

typedef struct s_wmav_encoder_functions // 0x18 bytes: entries of a music encoder, all empty here
{
	void *(*create)(void);              // 0x0
	void *field_4;
	HRESULT (*init)(void *encoder, dword samples_per_second, word channels, word field_e, dword bytes_per_second,
		int *, int *, int *, word *);   // 0x8
	void *field_c;
	void *field_10;
	void (*free)(void *encoder);        // 0x14
} s_wmav_encoder_functions;
CHECK_SIZE(s_wmav_encoder_functions, 0x18);

typedef struct s_wmav_decoder_functions // 0x20 bytes: entries of a music decoder, all empty here
{
	void *(*create)(void);              // 0x0
	HRESULT (*init)(void *decoder, int, dword samples_per_second, word channels, dword bytes_per_second, word, int, int, word,
		int, int, int *);               // 0x4
	HRESULT (*decode)(void *decoder, word *samples, int restart, int *done, short *skipped, int *field_f60, int *field_f64,
		byte **read, byte **data, int *left, int *size, dword *bits, int *field_18, dword *bit_count, int *field_1c, int field_20); // 0x8
	HRESULT (*get_pcm)(void *decoder, int, int *, short *, int, int *, int *, int *); // 0xc
	HRESULT (*reset)(void *decoder);    // 0x10
	HRESULT (*restart)(void *decoder);  // 0x14
	HRESULT (*start_superframe)(void *decoder); // 0x18
	void (*free)(void *decoder);        // 0x1c
} s_wmav_decoder_functions;
CHECK_SIZE(s_wmav_decoder_functions, 0x20);

typedef struct s_wmav_stream    // 0x24 bytes: the bit stream of a packet
{
	byte *data;         // 0x0
	int size;           // 0x4
	byte *read;         // 0x8
	int left;           // 0xc  bytes behind read
	dword bits;         // 0x10  bits taken from the stream and not used yet
	dword bit_count;    // 0x14
	int field_18;       // only for the music decoder
	int field_1c;       // only for the music decoder
	int is_last;        // no more data follows
} s_wmav_stream;
CHECK_SIZE(s_wmav_stream, 0x24);

typedef struct s_wmav_bits      // 8 bytes: what a speech mode costs
{
	dword bits;         // 0x0  of one frame
	word code_width;    // 0x4  of them for the mode and one more number
	short code;         // 0x6  code of the mode, -1 none
} s_wmav_bits;
CHECK_SIZE(s_wmav_bits, 0x8);

typedef struct s_wmav_mode_set  // 0x38 bytes: the modes a class of speech may use, cheapest first
{
	int level;          // 0x0  the one in use
	int music_level;    // 0x4  the one in use while coded music goes on
	int modes[12];      // 0x8  -1: none
} s_wmav_mode_set;
CHECK_SIZE(s_wmav_mode_set, 0x38);

typedef struct s_wmav_rate_control // 0x13c bytes
{
	int field_0;                // 0x0
	float bits_per_sample;      // 0x4
	int buffer_bits;            // 0x8  bits that may be saved up
	int packet_bits;            // 0xc
	int music_block_samples;    // 0x10
	int bits_per_part;          // 0x14
	int levels[4];              // 0x18  row of the sets in use, one per class
	int most_levels[4];         // 0x28  the richest row, one per class
	int lowest_pitched_level;   // 0x38
	int silence_mode;           // 0x3c  the mode for silence
	int counts[4];              // 0x40  parts of each class
	int silent_count;           // 0x50  silent frames in a row
	int music_bits;             // 0x54  bits of a music superframe
	int music_count;            // 0x58
	s_wmav_mode_set sets[4];    // 0x5c
} s_wmav_rate_control;
CHECK_SIZE(s_wmav_rate_control, 0x13c);

typedef struct s_wmav_mode_choice // 0x14 bytes: modes to try for a frame
{
	union
	{
		struct
		{
			word count;     // 0x0
			word modes[9];  // 0x2
		};
		struct
		{
			word unknown_0[4];
			int tested[3];  // 0x8  the mode was tried
		};
	};
} s_wmav_mode_choice;
CHECK_SIZE(s_wmav_mode_choice, 0x14);

typedef struct s_wmav_memory    // 0x17b8 bytes: what the excitation search keeps from packet to packet
{
	float post_filter[0x307];       // 0x0  state of the post filter
	float output_history[16];       // 0xc1c  end of the coded speech
	float zeros_history[16];        // 0xc5c  weighting filter, zeros
	float poles_history[16];        // 0xc9c  weighting filter, poles
	float weighting_histories[48];  // 0xcdc  three filters of up to 16
	float last_lsf[16];             // 0xd9c
	float last_quantized_lsf[16];   // 0xddc
	float gain_factors[8];          // 0xe1c  the last gains of the code vector, to predict the next
	float last_residual[0xa0];      // 0xe3c
	float input_history[16];        // 0x10bc
	float residual_overrun[10];     // 0x10fc  samples of the shifted residual behind the frame
	float shift;                    // 0x1124  samples by which the residual is late
	word shift_direction;           // 0x1128
	word shift_start;               // 0x112a
	float last_pitch;               // 0x112c  last pitch
	word last_type;                 // 0x1130  CLASS_...
	word next_epoch;                // 0x1132  first epoch of the next frame, k_no_epoch
	float excitation[0x1a0];        // 0x1134
	word seed;                      // 0x17b4  of the noise
	word post_filter_mode;          // 0x17b6
} s_wmav_memory;
CHECK_SIZE(s_wmav_memory, 0x17b8);

typedef struct s_wmav_search    // 0x3fa8 bytes: one frame while its excitation is searched; add fields as they become known
{
	word order;                         // 0x0
	dword samples_per_second;           // 0x4
	word frame_samples;                 // 0x8  samples of a frame
	int history_samples;                // 0xc  samples of the old excitation
	int max_lag;                        // 0x10
	int min_lag;                        // 0x14
	word last_type;                     // 0x18
	float last_pitch;                   // 0x1c
	float *output;                      // 0x20
	float *input;                       // 0x24
	float *next_filter;                 // 0x28
	float correlation;                  // 0x2c  of the frame at its pitch
	float pitch;                        // 0x30
	word type;                          // 0x34  CLASS_...
	float residual_overrun[10];         // 0x38
	float input_history[16];            // 0x60
	float shift;                        // 0xa0
	word shift_direction;               // 0xa4
	word shift_start;                   // 0xa6
	float last_residual[0xa0];          // 0xa8
	float zeros_history[16];            // 0x328
	float poles_history[16];            // 0x368
	word post_filter_modes[8];          // 0x3a8  the parts' code books as the post filter wants them
	word next_epoch;                    // 0x3b8
	float *last_quantized_lsf;          // 0x3bc
	float *last_lsf;                    // 0x3c0
	float *quantized_lsf;               // 0x3c4
	float *lsf;                         // 0x3c8
	float weighting_histories[48];      // 0x3cc
	float *output_history;              // 0x48c
	word seed;                          // 0x490
	float gain_factors[8];              // 0x494
	word post_filter_mode;              // 0x4b4
	s_wmav_bits *mode_bits;             // 0x4b8
	float excitation[0x240];            // 0x4bc
	float residual[0xa0];               // 0xdbc  shifted so that the pitch runs evenly
	float filters[8][16];               // 0x103c  filter of each part, for the weighted target
	float quantized_filters[7][16];     // 0x123c  filter of each part, up to 8
	byte unknown_13fc[0x143a - 0x13fc];
	word last_and_part_pitches[1];      // 0x143a  the pitch in front of the frame, and at [1] part_pitches
	union
	{
		word part_pitch;                // 0x143c  of the first part
		word part_pitches[8];           // pitch of each part
	};
	word half_pitches[2];               // 0x144c  pitch lag of each half
	short post_filter_class;            // 0x1450
	word field_1452;                    // 0x1452  from the table of modes
	int measure_noise;                  // 0x1454  work out signal_to_noise
	union
	{
		word code_book;                 // 0x1458  of the first part
		word code_books[8];             // CODE_..., one per part
	};
	word pitch_coding;                  // 0x1468  PITCH_...
	word unknown_146a;
	union { int weight_in_bits; float weight_in; }; // 0x146c  as the table has it
	union { int weight_out_bits; float weight_out; }; // 0x1470  and of its poles
	word parts;                         // 0x1474
	word unknown_1476;
	float residual_before[80];          // 0x1478  residual, half a frame in front of it
	float plain_residual[240];          // 0x15b8
	word part_samples[8];               // 0x1978  samples of each part
	int warp;                           // 0x1988  shift the residual to an even pitch first
	float signal_to_noise;              // 0x198c  dB
	int epoch_is_new;                   // 0x1990  the epoch does not follow from the last frame
	word window_width;                  // 0x1994  width of the window around an epoch
	word epoch;                         // 0x1996  place of the first pulse, or window, of the frame
	byte packet[k_wmav_superframe_bytes]; // 0x1998
	int packet_read;                    // 0x2d20
	int packet_written;                 // 0x2d24  bits; with the two before it an s_wmav_packet
	word part_pulses[8];                // 0x2d28  one per part
	word search_width;                  // 0x2d38
	word unknown_2d3a;
	float lags[170];                    // 0x2d3c  pitch lag at each sample
	float work[0x3f0];                  // 0x2fe4  work area of search_code_frame
	short mode_code;                    // 0x3fa4  code of the mode
	word mode_code_width;               // 0x3fa6  its length
} s_wmav_search;
CHECK_SIZE(s_wmav_search, 0x3fa8);

typedef struct s_wmav_speech_mode // 0x24 bytes: how the encoder's modes code the excitation
{
	word parts;         // 0x0  parts of a frame
	word pitch_coding;  // 0x2  PITCH_...
	word type;          // 0x4  CLASS_... it is made for
	word field_6;       // 0x6
	word code_book;     // 0x8  CODE_...
	word pulses;        // 0xa
	int measure_noise;  // 0xc
	int weight_in;      // 0x10  bits of a float, factor of the weighting filter's zeros
	int weight_out;     // 0x14  and of its poles
	word search_width;  // 0x18
	short warp;         // 0x1a
	int bits;           // 0x1c  of a frame, without the code of the mode
	word number;        // 0x20  its place in the mode tree, 0xffff none
	word unknown_22;
} s_wmav_speech_mode;
CHECK_SIZE(s_wmav_speech_mode, 0x24);

typedef struct s_wmav_decoder_mode // 0x10 bytes: the same, for the decoder
{
	word number;        // 0x0  number of the mode
	word parts;         // 0x2  parts of a frame
	word pitch_coding;  // 0x4  PITCH_...
	word code_bits;     // 0x6  bits of a part
	word gain_bits;     // 0x8
	word type;          // 0xa  CLASS_...
	word code_book;     // 0xc  CODE_...
	word pulses;        // 0xe
} s_wmav_decoder_mode;
CHECK_SIZE(s_wmav_decoder_mode, 0x10);

typedef struct s_shift_limits   // 0x1c bytes: distances in samples, for the sample rate in use
{
	word half;              // 0x0  half a frame
	word ahead;             // 0x2  a sixteenth of a frame
	word samples;           // 0x4  a frame
	word half_window;       // 0x6  half a window of the energy
	word far;               // 0x8  how far a piece may go in the direction that makes the shift smaller
	word middle;            // 0xa  and how far in the other one
	word near;              // 0xc  the same for a large shift and a low correlation
	word large_shift;       // 0xe
	word most_shift;        // 0x10  beyond it the shift is dropped
	word end_correction;    // 0x12  the shift is small enough, it is no longer worked off
	word begin_correction;  // 0x14  from here on it is worked off
	float pulse_ratio;      // 0x18  energy of a pulse over the mean, from which on a pulse is kept whole
} s_shift_limits;
CHECK_SIZE(s_shift_limits, 0x1c);

typedef struct s_wmav_packet    // 0x1390 bytes: bits of a frame
{
	byte data[k_wmav_superframe_bytes];   // 0x0
	int read;                           // 0x1388  bits read
	int bits;                           // 0x138c  bits written
} s_wmav_packet;
CHECK_SIZE(s_wmav_packet, 0x1390);

typedef struct s_wmav_encoder   // 0xc468 bytes: state of the encoder
{
	dword samples_per_second;               // 0x0
	dword bytes_per_second;                 // 0x4
	word channels;                          // 0x8
	word packet_size;                       // 0xa  bytes
	word sample_bytes;                      // 0xc  bytes of a sample
	word frame_samples;                     // 0xe  samples of a frame
	word superframe_frames;                 // 0x10  frames of a superframe
	word packet_superframes;                // 0x12
	word frame_parts;                       // 0x14
	word buffer_packets;                    // 0x16
	word lookahead_packets;                 // 0x18
	byte unknown_1a[2];
	dword lookahead_samples;                // 0x1c
	int mode;                               // 0x20  k_wmav_speech_only, or a mode with music
	word state;                             // 0x24  ENCODER_...
	byte unknown_26[2];
	int ready;                              // 0x28
	int wants_output;                       // 0x2c  the caller wants the samples back
	dword calls;                            // 0x30
	int packets;                            // 0x34  packets written, up to 0x7fff
	int input_position;                     // 0x38
	int output_position;                    // 0x3c
	dword buffer_size;                      // 0x40
	byte *buffer;                           // 0x44  bits of the superframes
	int buffer_bits;                        // 0x48
	int header_bits;                        // 0x4c
	int packet_number_width;                // 0x50  width of the packet number
	word packet_number;                     // 0x54
	byte unknown_56[2];
	int superframe_count_width;             // 0x58  width of the superframe count
	int joint_lsf_width;                    // 0x5c
	int end_bit_width;                      // 0x60
	int left_bits_width;                    // 0x64  width of the count of left over bits
	int left_bits;                          // 0x68
	int left_size;                          // 0x6c
	byte *left_buffer;                      // 0x70
	int left_samples;                       // 0x74
	int superframe_bits[k_wmav_most_superframes]; // 0x78  first bit of each superframe in the buffer, -1 none
	int superframe_samples[k_wmav_most_superframes]; // 0x1978
	int superframe_count;                   // 0x3278
	int coded_bits;                         // 0x327c  bits in coded
	byte coded[k_wmav_superframe_bytes];      // 0x3280  the superframe just coded; with the two below it an s_wmav_packet
	int coded_read;                         // 0x4608
	int coded_written;                      // 0x460c  bits
	s_wmav_superframe *superframes;         // 0x4610
	int planned_superframes;                // 0x4614
	int ready_superframes;                  // 0x4618
	word time_stamp_capacity;               // 0x461c
	byte unknown_461e[2];
	int packet_samples;                     // 0x4620  samples of a packet
	int speech_started;                     // 0x4624
	int music_buffer_bytes;                 // 0x4628
	int most_music_buffer_bytes;            // 0x462c
	int speech_position;                    // 0x4630
	void *field_4634;                       // 0x4634
	void *field_4638;                       // 0x4638
	void *field_463c;                       // 0x463c
	void *field_4640;                       // 0x4640
	void *field_4644;                       // 0x4644
	void *field_4648;                       // 0x4648
	void *field_464c;                       // 0x464c
	byte unknown_4650[4];
	void *field_4654;                       // 0x4654
	void *field_4658;                       // 0x4658
	void *field_465c;                       // 0x465c
	void *field_4660;                       // 0x4660
	void *field_4664;                       // 0x4664
	void *field_4668;                       // 0x4668
	byte unknown_466c[4];
	int first_type;                         // 0x4670
	byte unknown_4674[0x50];
	s_wmav_rate_control *rate_control;      // 0x46c4
	s_wmav_mode_choice mode_choices[3];     // 0x46c8  one per frame
	void *field_4704;                       // 0x4704
	dword *most_frame_bits;                 // 0x4708  most bits for each frame
	dword *frame_bits;                      // 0x470c  bits wanted for each frame
	int *frame_bit_limits;                  // 0x4710
	byte unknown_4714[0x10];
	int field_4724;                         // 0x4724  only in mode 2
	int field_4728;                         // 0x4728  only in mode 2
	float enough_signal_to_noise;           // 0x472c  dB with which no richer mode is tried
	int is_tight;                           // 0x4730
	float speech_share;                     // 0x4734  share of speech
	dword input_size;                       // 0x4738  samples, history included
	dword input_count;                      // 0x473c
	int input_end;                          // 0x4740  sample behind the last one of a flushed input
	int history;                            // 0x4744  samples kept in front of the input
	short *raw_input_buffer;                // 0x4748
	short *raw_input;                       // 0x474c  raw_input_buffer + history
	short *input_buffer;                    // 0x4750
	short *input;                           // 0x4754  input_buffer + history; faded where music and speech meet
	int filtered_size;                      // 0x4758
	float *filtered_buffer;                 // 0x475c
	float *filtered;                        // 0x4760  filtered_buffer + history
	float high_pass_state[7];               // 0x4764
	int part_samples;                       // 0x4780
	void *field_4784;                       // 0x4784
	word filter_order;                      // 0x4788  order of the linear prediction
	word order;                             // 0x478a
	dword window_size;                      // 0x478c
	float lag_window_bandwidth;             // 0x4790  Hz
	float lag_window[17];                   // 0x4794
	float window[0x400];                    // 0x47d8
	word prediction_kind;                   // 0x57d8
	word mean_kind;                         // 0x57da
	word lsf_indices[10];                   // 0x57dc  indices of the spectrum
	word lsf_widths[10];                    // 0x57f0  their widths
	float **filters;                        // 0x5804  one per frame, as all five
	float **quantized_filters;              // 0x5808
	float **reflections;                    // 0x580c
	float **lsfs;                           // 0x5810
	float **quantized_lsfs;                 // 0x5814
	float last_filter[16];                  // 0x5818
	float last_lsf[16];                     // 0x5858
	float last_quantized_lsf[16];           // 0x5898
	s_wmav_pitch_analysis pitch_analysis;   // 0x58d8
	s_wmav_part *part_analyses;             // 0x5930  the parts of the whole input
	int part_analysis_count;                // 0x5934
	int max_lag;                            // 0x5938
	int min_lag;                            // 0x593c
	float last_part_pitch;                  // 0x5940
	float last_part_correlation;            // 0x5944
	float average_pitches[5];               // 0x5948  [0]: the mean of the other four
	float last_frame_pitch;                 // 0x595c
	float *frame_pitches;                   // 0x5960  pitch of each frame
	byte unknown_5964[4];
	float *frame_correlations;              // 0x5968
	byte *part_types;                       // 0x596c  CLASS_...
	int *frame_types;                       // 0x5970  class of each frame
	int last_frame_type;                    // 0x5974
	int last_part_type;                     // 0x5978
	int voiced_count;                       // 0x597c
	int silence_count;                      // 0x5980
	int pitched_count;                      // 0x5984
	float *part_energies;                   // 0x5988
	float last_part_energy;                 // 0x598c
	byte unknown_5990[4];
	int history_samples;                    // 0x5994  max_lag + 8
	s_wmav_memory memory[1];                // 0x5998  state of the excitation search
	s_wmav_search *searches;                // 0x7150  one, or four at 8000 Hz
	s_wmav_bits *mode_bits;                 // 0x7154  by mode
	int output_size;                        // 0x7158
	float *output_buffer;                   // 0x715c
	float *output;                          // 0x7160
	int post_filter_enabled;                // 0x7164
	int post_filter_tilt;                   // 0x7168
	word post_filter_shape;                 // 0x716c
	byte post_filter_high_pass;             // 0x716e
	byte unknown_716f[1];
	int post_filter_by_part;                // 0x7170
	word post_filter_step_samples;          // 0x7174
	word post_filter_steps;                 // 0x7176
	float post_filter_step_share;           // 0x7178
	float post_filter_unused;               // 0x717c  12700 / samples_per_second; given to the post filter, which does not use it
	word post_filter_overlap_left;          // 0x7180
	byte unknown_7182[2];
	s_wmav_encoder_functions music;         // 0x7184
	void *music_encoder;                    // 0x719c
	int music_buffer_size;                  // 0x71a0
	word field_71a4;                        // 0x71a4
	byte unknown_71a6[2];
	int field_71a8;                         // 0x71a8
	word music_overlap;                     // 0x71ac
	word field_71ae;                        // 0x71ae
	float music_end[0x800];                 // 0x71b0  end of the music
	int field_91b0[32];                     // 0x91b0
	void *field_9230;                       // 0x9230
	byte unknown_9234[0x10];
	dword superframe_length;                // 0x9244  samples of a superframe
	int music_samples;                      // 0x9248
	int field_924c;                         // 0x924c
	byte unknown_9250[4];
	void *real_fft;                         // 0x9254
	void *complex_fft;                      // 0x9258
	s_wmav_time_stamp *time_stamps;         // 0x925c
	word time_stamp_count;                  // 0x9260
	byte unknown_9262[6];
	int64 superframe_times[k_wmav_most_superframes]; // 0x9268
} s_wmav_encoder;
CHECK_SIZE(s_wmav_encoder, 0xc468);

typedef struct s_wmav_decoder   // 0xfc8 bytes: state of the decoder
{
	dword samples_per_second;           // 0x0
	word channels;                      // 0x4  channels
	word packet_size;                   // 0x6  bytes
	word sample_bytes;                  // 0x8  bytes of a sample
	word frame_samples;                 // 0xa  samples of a frame
	word superframe_frames;             // 0xc  frames of a superframe
	word buffer_packets;                // 0xe
	dword field_10;                     // 0x10
	int with_music;                     // 0x14
	int field_18;                       // 0x18
	int field_1c;                       // 0x1c
	int field_20;                       // 0x20
	int field_24;                       // 0x24
	int state;                          // 0x28  DECODER_...
	int next_step;                      // 0x2c  STEP_..., what comes next in the bit stream
	int music;                          // 0x30  the superframe is music
	int ready;                          // 0x34
	int field_38;                       // 0x38
	int was_reset;                      // 0x3c
	int in_sequence;                    // 0x40  no packet is missing in front of this one
	int music_begin_pending;            // 0x44
	int first_kind_pending;             // 0x48
	int after_loss;                     // 0x4c
	dword packets;                      // 0x50
	int superframes;                    // 0x54
	int old_superframes;                // 0x58
	int music_flush;                    // 0x5c
	dword next_bits;                    // 0x60
	dword next_bit_count;               // 0x64
	s_wmav_stream stream;               // 0x68
	void *superframe_data;              // 0x8c
	dword superframe_size;              // 0x90  bytes of superframe_data
	int superframe_bits;                // 0x94
	int superframe_position;            // 0x98  bits read
	word packet_number_width;           // 0x9c  width of the packet number
	word packet_number;                 // 0x9e
	short received_packet_number;       // 0xa0  packet number of the last packet
	word superframe_count_width;        // 0xa2  width of the superframe count
	int packet_superframes;             // 0xa4
	word left_bits_width;               // 0xa8  width of the count of left over bits
	byte unknown_aa[2];
	dword left_bits;                    // 0xac
	word joint_lsf_width;               // 0xb0
	byte unknown_b2[2];
	int joint_lsf;                      // 0xb4  the frames of a superframe share their line spectral frequencies
	dword bits_used;                    // 0xb8
	dword skip_bits;                    // 0xbc  bits to skip in the next packet
	int after_speech;                   // 0xc0
	int music_begins;                   // 0xc4
	dword is_last_music;                // 0xc8
	word music_length_width;            // 0xcc
	word music_length;                  // 0xce  in units of 32 samples
	word parts;                         // 0xd0  parts of a frame
	word part_samples;                  // 0xd2  samples of a part
	word type;                          // 0xd4  CLASS_... of the frame
	word last_type;                     // 0xd6
	short frame;                        // 0xd8  number of the frame in the superframe
	short mode_tree[25];                // 0xda
	word order;                         // 0x10c
	byte unknown_10e[2];
	float **unused_filters;             // 0x110  allocated, never used
	float **lsfs;                       // 0x114  one per frame
	float last_superframe_lsf[16];      // 0x118
	float last_lsf[16];                 // 0x158
	float *lsf;                         // 0x198
	word joint_lsf_bits;                // 0x19c
	word single_lsf_bits;               // 0x19e
	word prediction_kind;               // 0x1a0
	word mean_kind;                     // 0x1a2
	int max_lag;                        // 0x1a4
	int min_lag;                        // 0x1a8
	short pitch;                        // 0x1ac  pitch
	word last_pitch;                    // 0x1ae
	word pitch_width;                   // 0x1b0
	word lag_width;                     // 0x1b2
	word lag_difference_width;          // 0x1b4
	word part_pitches[8];               // 0x1b6  pitch of each part
	word half_pitches[2];               // 0x1c6  pitch of each half
	short first_lag;                    // 0x1ca
	short quarter_lags_end;             // 0x1cc  below it a code stands for a quarter of a sample
	short half_lags_end;                // 0x1ce  below it for half a sample, from it on for a whole one
	short last_lag;                     // 0x1d0
	short lag_codes;                    // 0x1d2
	word lag_difference_range;          // 0x1d4
	short lowest_lag;                   // 0x1d6
	short highest_lag;                  // 0x1d8
	byte unknown_1da[2];
	float *excitation_history;          // 0x1dc
	int history_samples;                // 0x1e0
	word pitch_coding;                  // 0x1e4  PITCH_...
	word code_book;                     // 0x1e6  CODE_...
	word pulses;                        // 0x1e8
	short epoch;                        // 0x1ea  middle of the first window
	short epoch_in_second_half;         // 0x1ec
	word window_width;                  // 0x1ee  width of a window
	word first_window_count;            // 0x1f0  windows in each half
	word second_window_count;           // 0x1f2
	short first_window_start;           // 0x1f4  first window of each half, k_no_epoch
	short second_window_start;          // 0x1f6
	word first_half_empty;              // 0x1f8
	word seed;                          // 0x1fa  of the noise
	float gain_factors[8];              // 0x1fc  the last gains of the code vector, to predict the next
	float output_history[16];           // 0x21c
	float *output_buffer;               // 0x25c
	float *output;                      // 0x260
	int output_size;                    // 0x264
	int superframe_ready;               // 0x268
	dword speech_count;                 // 0x26c
	int speech_read;                    // 0x270
	short *samples;                     // 0x274
	int sample_capacity;                // 0x278
	int sample_read;                    // 0x27c
	int sample_count;                   // 0x280
	int post_filter_enabled;            // 0x284
	word post_filter_shape;             // 0x288
	byte unknown_28a[2];
	int post_filter_by_part;            // 0x28c
	word post_filter_steps;             // 0x290
	word post_filter_step_samples;      // 0x292
	float post_filter_step_share;       // 0x294
	word post_filter_overlap_left;      // 0x298
	word post_filter_mode;              // 0x29a
	word last_post_filter_mode;         // 0x29c
	word unknown_29e;
	dword post_filter[0x307];           // 0x2a0
	float post_filter_unused;           // 0xebc  given to the post filter, which does not use it
	byte post_filter_high_pass;         // 0xec0
	byte unknown_ec1[3];
	int post_filter_tilt;               // 0xec4
	int blend_blocks;                   // 0xec8
	float blend_weight;                 // 0xecc
	int is_blending;                    // 0xed0
	float blend_histories[32];          // 0xed4
	short *music_tail;                  // 0xf54
	word music_tail_count;              // 0xf58
	byte unknown_f5a[2];
	void *music_decoder;                // 0xf5c
	int field_f60;                      // 0xf60
	int field_f64;                      // 0xf64
	int music_frame_samples;            // 0xf68
	int music_samples;                  // 0xf6c
	int unknown_f70;
	void *real_fft;                     // 0xf74
	void *complex_fft;                  // 0xf78
	int unknown_f7c;
	int64 time;                         // 0xf80  units of 100 ns
	int64 packet_time;                  // 0xf88
	int64 samples_since_time;           // 0xf90  samples since time
	int begins_inside;                  // 0xf98
	int time_pending;                   // 0xf9c
	int has_packet_time;                // 0xfa0
	s_wmav_decoder_functions functions; // 0xfa4
	byte unknown_fc4[4];
} s_wmav_decoder;
CHECK_SIZE(s_wmav_decoder, 0xfc8);

// memory
void *speech_allocate(dword size);
void speech_free(void *block);
// bit streams
void bits_put(byte *to, int position, dword value, int count);
void bits_move(const byte *from, int from_position, byte *to, int to_position, int count);
dword bits_get(const byte *from, int position, int count);
// tables
const s_wmav_rate *speech_find_rate(dword samples_per_second, int channels, dword bytes_per_second);
const s_wmav_mode_tree *speech_find_mode_tree(dword samples_per_second, dword bytes_per_second, int mode);
const s_wmav_postfilter *speech_find_post_filter(dword samples_per_second, dword bytes_per_second, int mode);
HRESULT speech_check_format(s_wmav_format *format);
HRESULT speech_check_config(dword *samples_per_second, word *channels, dword *bytes_per_second, word *packet_size, word *buffer_packets, int *mode);
void encoder_clear_music_functions(s_wmav_encoder_functions *functions);
