// Speech codec "wmav" (encoder, decoder, rate control): formats, tables and states shared by its C sources.
//
// The words. A packet holds some superframes, a superframe three frames of 160 samples, a frame one, two, four or eight parts of equal
// length; speech_format.c finds the row of a format in the tables. A superframe is speech or music. Everything that belongs to music goes
// through tables of functions which are empty in this build, so only speech works.
// Speech is coded as an excitation that goes through a filter with poles. The filter comes from linear prediction and travels as line
// spectral frequencies (lsf), one set for each frame, or one joint code for a superframe; between frames it is interpolated. The excitation
// of a part is the sum of two vectors, each with a gain: the old excitation a pitch lag ago (the adaptive code, "pitch part"), and
// a new one from a code book (k_code_...): noise, or a few pulses. A pitch, or a lag, is a number of samples.
// A frame's mode says how its bits are spent: parts, pitch coding, code book, pulses. The encoder first gives each part and frame a class
// (k_class_...), then the rate control decides how many bits the frame may have, then the search codes it in some modes that fit and
// keeps the best result. An epoch is the place of a pitch pulse; in the mode with windows the new pulses stand close to the epochs only.
// The encoder needs samples after the packet that it codes, the lookahead.
// The residual is what the linear prediction leaves of the speech. For modes with one pitch for the frame the encoder can shift it a little
// ("warp"), until its pitch follows a straight line. The search compares the speech behind a weighting filter, so that errors count less
// where the speech itself hides them. The post filter works on the decoded speech and hides noise: it raises the harmonics of the pitch and
// the formants, which are the peaks that the filter gives the spectrum. Tilt is the slope of a spectrum from low to high frequencies.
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
#define k_wmav_music_mode_2 2                             // only here the encoder keeps the classes of old parts, and silence and unvoiced
                                                          // speech have the music_level of their s_wmav_mode_set
#define k_wmav_most_superframes 0x640                     // that the encoder's buffer holds
#define k_time_units_per_second 10000000                  // times are in units of 100 ns
#define k_short_samples_width 12                          // bits of the count of samples of a superframe that is not full
#define k_wmav_superframe_bytes 0x1388                    // room for the bits of a superframe of speech, in bytes

// s_wmav_format::flags. Numbers between them: post filter's shape at bit 2, output's high-pass filter at bit 7 (4 bits each), kind of the
// prediction and of the mean of the line spectral frequencies at bits 13 and 14, packets of the buffer at bit 15 (4 bits)
#define k_wmav_flag_post_filter 1
#define k_wmav_flag_by_part 2                             // the post filter changes from part to part, else in the steps below
#define k_wmav_flag_tilt 0x40                             // the tilt is taken out of the post filter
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
#define k_classes 4

// s_wmav_speech_mode::pitch_coding
#define k_pitch_none 0
#define k_pitch_frame 1                                   // one pitch at the end of the frame, a line from the last one to it
#define k_pitch_part 2                                    // each part has a lag of its own

// s_wmav_speech_mode::code_book: the new part of the excitation
#define k_code_silence 0                                  // noise, its place comes from the seed
#define k_code_noise 1                                    // noise, its place is coded
#define k_code_windows 2                                  // pulses in windows around the epochs, repeated at the pitch
#define k_code_unfinished 3                               // the encoder has branches for it; its only mode, _mode_8k_unfinished_11, has no
                                                          // number, so no stream can name it
#define k_code_pulses_80 4                                // pulses on five tracks, a part has 80 samples
#define k_code_pulses_40 5
#define k_code_pulses_20 6

// The encoder's modes, rows of g_encoder_modes and of s_wmav_encoder::mode_bits. Each sample rate has its own. The names say how a mode codes
// the excitation: _line_: one pitch for the frame, k_pitch_frame; _lags_: a lag for each part, k_pitch_part; 4x7: four parts with seven
// pulses each.
// Rows 2 and 11 have no number, so no stream can name them.
enum e_encoder_mode
{
	_mode_8k_silence, _mode_8k_noise, _mode_8k_empty_2, _mode_8k_line_windows, _mode_8k_lags_2x5, _mode_8k_line_2x7, _mode_8k_lags_2x7,
	_mode_8k_line_2x10, _mode_8k_line_4x5, _mode_8k_lags_2x10, _mode_8k_lags_4x5, _mode_8k_unfinished_11, _mode_8k_line_4x7, _mode_8k_lags_4x7,
	_mode_8k_line_4x10, _mode_8k_lags_4x10, _mode_8k_lags_8x7, _mode_8k_lags_8x10,
	_mode_11k_silence, _mode_11k_noise, _mode_11k_lags_2x5, _mode_11k_lags_2x7, _mode_11k_lags_2x10, _mode_11k_lags_4x5, _mode_11k_lags_4x7,
	_mode_11k_lags_4x10,
	_mode_16k_silence, _mode_16k_noise, _mode_16k_lags_2x5, _mode_16k_lags_2x7, _mode_16k_lags_2x10, _mode_16k_lags_4x5, _mode_16k_lags_4x7,
	_mode_16k_lags_4x10,
	_mode_22k_silence, _mode_22k_noise, _mode_22k_lags_2x5, _mode_22k_lags_2x7, _mode_22k_lags_2x10, _mode_22k_lags_4x5, _mode_22k_lags_4x7,
	_mode_22k_lags_4x10
};
#define k_tree_modes 17                                   // modes that the bits of a stream can name, see s_wmav_format::mode_tree
#define k_set_modes 12                                    // places of a list of modes, s_wmav_mode_set
#define k_no_mode (-1)                                    // in a list of modes

#define k_silent_part_energy 30.0                          // dB; a part of class silence with less is coded in the cheapest mode
#define k_pitch_candidates 5                              // pitch lags that the encoder looks at for each part

#define k_work_speech 0                                   // s_wmav_search::work: where its areas begin. This one and the next have the
                                                          // filter's order in front of the frame
#define k_work_target 352                                 // the weighted speech
#define k_work_pitch_gains 176                            // gains of the parts
#define k_work_code_gains 184
#define k_work_new_part 192                               // what comes new to the excitation, with its gain
#define k_work_pitch_part 528                             // the part from the old excitation, with its gain
#define k_work_code 688                                   // the code vector as it was found
#define k_work_unused 848                                 // is only cleared

// mode of the post filter, from the code book
#define k_post_filter_silence 0                           // only the loudness and the high-pass filter
#define k_post_filter_noise 1                             // the formants too
#define k_post_filter_pitch 2                             // the harmonics of the pitch too
#define k_post_filter_music 3                             // the formants, for the music that follows speech
#define k_post_filter_state 0x307                         // floats of the post filter's memory
#define k_post_filter_high_pass 0x261                     // where the memory of its high-pass filter begins, 6 floats

#define k_most_order 16                                   // of the linear prediction
#define k_most_frame_samples 160
#define k_most_history 416                                // the longest old excitation, at 22050 Hz
#define k_most_windows 11                                 // windows of a frame, k_code_windows
#define k_gain_factors 8                                  // gains of code vectors that are remembered, one for each eighth of a frame
#define k_most_pitch_gain 1.36f                           // of the pitch part
#define k_lowest_float (-3.402823466e+38f)                // to begin a search for the largest value
#define k_epoch_codes 0x5e
#define k_short_epoch_codes 54                            // epochs with a code of 6 bits; those in the second half of the frame have 2 more
#define k_least_gain_factor 0.05f                         // the gains of k_gain_factors are kept within these limits
#define k_most_gain_factor 5.0f
#define k_longest_lag_seconds 0.0185                      // pitch lags of the codec
#define k_shortest_lag_seconds 0.0025
#define k_lag_margin 8                                    // samples of old excitation beyond the longest lag, for the filters between samples
#define k_joint_lsf_bits_10 48                            // bits of the line spectral frequencies of a superframe, order 10
#define k_joint_lsf_bits_16 60
#define k_single_lsf_bits_10 24                           // of one frame
#define k_single_lsf_bits_16 34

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
#define k_decoder_unused_6 6                              // the decoder looks for it, but never sets it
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
	word frame_samples;         // 0x10  samples of a frame, always 160
	word superframe_frames;     // 0x12  frames of a superframe, always 3
	word packet_superframes;    // 0x14  superframes of a packet
	word frame_parts;           // 0x16  parts of a frame for which the encoder analyzes the pitch
	word buffer_packets;        // 0x18  1 to 5: packets that the decoder's buffer holds; the encoder may save bits over that many
	word unknown_1a;
	dword lookahead_samples;    // 0x1c  samples that the encoder must see after a packet before it codes the packet
	word lookahead_packets;     // 0x20  the same as buffer_packets
	word unknown_22;
	dword field_24;             // 0x24  always 0
	int mode;                   // 0x28  k_wmav_speech_only, or a mode with music
	dword decoder_buffer_bits;  // 0x2c  how many bits the decoder's buffer must hold (speech_decoder_buffer_bits)
	word field_30;              // 0x30  only for the music decoder; valid with k_wmav_flag_field_30, else speech_decoder_init sets it to 16
	word unknown_32;
	dword flags;                // 0x34  k_wmav_flag_...
	dword mode_tree[2];         // 0x38  how the code of a frame's mode is read: s_wmav_mode_bits::length of each mode, three bits
} s_wmav_format;
CHECK_SIZE(s_wmav_format, 0x40);

typedef struct s_wmav_layout    // 0x10 bytes: how a superframe is divided
{
	word frame_samples;         // 0x0  samples of a frame
	word superframe_frames;     // 0x2  frames of a superframe
	word packet_superframes;    // 0x4  superframes of a packet
	word frame_parts;           // 0x6  parts of a frame for which the encoder analyzes the pitch: 1 or 2
	dword pitch_window;         // 0x8  samples that are compared to find the pitch
	word pitch_decimation;      // 0xc  the pitch is first searched in every n-th sample
} s_wmav_layout;
CHECK_SIZE(s_wmav_layout, 0x10);

typedef struct s_wmav_analysis  // 0x10 bytes: linear prediction
{
	word order;                 // 0x0  10 or 16, how many coefficients
	dword window_size;          // 0x4  samples
	float lag_window_bandwidth; // 0x8  Hz by which the autocorrelation's window widens the peaks of the spectrum
	word mean_kind;             // 0xc  row of g_lsf_means
	word prediction_kind;       // 0xe  which table predicts the line spectral frequencies
} s_wmav_analysis;
CHECK_SIZE(s_wmav_analysis, 0x10);

typedef struct s_wmav_rate      // 0x20 bytes: one bit rate
{
	dword bits_per_second;              // 0x0
	word packet_size;                   // 0x4  bytes
	word most_buffer_packets;           // 0x6  the largest s_wmav_format::buffer_packets
	dword field_8;                      // 0x8  1 for 4,000 and 5,000 bits per second, else 0; nothing reads it
	word superframe_count_width;        // 0xc  bits of the count of superframes in a packet's header
	int left_bits_width;                // 0x10  bits of the count of bits that belong to the packet before
	word most_lookahead_packets;        // 0x14  packets that the encoder looks ahead
	const s_wmav_layout *layout;        // 0x18
	const s_wmav_analysis *analysis;    // 0x1c
} s_wmav_rate;
CHECK_SIZE(s_wmav_rate, 0x20);

typedef struct s_wmav_rates     // 0xc bytes: the bit rates of a sample rate
{
	dword samples_per_second;   // 0x0
	word channels;              // 0x4  always 1
	word count;                 // 0x6  rows of `rates`
	const s_wmav_rate *rates;   // 0x8
} s_wmav_rates;
CHECK_SIZE(s_wmav_rates, 0xc);

typedef struct s_wmav_postfilter // 0x1c bytes
{
	dword bits_per_second;  // 0x0
	int speech_only;        // 0x4  the row is for k_wmav_speech_only
	dword enabled;          // 0x8  1 = there is a post filter
	dword by_part;          // 0xc  another filter for each part instead of one for the frame
	word shape;             // 0x10  row of g_post_filter_exponents and g_post_filter_divisors
	dword tilt;             // 0x14  1 = the tilt is taken out of the filter
	word high_pass;         // 0x18  the output's high-pass filter, 0 to 15, on if larger than 8
	word step_code;         // 0x1a  1, 2, 4: steps of an eighth, a quarter, half of a frame in which the filter fades over
} s_wmav_postfilter;
CHECK_SIZE(s_wmav_postfilter, 0x1c);

typedef struct s_wmav_mode_bits // 0x4 bytes: how long the code of a mode is
{
	word mode;      // 0x0  its number, 0 to 16
	word length;    // 0x2  the code has 2 * (length + 1) bits
} s_wmav_mode_bits;
CHECK_SIZE(s_wmav_mode_bits, 0x4);

typedef struct s_wmav_mode_tree // 0x4c bytes: how many bits each speech mode has
{
	dword bits_per_second;      // 0x0
	int speech_only;            // 0x4  the row is for k_wmav_speech_only
	s_wmav_mode_bits modes[k_tree_modes]; // 0x8  by number
} s_wmav_mode_tree;
CHECK_SIZE(s_wmav_mode_tree, 0x4c);

typedef struct s_wmav_superframe // 0x1c bytes: a superframe of the encoder
{
	byte type;              // 0x0  k_superframe_...
	int input_position;     // 0x4  first sample in the encoder's input
	int output_position;    // 0x8  first sample, counted from the start of the packet
	int samples;            // 0xc  samples it stands for
	int music_offset;       // 0x10  first sample of the music in it, -1 none
	int is_transition;      // 0x14  speech begins or ends in it
	int short_samples;      // 0x18  samples of the last superframe that count, if the input ends within it; negative: all
} s_wmav_superframe;
CHECK_SIZE(s_wmav_superframe, 0x1c);

typedef struct s_wmav_time_stamp // 0x10 bytes: the time that the caller gave for a sample of the input
{
	int64 sample;   // 0x0  counted from the start of the encoder's input, which moves on with each packet
	int64 time;     // 0x8  in units of 100 ns
} s_wmav_time_stamp;
CHECK_SIZE(s_wmav_time_stamp, 0x10);

typedef struct s_wmav_pitch_analysis       // 0x58 bytes: pitch and class of the parts, what lasts from part to part
{
	dword samples_per_second;   // 0x0
	word parts;                 // 0x4  parts of a frame
	word frame_samples;         // 0x6  samples of a frame
	int mode;                   // 0x8  the encoder's; not used
	float *filtered;            // 0xc  low-pass filtered input
	int filtered_count;         // 0x10  samples
	float *decimated;           // 0x14  every step-th sample of `filtered`
	float minimum;              // 0x18  the smallest of energies
	float smoothed;             // 0x1c  mean square of the parts, smoothed
	float *energies;            // 0x20  ring of energy_count smoothed mean squares, one for each part
	int voiced_count;           // 0x24  voiced parts in a row
	int hangover;               // 0x28  counts down the parts that still count as speech after the energy fell
	int active_count;           // 0x2c  parts in a row with speech
	float last_energy;          // 0x30  dB, of the part before
	float noise_crossings;      // 0x34  zero crossings of the noise, as a share of the samples; stays at its start value 0.1
	int energy_count;           // 0x38  places of the ring
	int energy_index;           // 0x3c  the next one
	int energies_seen;          // 0x40  how many have been written since the start
	float speech_level;         // 0x44  dB, how loud speech is
	float noise_level;          // 0x48  dB, how loud the background is
	float *peaks;               // 0x4c  s_wmav_part::peaks, for all parts
	float *correlation;         // 0x50  s_wmav_part::values, for all parts
	float *unused;              // 0x54  allocated, never used
} s_wmav_pitch_analysis;
CHECK_SIZE(s_wmav_pitch_analysis, 0x58);

typedef struct s_wmav_part   // 0x138 bytes: what the analysis finds out about one part of a frame
{
	int type;                   // 0x0  k_class_...
	float pitch;                // 0x4  samples
	float single_pitch;         // 0x8  the pitch as it is without mistaking a multiple of it for the pitch
	float correlation;          // 0xc  of the best pitch
	float candidates[k_pitch_candidates]; // 0x10  pitch lags, in the order of the first, coarse search
	float candidate_values[k_pitch_candidates]; // 0x24  their correlations
	float costs[k_pitch_candidates]; // 0x38  of the candidates, for the pitch track
	float energy;               // 0x4c  dB
	float power;                // 0x50  mean square
	float zero_crossings;       // 0x54  changes of sign, as a share of the samples
	float peakiness;            // 0x58  root of the mean square over the mean magnitude: 1 for a flat signal
	int max_lag;                // 0x5c  samples, 15 ms
	int min_lag;                // 0x60  samples
	int step;                   // 0x64  only every step-th sample goes into the first search for the pitch
	float *peaks;               // 0x68  the peaks of `values`
	float *values;              // 0x6c  correlation for each lag
	float *unused;              // 0x70  buffer that all parts share; not used
	float residual_share;       // 0x74  the share of the energy that the linear prediction leaves
	float filter[16];           // 0x78  linear prediction
	float lsf[16];              // 0xb8  line spectral frequencies
	float reflections[16];      // 0xf8  reflection coefficients
} s_wmav_part;
CHECK_SIZE(s_wmav_part, 0x138);

typedef struct s_wmav_encoder_functions // 0x18 bytes: entries of a music encoder, all empty here
{
	void *(*create)(void);              // 0x0
	void *field_4;                      // these three are never called
	HRESULT (*init)(void *encoder, dword samples_per_second, word channels, word sample_bytes, dword bytes_per_second,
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
		byte **read, byte **data, int *left, int *size, dword *bits, int *field_18, dword *bit_count, int *field_1c, int is_last); // 0x8
	HRESULT (*get_pcm)(void *decoder, int, int *, short *, int, int *, int *, int *); // 0xc
	HRESULT (*reset)(void *decoder);    // 0x10
	HRESULT (*restart)(void *decoder);  // 0x14
	HRESULT (*start_superframe)(void *decoder); // 0x18
	void (*free)(void *decoder);        // 0x1c
} s_wmav_decoder_functions;
CHECK_SIZE(s_wmav_decoder_functions, 0x20);

typedef struct s_wmav_stream    // 0x24 bytes: the bit stream of a packet
{
	byte *data;         // 0x0  the packet
	int size;           // 0x4  bytes
	byte *read;         // 0x8
	int left;           // 0xc  bytes that are left from `read` on
	dword bits;         // 0x10  the lowest bit_count bits are taken from the packet and not used yet
	dword bit_count;    // 0x14
	int field_18;       // 0x18  this one and the next are only for the music decoder, which gets their addresses
	int field_1c;       // 0x1c
	int is_last;        // 0x20  1 = no more data follows
} s_wmav_stream;
CHECK_SIZE(s_wmav_stream, 0x24);

typedef struct s_wmav_bits      // 8 bytes: what a speech mode costs
{
	dword bits;         // 0x0  of one frame, with the code of the mode
	word code_width;    // 0x4  bits of the code of the mode
	short code;         // 0x6  code of the mode, -1: the mode cannot be used
} s_wmav_bits;
CHECK_SIZE(s_wmav_bits, 0x8);

typedef struct s_wmav_mode_set  // 0x38 bytes: the modes a class of speech may use, cheapest first
{
	int level;          // 0x0  place in `modes` of the one that fits the bit rate on average
	int music_level;    // 0x4  the same for silence and noise in streams with music, see silence_at_music_level
	int modes[k_set_modes]; // 0x8  k_no_mode: none
} s_wmav_mode_set;
CHECK_SIZE(s_wmav_mode_set, 0x38);

typedef struct s_wmav_rate_control // 0x13c bytes
{
	int unknown_0;
	float bits_per_sample;      // 0x4
	int buffer_bits;            // 0x8  bits that may be saved up
	int packet_bits;            // 0xc  bits of a packet at the bit rate
	int music_block_samples;    // 0x10  samples of a block of music; nothing reads it
	int bits_per_part;          // 0x14  bits of a part at the bit rate
	int levels[k_classes];      // 0x18  by class: place in s_wmav_mode_set::modes of the mode in use
	int most_levels[k_classes]; // 0x28  the same, for the most bits that may be used
	int lowest_pitched_level;   // 0x38  the first place of the voiced class whose mode codes a pitch
	int silence_mode;           // 0x3c  the mode for silence
	int counts[k_classes];      // 0x40  parts of each class in the superframes that are being planned
	int silent_count;           // 0x50  parts of silence among them that take silence_mode; nothing reads it
	int music_bits;             // 0x54  bits of a music superframe
	int music_count;            // 0x58  superframes of music among them
	s_wmav_mode_set sets[k_classes]; // 0x5c  by class: the modes for the bit rate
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
	float post_filter[k_post_filter_state]; // 0x0  state of the post filter
	float output_history[16];       // 0xc1c  end of the coded speech
	float zeros_history[16];        // 0xc5c  weighting filter, zeros
	float poles_history[16];        // 0xc9c  weighting filter, poles
	float weighting_histories[48];  // 0xcdc  16 for each of three filters: synthesis, zeros, poles
	float last_lsf[16];             // 0xd9c
	float last_quantized_lsf[16];   // 0xddc
	float gain_factors[k_gain_factors]; // 0xe1c  the last gains of the code vector against their prediction, to predict the next
	float last_residual[k_most_frame_samples]; // 0xe3c  of the last frame
	float input_history[16];        // 0x10bc  the last samples of the input, newest first
	float residual_overrun[10];     // 0x10fc  the shifted residual after the end of the frame
	float shift;                    // 0x1124  samples by which the shifted residual is late
	word shift_direction;           // 0x1128  -1 or 1: the pitch is changed that way to make the shift smaller; 0: not
	word shift_start;               // 0x112a  samples of the next frame that residual_overrun has already
	float last_pitch;               // 0x112c  of the last frame, 0: none
	word last_type;                 // 0x1130  k_class_...
	word next_epoch;                // 0x1132  first epoch of the next frame, k_no_epoch: not known
	float excitation[k_most_history]; // 0x1134
	word seed;                      // 0x17b4  state of the random numbers
	word post_filter_mode;          // 0x17b6  k_post_filter_...
} s_wmav_memory;
CHECK_SIZE(s_wmav_memory, 0x17b8);

typedef struct s_wmav_search    // 0x3fa8 bytes: one frame while its excitation is searched. Each mode tried has a copy (search_copy)
{
	word order;                         // 0x0
	dword samples_per_second;           // 0x4
	word frame_samples;                 // 0x8  samples of a frame
	int history_samples;                // 0xc  samples of the old excitation that are kept
	int max_lag;                        // 0x10  samples
	int min_lag;                        // 0x14  samples
	word last_type;                     // 0x18  k_class_..., of the last frame
	float last_pitch;                   // 0x1c  of the last frame, 0: none
	float *output;                      // 0x20  the frame in the coded speech
	float *input;                       // 0x24  the frame in the filtered input
	float *next_filter;                 // 0x28  the filter of the frame itself; those of the parts are in filters
	float correlation;                  // 0x2c  of the frame at its pitch
	float pitch;                        // 0x30  samples
	word type;                          // 0x34  k_class_...
	float residual_overrun[10];         // 0x38  the shifted residual after the end of the frame
	float input_history[16];            // 0x60  as in s_wmav_memory, and so are the next ones
	float shift;                        // 0xa0  samples by which the shifted residual is late
	word shift_direction;               // 0xa4  -1 or 1: the pitch is changed that way to make the shift smaller; 0: not
	word shift_start;                   // 0xa6  samples of the next frame that residual_overrun has already
	float last_residual[k_most_frame_samples]; // 0xa8  of the last frame
	float zeros_history[16];            // 0x328
	float poles_history[16];            // 0x368
	word post_filter_modes[8];          // 0x3a8  k_post_filter_..., one per part
	word next_epoch;                    // 0x3b8
	float *last_quantized_lsf;          // 0x3bc  of the frame before
	float *last_lsf;                    // 0x3c0  of the frame before
	float *quantized_lsf;               // 0x3c4  of this frame
	float *lsf;                         // 0x3c8  of this frame
	float weighting_histories[48];      // 0x3cc
	float *output_history;              // 0x48c  end of the coded speech before the frame
	word seed;                          // 0x490  state of the random numbers
	float gain_factors[k_gain_factors]; // 0x494
	word post_filter_mode;              // 0x4b4  k_post_filter_...
	s_wmav_bits *mode_bits;             // 0x4b8  s_wmav_encoder::mode_bits
	float excitation[k_most_history + k_most_frame_samples]; // 0x4bc  the old excitation, history_samples of it, then that of the frame
	float residual[k_most_frame_samples]; // 0xdbc  shifted so that the pitch runs evenly
	float filters[8][k_most_order];     // 0x103c  filter of each part, for the weighted target
	float quantized_filters[7][k_most_order]; // 0x123c  the same with the quantized lsf. The search uses eight rows for
	                                    //         modes with eight parts, the next field as the eighth. Only streams of 8000 Hz have
	                                    //         such modes, and their order is 10
	float eighth_quantized_filter[15];  // 0x13fc
	word unknown_1438;
	word last_and_part_pitches[1];      // 0x143a  the pitch in front of the frame, and at [1] part_pitches
	union
	{
		word part_pitch;                // 0x143c  of the first part
		word part_pitches[8];           // pitch of each part
	};
	word half_pitches[2];               // 0x144c  pitch lag of each half
	short post_filter_class;            // 0x1450  s_wmav_speech_mode::type, for the post filter
	word unused_table_value;            // 0x1452  s_wmav_speech_mode::field_6, not used
	int measure_noise;                  // 0x1454  work out signal_to_noise
	union
	{
		word code_book;                 // 0x1458  of the first part
		word code_books[8];             // k_code_..., one per part
	};
	word pitch_coding;                              // 0x1468  k_pitch_...
	word unknown_146a;
	union { int weight_in_bits; float weight_in; }; // 0x146c  factor of the weighting filter's zeros, s_wmav_speech_mode::weight_in
	union { int weight_out_bits; float weight_out; }; // 0x1470  and of its poles
	word parts;                         // 0x1474
	word unknown_1476;
	float residual_before[80];          // 0x1478  residual, half a frame in front of it
	float plain_residual[240];          // 0x15b8
	word part_samples[8];               // 0x1978  samples of each part
	int warp;                           // 0x1988  1 = shift the residual to an even pitch first
	float signal_to_noise;              // 0x198c  dB
	int epoch_is_new;                   // 0x1990  1 = the epoch does not follow from the last frame
	word window_width;                  // 0x1994  width of the window around an epoch
	word epoch;                         // 0x1996  place of the first pulse, or window, of the frame
	byte packet[k_wmav_superframe_bytes]; // 0x1998
	int packet_read;                    // 0x2d20
	int packet_written;                 // 0x2d24  both in bits; with `packet` they are an s_wmav_packet
	word part_pulses[8];                // 0x2d28  pulses of each part
	word search_width;                  // 0x2d38  s_wmav_speech_mode::search_width
	word unknown_2d3a;
	float lags[170];                    // 0x2d3c  pitch lag at each sample, and a little after the frame
	float work[k_work_unused + k_most_frame_samples]; // 0x2fe4  areas of search_code_frame, k_work_...
	short mode_code;                    // 0x3fa4  code of the mode
	word mode_code_width;               // 0x3fa6  its length
} s_wmav_search;
CHECK_SIZE(s_wmav_search, 0x3fa8);

typedef struct s_wmav_speech_mode // 0x24 bytes: how the encoder's modes code the excitation
{
	word parts;         // 0x0  parts of a frame
	word pitch_coding;  // 0x2  k_pitch_...
	word type;          // 0x4  k_class_... it is made for
	word field_6;       // 0x6  0 to 5, 7 or 0xffff; the search copies it, but does not use it
	word code_book;     // 0x8  k_code_...
	word pulses;        // 0xa  of each part
	int measure_noise;  // 0xc  1 = work out s_wmav_search::signal_to_noise
	int weight_in;      // 0x10  bits of a float, factor of the weighting filter's zeros
	int weight_out;     // 0x14  and of its poles
	word search_width;  // 0x18  how much effort pulse_code_search makes
	short warp;         // 0x1a  s_wmav_search::warp
	int bits;           // 0x1c  of a frame, without the code of the mode
	word number;        // 0x20  its place in the mode tree, 0xffff none
	word unknown_22;
} s_wmav_speech_mode;
CHECK_SIZE(s_wmav_speech_mode, 0x24);

typedef struct s_wmav_decoder_mode // 0x10 bytes: the same, for the decoder
{
	word number;        // 0x0  number of the mode
	word parts;         // 0x2  parts of a frame
	word pitch_coding;  // 0x4  k_pitch_...
	word code_bits;     // 0x6  bits of a part
	word gain_bits;     // 0x8
	word type;          // 0xa  k_class_...
	word code_book;     // 0xc  k_code_...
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

typedef struct s_wmav_packet    // 0x1390 bytes: bits that are put together, of a frame (s_wmav_search) or of a superframe (s_wmav_encoder)
{
	byte data[k_wmav_superframe_bytes];   // 0x0
	int read;                           // 0x1388  how many bits were read
	int bits;                           // 0x138c  how many bits were written
} s_wmav_packet;
CHECK_SIZE(s_wmav_packet, 0x1390);

typedef struct s_wmav_encoder   // 0xc468 bytes: state of the encoder
{
	dword samples_per_second;               // 0x0
	dword bytes_per_second;                 // 0x4
	word channels;                          // 0x8
	word packet_size;                       // 0xa  bytes
	word sample_bytes;                      // 0xc  bytes of a sample, always 2
	word frame_samples;                     // 0xe  samples of a frame
	word superframe_frames;                 // 0x10  frames of a superframe
	word packet_superframes;                // 0x12  superframes of a packet
	word frame_parts;                       // 0x14  parts of a frame for which the pitch is analyzed
	word buffer_packets;                    // 0x16  s_wmav_format::buffer_packets
	word lookahead_packets;                 // 0x18  the same as buffer_packets
	byte unknown_1a[2];
	dword lookahead_samples;                // 0x1c  samples that must be there after the packet before it is coded
	int mode;                               // 0x20  k_wmav_speech_only, or a mode with music
	word state;                             // 0x24  k_encoder_...
	byte unknown_26[2];
	int ready;                              // 0x28  speech_encoder_set_up was called
	int wants_output;                       // 0x2c  the caller wants the samples back
	dword calls;                            // 0x30  packets written, up to 0xffffffff; nothing reads it
	int packets;                            // 0x34  packets written, up to 0x7fff; nothing reads it
	int input_position;                     // 0x38  where the next superframe begins in the input
	int output_position;                    // 0x3c  and in the output
	dword buffer_size;                      // 0x40  bytes
	byte *buffer;                           // 0x44  coded superframes that are not in a packet yet, as bits
	int buffer_bits;                        // 0x48  how many bits are in it
	int header_bits;                        // 0x4c  bits of a packet's header
	int packet_number_width;                // 0x50  bits of the packet's number, 4
	word packet_number;                     // 0x54  of the next packet
	byte unknown_56[2];
	int superframe_count_width;             // 0x58  bits of the count of superframes
	int joint_lsf_width;                    // 0x5c  bits of the flag for joint lsf, 1
	int end_bit_width;                      // 0x60  bits of the flag for padding after a superframe, 1
	int left_bits_width;                    // 0x64  bits of the count of left over bits
	int left_bits;                          // 0x68  bits of the last superframe that did not fit into the packet
	int left_size;                          // 0x6c  bytes of left_buffer
	byte *left_buffer;                      // 0x70  where they wait for the next packet
	int left_samples;                       // 0x74  samples of the superframe that they belong to; nothing reads it
	int superframe_bits[k_wmav_most_superframes]; // 0x78  first bit of each superframe in the buffer, -1 none
	int superframe_samples[k_wmav_most_superframes]; // 0x1978  samples that count in each of them
	int superframe_count;                   // 0x3278  how many there were before the last one was added
	int coded_bits;                         // 0x327c  bits of `coded`
	byte coded[k_wmav_superframe_bytes];      // 0x3280  the superframe just coded; with the two below it an s_wmav_packet
	int coded_read;                         // 0x4608
	int coded_written;                      // 0x460c  both in bits
	s_wmav_superframe *superframes;         // 0x4610  planned_superframes of the input's superframes; [-1] is the last of the packet before
	int planned_superframes;                // 0x4614  superframes that begin in the packet or in the lookahead
	int ready_superframes;                  // 0x4618  those of them that begin in the packet: these are coded now
	word time_stamp_capacity;               // 0x461c  places of time_stamps
	byte unknown_461e[2];
	int packet_samples;                     // 0x4620  samples of a packet
	int speech_started;                     // 0x4624  0 = the superframe before was music, so the filters need a start
	int music_buffer_bytes;                 // 0x4628  bytes of the music encoder's own buffer that count as full
	int most_music_buffer_bytes;            // 0x462c  the most that music_buffer_bytes may be
	int speech_position;                    // 0x4630  where the current superframe begins in the output
	void *field_4634;                       // 0x4634  nothing allocates it or the unnamed ones up to 0x4668; those are freed only if
	                                        //         the mode has music
	void *unused_lookahead_values;          // 0x4638  allocated, never used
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
	int first_type;                         // 0x4670  k_superframe_..., what counts as the superframe before the first one
	byte unknown_4674[0x50];
	s_wmav_rate_control *rate_control;      // 0x46c4
	s_wmav_mode_choice mode_choices[3];     // 0x46c8  one per frame
	void *unused_frame_values;              // 0x4704  allocated, never used
	dword *most_frame_bits;                 // 0x4708  most bits for each frame of the superframe
	dword *frame_bits;                      // 0x470c  bits wanted for each frame
	int *frame_bit_limits;                  // 0x4710  bits that each frame must not exceed
	byte unknown_4714[0x10];
	int silence_at_music_level;             // 0x4724  1 = silence has the music_level of its s_wmav_mode_set; only in k_wmav_music_mode_2
	int unvoiced_at_music_level;            // 0x4728  the same for unvoiced speech
	float enough_signal_to_noise;           // 0x472c  dB with which no richer mode is tried
	int is_tight;                           // 0x4730  1 = the buffer is nearly full: only modes within frame_bit_limits may be used
	float speech_share;                     // 0x4734  share of speech in what is planned, for the music encoder
	dword input_size;                       // 0x4738  samples of each input buffer, with the history in front
	dword input_count;                      // 0x473c  samples that are in the input, without the history
	int input_end;                          // 0x4740  sample after the last one of an input that has ended; before that input_size
	int history;                            // 0x4744  samples kept in front of the input
	short *raw_input_buffer;                // 0x4748  the input as it came
	short *raw_input;                       // 0x474c  raw_input_buffer + history
	short *input_buffer;                    // 0x4750
	short *input;                           // 0x4754  input_buffer + history; faded where music and speech meet
	int filtered_size;                      // 0x4758  samples
	float *filtered_buffer;                 // 0x475c  the input after the high-pass filter
	float *filtered;                        // 0x4760  filtered_buffer + history
	float high_pass_state[7];               // 0x4764  of that filter
	int part_samples;                       // 0x4780  samples of a part, for the analysis
	void *unused_part_values;               // 0x4784  allocated, never used
	word filter_order;                      // 0x4788  order of the linear prediction, 10 or 16
	word order;                             // 0x478a  the same
	dword window_size;                      // 0x478c  samples
	float lag_window_bandwidth;             // 0x4790  Hz
	float lag_window[17];                   // 0x4794
	float window[0x400];                    // 0x47d8  a Hamming window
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
	int part_analysis_count;                // 0x5934  how many these are
	int max_lag;                            // 0x5938  samples
	int min_lag;                            // 0x593c  samples
	float last_part_pitch;                  // 0x5940  samples
	float last_part_correlation;            // 0x5944
	float average_pitches[5];               // 0x5948  [1] to [4]: the last clear pitches, [0]: their mean
	float last_frame_pitch;                 // 0x595c  samples, 0: none
	float *frame_pitches;                   // 0x5960  pitch of each frame, samples
	byte unknown_5964[4];
	float *frame_correlations;              // 0x5968  correlation of each frame at its pitch
	byte *part_types;                       // 0x596c  k_class_... of old and new parts; only kept in k_wmav_music_mode_2, never read
	int *frame_types;                       // 0x5970  class of each frame
	int last_frame_type;                    // 0x5974  k_class_...
	int last_part_type;                     // 0x5978  k_class_...
	int voiced_count;                       // 0x597c  voiced parts in a row in front of the current one (part_smooth_class)
	int silence_count;                      // 0x5980  silent parts in a row
	int pitched_count;                      // 0x5984  parts with a pitch, voiced or transition, in a row in front of the current one
	float *part_energies;                   // 0x5988  dB, the same for the energies
	float last_part_energy;                 // 0x598c  dB
	byte unknown_5990[4];
	int history_samples;                    // 0x5994  max_lag + k_lag_margin
	s_wmav_memory memory[1];                // 0x5998  state of the excitation search
	s_wmav_search *searches;                // 0x7150  one, or four at 8000 Hz
	s_wmav_bits *mode_bits;                 // 0x7154  by mode
	int output_size;                        // 0x7158  floats of output_buffer
	float *output_buffer;                   // 0x715c  the coded speech as the decoder will have it
	float *output;                          // 0x7160  the start of the packet in it; in front of it is what the filters need
	int post_filter_enabled;                // 0x7164
	int post_filter_tilt;                   // 0x7168
	word post_filter_shape;                 // 0x716c
	byte post_filter_high_pass;             // 0x716e
	byte unknown_716f[1];
	int post_filter_by_part;                // 0x7170
	word post_filter_step_samples;          // 0x7174
	word post_filter_steps;                 // 0x7176  steps of a frame
	float post_filter_step_share;           // 0x7178  1 / post_filter_steps
	float post_filter_unused;               // 0x717c  12700 / samples_per_second; given to the post filter, which does not use it
	word post_filter_overlap_left;          // 0x7180  samples of the post filter's overlap that are left
	byte unknown_7182[2];
	s_wmav_encoder_functions music;         // 0x7184
	void *music_encoder;                    // 0x719c
	int music_buffer_size;                  // 0x71a0  bytes of the music encoder's own buffer
	word unused_music_value_count;          // 0x71a4  of unused_music_values, from the music encoder
	byte unknown_71a6[2];
	int field_71a8;                         // 0x71a8  set to 0; nothing reads it
	word music_overlap;                     // 0x71ac  samples in which music fades to speech
	word unused_music_samples;              // 0x71ae  the same as music_samples; not used
	float music_end[0x800];                 // 0x71b0  end of the music
	int field_91b0[32];                     // 0x91b0  cleared; nothing reads them
	void *unused_music_values;              // 0x9230  allocated, never used
	byte unknown_9234[0x10];
	dword superframe_length;                // 0x9244  samples of a superframe
	int music_samples;                      // 0x9248  samples of a superframe of music
	int music_superframe_blocks;            // 0x924c  blocks of a superframe of music
	byte unknown_9250[4];
	void *forward_fft;                      // 0x9254  fourier_transform_real
	void *inverse_fft;                      // 0x9258  fourier_inverse_real
	s_wmav_time_stamp *time_stamps;         // 0x925c  times that the caller gave for its input; [-1] is the last one before the packet
	word time_stamp_count;                  // 0x9260
	byte unknown_9262[6];
	int64 superframe_times[k_wmav_most_superframes]; // 0x9268  time of each superframe in the buffer, in units of 100 ns
} s_wmav_encoder;
CHECK_SIZE(s_wmav_encoder, 0xc468);

typedef struct s_wmav_decoder   // 0xfc8 bytes: state of the decoder
{
	dword samples_per_second;           // 0x0
	word channels;                      // 0x4  always 1
	word packet_size;                   // 0x6  bytes
	word sample_bytes;                  // 0x8  bytes of a sample, 2
	word frame_samples;                 // 0xa  samples of a frame
	word superframe_frames;             // 0xc  frames of a superframe
	word buffer_packets;                // 0xe  s_wmav_format::buffer_packets
	dword field_10;                     // 0x10  s_wmav_format::field_24, not used
	int with_music;                     // 0x14  k_wmav_flag_music
	int unused_packet_size;             // 0x18  a copy of packet_size, not used
	int field_1c;                       // 0x1c  always 0
	int field_20;                       // 0x20  always 0
	int field_24;                       // 0x24  always 0
	int state;                          // 0x28  k_decoder_...
	int next_step;                      // 0x2c  k_step_...: what comes next in the packet
	int music;                          // 0x30  1 = the current superframe is music
	int ready;                          // 0x34  1 = speech_decoder_set_up is done
	int next_packet_lost;               // 0x38  treat the next packet as if one were missing in front; never set
	int was_reset;                      // 0x3c  1 = a packet was missing in front of this one, so the decoder began anew
	int in_sequence;                    // 0x40  no packet is missing in front of this one
	int music_begin_pending;            // 0x44  music has begun, but the packet ended before a superframe of it was decoded
	int first_kind_pending;             // 0x48  nothing was decoded since the start; the kind of the first superframe will decide after_speech
	int after_loss;                     // 0x4c  1 = the decoder began in the middle of the stream, after a loss or a jump
	dword packets;                      // 0x50  packets begun; nothing reads it
	int superframes;                    // 0x54  superframes that begin in the packets so far and are not decoded yet
	int old_superframes;                // 0x58  those of them that began before this packet
	int music_flush;                    // 0x5c  1 = the bits left over from the packet before are music and come first; the new packet waits
	dword next_bits;                    // 0x60  the first bits of the packet that waits
	dword next_bit_count;               // 0x64  how many these are
	s_wmav_stream stream;               // 0x68
	void *superframe_data;              // 0x8c  the bits of the current superframe, collected from one or more packets
	dword superframe_size;              // 0x90  bytes of room there
	int superframe_bits;                // 0x94  how many bits were collected
	int superframe_position;            // 0x98  how many of them were read
	word packet_number_width;           // 0x9c  bits of the packet's number, 4
	word packet_number;                 // 0x9e  the number that the packet should have
	short received_packet_number;       // 0xa0  the number that it has
	word superframe_count_width;        // 0xa2  bits of the count of superframes, 6
	int packet_superframes;             // 0xa4  superframes that begin in the packet
	word left_bits_width;               // 0xa8  bits of the count of left over bits
	byte unknown_aa[2];
	dword left_bits;                    // 0xac  bits at the start of the packet that belong to the superframe before
	word joint_lsf_width;               // 0xb0  bits of the flag for joint_lsf, 1
	byte unknown_b2[2];
	int joint_lsf;                      // 0xb4  the frames of a superframe share their line spectral frequencies
	dword bits_used;                    // 0xb8  of the packet so far
	dword skip_bits;                    // 0xbc  bits to skip in this and the next packets, because their superframe began in a lost one
	int after_speech;                   // 0xc0  1 = the last samples handed out were speech
	int music_begins;                   // 0xc4  1 = music begins with the current superframe
	dword is_last_music;                // 0xc8  1 = speech comes after this superframe
	word music_length_width;            // 0xcc  bits of the number for music_length
	word music_length;                  // 0xce  samples of the last superframe of music that count; 0: all
	word parts;                         // 0xd0  parts of a frame
	word part_samples;                  // 0xd2  samples of a part
	word type;                          // 0xd4  k_class_... of the frame
	word last_type;                     // 0xd6  k_class_... of the last frame
	short frame;                        // 0xd8  number of the frame in the superframe
	short mode_tree[25];                // 0xda  by code: number of the mode, -1 none
	word order;                         // 0x10c
	byte unknown_10e[2];
	float **unused_filters;             // 0x110  allocated, never used
	float **lsfs;                       // 0x114  one per frame
	float last_superframe_lsf[16];      // 0x118  lsf of the last frame of the superframe before
	float last_lsf[16];                 // 0x158  lsf of the last frame
	float *lsf;                         // 0x198  lsf of the frame, in lsfs
	word joint_lsf_bits;                // 0x19c  bits of the lsf of a superframe
	word single_lsf_bits;               // 0x19e  of one frame
	word prediction_kind;               // 0x1a0
	word mean_kind;                     // 0x1a2
	int max_lag;                        // 0x1a4  samples
	int min_lag;                        // 0x1a8  samples
	short pitch;                        // 0x1ac  of the frame, samples
	word last_pitch;                    // 0x1ae  of the last frame, 0: none
	word pitch_width;                   // 0x1b0  bits of a frame's pitch
	word lag_width;                     // 0x1b2  bits of the lag of the first part
	word lag_difference_width;          // 0x1b4  bits of the difference that the other parts have
	word part_pitches[8];               // 0x1b6  pitch of each part
	word half_pitches[2];               // 0x1c6  pitch of each half
	short first_lag;                    // 0x1ca  samples: the lag of code 0
	short quarter_lags_end;             // 0x1cc  below it a code stands for a quarter of a sample
	short half_lags_end;                // 0x1ce  below it for half a sample, from it on for a whole one
	short last_lag;                     // 0x1d0  samples
	short lag_codes;                    // 0x1d2  how many codes of lags there are
	word lag_difference_range;          // 0x1d4  how many differences there are
	short lowest_lag;                   // 0x1d6  the lowest difference to the lag before
	short highest_lag;                  // 0x1d8  the highest one
	byte unknown_1da[2];
	float *excitation_history;          // 0x1dc
	int history_samples;                // 0x1e0  samples of excitation_history
	word pitch_coding;                  // 0x1e4  k_pitch_...
	word code_book;                     // 0x1e6  k_code_...
	word pulses;                        // 0x1e8  pulses of a part
	short epoch;                        // 0x1ea  middle of the first window
	short epoch_in_second_half;         // 0x1ec  1 = the epoch was coded with 8 bits
	word window_width;                  // 0x1ee  samples of a window
	word first_window_count;            // 0x1f0  windows in the first half of the frame
	word second_window_count;           // 0x1f2  and in the second half
	short first_window_start;           // 0x1f4  first sample of the first window in the first half, k_no_epoch: none
	short second_window_start;          // 0x1f6  the same for the second half, counted from its start
	word first_half_empty;              // 0x1f8  1 = first_window_count is 0
	word seed;                          // 0x1fa  state of the random numbers
	float gain_factors[k_gain_factors]; // 0x1fc  as in s_wmav_memory
	float output_history[16];           // 0x21c  end of the decoded speech
	float *output_buffer;               // 0x25c
	float *output;                      // 0x260  the start of the superframe in it; in front of it is what the filters need
	int output_size;                    // 0x264  floats of output_buffer
	int superframe_ready;               // 0x268  1 = superframe_data has a whole superframe
	dword speech_count;                 // 0x26c  samples of decoded speech in `output`
	int speech_read;                    // 0x270  how many of them were handed out
	short *samples;                     // 0x274  decoded music
	int sample_capacity;                // 0x278  samples of room there
	int sample_read;                    // 0x27c  how many of them were handed out
	int sample_count;                   // 0x280  samples of music there
	int post_filter_enabled;            // 0x284
	word post_filter_shape;             // 0x288
	byte unknown_28a[2];
	int post_filter_by_part;            // 0x28c
	word post_filter_steps;             // 0x290  steps of a frame
	word post_filter_step_samples;      // 0x292
	float post_filter_step_share;       // 0x294  1 / post_filter_steps
	word post_filter_overlap_left;      // 0x298  samples of the post filter's overlap that are left
	word post_filter_mode;              // 0x29a  k_post_filter_...
	word last_post_filter_mode;         // 0x29c
	word unknown_29e;
	dword post_filter[k_post_filter_state]; // 0x2a0  memory of the post filter, floats
	float post_filter_unused;           // 0xebc  given to the post filter, which does not use it
	byte post_filter_high_pass;         // 0xec0
	byte unknown_ec1[3];
	int post_filter_tilt;               // 0xec4
	int blend_blocks;                   // 0xec8  blocks of the fade from speech to music that are done
	float blend_weight;                 // 0xecc  share of the music in the next sample of the fade
	int is_blending;                    // 0xed0  1 = the fade goes on
	float blend_histories[32];          // 0xed4  of the two filters in the fade, k_most_order each
	short *music_tail;                  // 0xf54  in `samples`: the music after its end, for the fade to speech
	word music_tail_count;              // 0xf58  samples of it
	byte unknown_f5a[2];
	void *music_decoder;                // 0xf5c
	int field_f60;                      // 0xf60  only for the music decoder, which gets their addresses
	int field_f64;                      // 0xf64
	int music_frame_samples;            // 0xf68  samples of a frame of music
	int music_samples;                  // 0xf6c  samples of the superframe of music that was decoded
	int unknown_f70;
	void *forward_fft;                  // 0xf74  fourier_transform_real
	void *inverse_fft;                  // 0xf78  fourier_inverse_real
	int unknown_f7c;
	int64 time;                         // 0xf80  of the sample from which samples_since_time counts, in units of 100 ns
	int64 packet_time;                  // 0xf88  of the packet, in units of 100 ns
	int64 samples_since_time;           // 0xf90  samples handed out since `time`; negative: `time` is still to come
	int begins_inside;                  // 0xf98  1 = the packet begins within a superframe
	int time_pending;                   // 0xf9c  1 = packet_time counts from the next superframe on
	int has_packet_time;                // 0xfa0  1 = the caller gave a time for the packet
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
