// The speech codec "wmav", Windows Media Audio Voice (encoder, decoder, rate control): formats, tables and states shared by its C sources.
//
// The words. A superframe can span packets. A speech superframe has three frames of 160 samples at any sample rate. A frame has one,
// two, four or eight parts of equal length. speech_format.c finds the row of a format in the tables. A superframe is speech or music.
// Only speech works here. The tables of functions for encoding and decoding music are empty.
// Speech is coded as an excitation that goes through a filter with poles (the synthesis filter). The filter comes from linear prediction,
// which guesses each sample from the ones before it; what it misses is the residual, and the excitation stands in for that. The filter travels
// as line spectral frequencies (lsf), one set for each frame, or one joint code for a superframe; between frames it is interpolated. Each part
// gets noise or a few pulses from a code book (k_code_...), with a gain. A part with pitch also adds the old excitation a pitch lag
// ago (the adaptive code, "pitch part") with its own gain. A pitch, or a lag, is a number of samples.
// A frame's mode says how its bits are spent: parts, pitch coding, code book, pulses. The encoder first gives each part and frame a class
// (k_class_...), then the rate control decides how many bits the frame may have, then the search tries one or more modes.
// For voice mail encoder_pick_mode takes the cheapest mode above a quality threshold, or the best if none passes. Other formats can
// take the first or last mode tried. An epoch is the place of a pitch pulse. The window mode looks for pulses near epochs and also
// codes an extra pulse. A half frame without a window gets two pulses before the extra one.
// The encoder needs samples after the packet that it codes, the lookahead.
// For modes with one pitch for the frame the encoder can shift the residual a little ("warp"), until its pitch follows a straight line.
// The search compares the speech after a weighting filter, so that errors count less where the speech itself hides them. The optional
// post filter can raise formants (spectral peaks) and pitch harmonics. Tilt is the slope of a spectrum from low to high frequencies.
// Begin with speech_encoder_create and speech_encoder_encode, or with speech_decoder_create and speech_decoder_decode.
#pragma once
#include "layout_checks.h"
#include "speech_codec_values.h"          // k_wmav_fail and what else the voice engine has to know
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef __int64 int64;
typedef long HRESULT;

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// results
#define k_wmav_ok 0

#define k_wmav_bad_argument ((HRESULT)0x80070057)
#define k_wmav_no_memory ((HRESULT)0x8007000e)
#define k_wmav_bad_format ((HRESULT)0x80040000)
#define k_wmav_lost ((HRESULT)0x80040002)                 // the bits make no sense: the decoder starts over

#define k_wmav_unexpected ((HRESULT)0x80010004)           // a case that the encoder is not made for

#define k_wmav_tag 10                                     // s_wmav_format::tag
#define k_wmav_music_mode_0 0                             // s_wmav_format::mode beside k_wmav_speech_only: these three are for speech and music
#define k_wmav_music_mode_4 4
#define k_wmav_music_mode_2 2                             // only here the encoder keeps the classes of old parts, and silence and unvoiced
                                                          // speech have the music_level of their s_wmav_mode_set
#define k_wmav_most_superframes 0x640                     // that the encoder's buffer holds
#define k_time_units_per_second 10000000                  // times are in units of 100 ns
#define k_short_samples_width 12                          // bits of the count of samples of a superframe that is not full
// s_wmav_superframe::short_samples when there is no such count
#define k_superframe_full (-1)
#define k_superframe_to_come (-2)                         // the next one in the list, which is not cut out yet
#define k_no_music_offset (-1)                            // s_wmav_superframe::music_offset without music
#define k_wmav_superframe_bytes 0x1388                    // room for the bits of a superframe of speech, in bytes

// s_wmav_format::flags: single flags, and where the flags and the numbers between them are
#define k_wmav_by_part_bit 1
#define k_wmav_shape_bit 2                                // 4 bits: s_wmav_postfilter::shape
#define k_wmav_tilt_bit 6
#define k_wmav_high_pass_bit 7                            // 4 bits: s_wmav_postfilter::high_pass
#define k_wmav_music_bit 11
#define k_wmav_order_16_bit 12
#define k_wmav_prediction_bit 13                          // s_wmav_analysis::prediction_kind
#define k_wmav_mean_bit 14                                // s_wmav_analysis::mean_kind
#define k_wmav_buffer_bit 15                              // 4 bits: s_wmav_format::buffer_packets
#define k_wmav_20_bit 20
#define k_wmav_step_bit 21                                // 3 bits: s_wmav_postfilter::step_code, the flags k_wmav_flag_step_...
#define k_wmav_flag_post_filter 1
#define k_wmav_flag_by_part 2                             // the post filter changes from part to part, else in the steps below
#define k_wmav_flag_tilt 0x40                             // the tilt is taken out of the post filter
#define k_wmav_flag_music 0x800
#define k_wmav_flag_order_16 0x1000                       // linear prediction of order 16, else 10
#define k_wmav_flag_music_options 0x80000                 // s_wmav_format::music_options is valid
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
#define k_mode_tree_depth 8                               // most steps through g_mode_code_tree (bits_get_tree_code): so many lengths a code can have
#define k_mode_tree_entries (3 * k_mode_tree_depth + 1)   // three codes of each length, and four of the longest
#define k_music_length_unit 32                            // samples: in these the length of the last superframe of music is coded
#define k_set_modes 12                                    // places of a list of modes, s_wmav_mode_set
#define k_no_mode (-1)                                    // in a list of modes

#define k_silent_part_energy 30.0                         // dB; with silence_at_music_level a silent frame below it in all parts gets the cheapest mode
#define k_pitch_candidates 5                              // pitch lags that the encoder looks at for each part

#define k_work_speech 0                                   // s_wmav_search::work: where its areas begin. This one and the next have the
                                                          // filter's order in front of the frame
#define k_work_target 352                                 // the weighted speech
#define k_work_pitch_gains 176                            // gains of the parts
#define k_work_code_gains 184
#define k_work_new_part 192                               // what comes new to the excitation, with its gain
#define k_work_pitch_part 528                             // the part from the old excitation, with its gain
#define k_work_code 688                                   // the code vector, at first as it was found, in the end with its gain
#define k_work_unused 848                                 // is only cleared

// mode of the post filter, from the code book
#define k_post_filter_silence 0                           // only the loudness and the high-pass filter
#define k_post_filter_noise 1                             // the formants too
#define k_post_filter_pitch 2                             // the harmonics of the pitch too
#define k_post_filter_music 3                             // the formants, for the music after speech
#define k_post_filter_state 0x307                         // floats of the post filter's memory
#define k_post_filter_high_pass 0x261                     // where the memory of its high-pass filter begins,
#define k_post_filter_high_pass_size 6                    // and how many floats it has
#define k_prime_block 80                                  // samples that the post filter takes at once where speech follows music

#define k_most_order 16                                   // of the linear prediction
#define k_most_frame_samples 160
#define k_residual_overrun 10             // samples after a frame up to which its shifted residual can reach
#define k_most_superframe_frames 3                        // all formats have that many
#define k_most_frame_parts 8
#define k_most_mode_choices 3                             // modes that are tried for a frame
#define k_most_counted_parts 500                          // parts of one class in a row: a counter stops there
#define k_high_pass_order 4                               // of the filter that takes the lowest frequencies out of the input
#define k_most_window 0x400                               // samples of the window of the linear prediction
#define k_residual_margin 80                              // samples in front of the frame and after it for which there is a residual
#define k_most_history 416                                // the longest old excitation, at 22050 Hz
#define k_most_windows 11                                 // windows of a frame, k_code_windows
#define k_half_frame 80                                   // samples; the windows are only used at 8000 Hz
// Places for the extra pulse of a half frame, see LIST_EXTRA_PLACES:
#define k_most_extra_places 32                            // in a first half with a window,
#define k_extra_places_after 8                            // in the second half after such a one,
#define k_extra_places_alone 16                           // and in each half if the first one has no window
#define k_pair_codes 512                                  // pairs of pulses that a half without a window can have, both signs counted
#define k_sign_of_2_pulses 0x200                          // turns such a pair around
#define k_gain_factors 8                                  // gain factors of code vectors that are remembered, one for each eighth of a frame
#define k_most_pitch_gain 1.36f                           // of the pitch part
#define k_lowest_float (-3.402823466e+38f)                // to begin a search for the largest value
#define k_short_pitch 32                                  // samples; the windows are narrow up to this pitch of the shorter half
#define k_narrow_window 16                                // samples; four pulses
#define k_wide_window 24                                  // three pulses
// the pulses of a window, one for each track, and the bits of the place that a pulse has in its track: 8 places in a wide one, 4 in a narrow one
#define k_wide_pulses 3
#define k_wide_place_bits 3
#define k_narrow_pulses 4
#define k_narrow_place_bits 2
#define k_noise_seeds 0xffff                              // the seed of the noise goes through these
#define k_noise_places 256                                // where a piece of g_noise for unvoiced speech may begin
#define k_silence_gains 256                               // entries of the tables of gains
#define k_unvoiced_gains 64
#define k_gain_pairs 128                                  // pitch part and code vector of speech with pulses
#define k_epoch_codes 0x5e
#define k_short_epoch_codes 54                            // epochs with a code of 6 bits; those in the second half of the frame have 2 more
#define k_least_gain_factor 0.05f                         // the gains of k_gain_factors are kept within these limits
#define k_most_gain_factor 5.0f
#define k_longest_lag_seconds 0.0185                      // pitch lags of the codec
#define k_shortest_lag_seconds 0.0025
#define k_quarter_lags_end 50.0f                          // below it a lag is coded in quarters of a sample; in 128ths of the range of lags
#define k_half_lags_end 88.0f                             // below it in halves, from it on in whole samples
#define k_lag_difference_codes 32                         // for the difference of a lag from the one before, for each whole 128 samples of the range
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
	word tag;                   // 0xc  k_wmav_tag; speech_encoder_init_format does not set it
	word sample_bytes;          // 0xe  bytes of a sample, always 2
	word frame_samples;         // 0x10  samples of a frame, 160 in all formats
	word superframe_frames;     // 0x12  frames of a superframe, 3 in all formats
	word packet_superframes;    // 0x14  superframes of a packet
	word frame_parts;           // 0x16  parts of a frame for which the encoder analyzes the pitch
	word buffer_packets;        // 0x18  packets for saving bits, 1 through most_buffer_packets. The decoder takes bits 15 to 18 of flags
	word pad_1a;
	dword lookahead_samples;    // 0x1c  samples needed after a packet, calculated from the rate's most_lookahead_packets
	word lookahead_packets;     // 0x20  the same as buffer_packets, used to size buffers
	word pad_22;
	dword field_24;             // 0x24  always 0; a decoder keeps a copy, which nothing reads
	int mode;                   // 0x28  only k_wmav_speech_only passes speech_check_config. Modes 0, 2 and 4 allow music
	dword decoder_buffer_bits;  // 0x2c  how many bits the decoder's buffer must hold (speech_decoder_buffer_bits)
	word music_options;         // 0x30  for the music decoder, as s_stream::options in wmadec_lib.h; it becomes 16 without k_wmav_flag_music_options
	word pad_32;
	dword flags;                // 0x34  k_wmav_flag_... and the fields at k_wmav_..._bit
	dword mode_tree[2];         // 0x38  three bits per mode for 17 modes. A value n means a code of 2(n + 1) bits
} s_wmav_format;
CHECK_SIZE(s_wmav_format, 0x40);

typedef struct s_wmav_layout    // 0x10 bytes: how a superframe is divided
{
	word frame_samples;         // 0x0
	word superframe_frames;     // 0x2
	word packet_superframes;    // 0x4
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
	word mean_kind;             // 0xc  which of the two means of its order the line spectral frequencies have, g_lsf_means
	word prediction_kind;       // 0xe  which table predicts the line spectral frequencies
} s_wmav_analysis;
CHECK_SIZE(s_wmav_analysis, 0x10);

typedef struct s_wmav_rate      // 0x20 bytes: one bit rate
{
	dword bits_per_second;              // 0x0
	word packet_size;                   // 0x4  bytes
	word most_buffer_packets;           // 0x6  the largest s_wmav_format::buffer_packets
	dword field_8;                      // 0x8  no code here reads this entry in the rate table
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
	word channels;              // 0x4  speech_check_config looks for the requested channel count here
	word count;                 // 0x6  rows of `rates`
	const s_wmav_rate *rates;   // 0x8
} s_wmav_rates;
CHECK_SIZE(s_wmav_rates, 0xc);

typedef struct s_wmav_postfilter // 0x1c bytes: the settings of the post filter for one bit rate
{
	dword bits_per_second;  // 0x0
	int speech_only;        // 0x4  the row is for k_wmav_speech_only. A row with 0 matches any mode
	dword enabled;          // 0x8  1 = there is a post filter
	dword by_part;          // 0xc  another filter for each part, else for each of the equal steps that step_code says
	word shape;             // 0x10  row of g_post_filter_exponents and g_post_filter_divisors
	dword tilt;             // 0x14  1 = the tilt is taken out of the filter
	word high_pass;         // 0x18  the output's high-pass filter, 0 to 15, on if larger than 8
	word step_code;         // 0x1a  1, 2, 4: steps of an eighth, a quarter, half of a frame in which the filter fades over
} s_wmav_postfilter;
CHECK_SIZE(s_wmav_postfilter, 0x1c);

typedef struct s_wmav_mode_bits // 0x4 bytes: how long the code of a mode is
{
	word mode;      // 0x0  the code uses the row index as the mode number and ignores this field
	word length;    // 0x2  the code has 2 * (length + 1) bits, with length from 0 to 7
} s_wmav_mode_bits;
CHECK_SIZE(s_wmav_mode_bits, 0x4);

typedef struct s_wmav_mode_tree // 0x4c bytes: the lengths of the modes' codes for one bit rate
{
	dword bits_per_second;      // 0x0
	int speech_only;            // 0x4  the row is for k_wmav_speech_only. A row with 0 matches any mode
	s_wmav_mode_bits modes[k_tree_modes]; // 0x8  by number
} s_wmav_mode_tree;
CHECK_SIZE(s_wmav_mode_tree, 0x4c);

typedef struct s_wmav_superframe // 0x1c bytes: a superframe of the encoder
{
	byte type;              // 0x0  k_superframe_...
	int input_position;     // 0x4  first sample in the encoder's input
	int output_position;    // 0x8  first sample, counted from the start of the packet
	int samples;            // 0xc  samples it stands for
	int music_offset;       // 0x10  first sample of the music in it, or k_no_music_offset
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

typedef struct s_wmav_pitch_analysis       // 0x58 bytes: what the analysis of the parts keeps from part to part
{
	dword samples_per_second;   // 0x0
	word parts;                 // 0x4  parts of a frame
	word frame_samples;         // 0x6
	int mode;                   // 0x8  the encoder's; not used
	float *filtered;            // 0xc  low-pass filtered input
	int filtered_count;         // 0x10  samples of it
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
	int energy_index;           // 0x3c  the next one to be written
	int energies_seen;          // 0x40  parts so far, up to 1.5 seconds
	float speech_level;         // 0x44  dB, how loud speech is
	float noise_level;          // 0x48  dB, how loud the background is
	float *peaks;               // 0x4c  one for each lag, shared by all parts: s_wmav_part::peaks
	float *correlation;         // 0x50  likewise: s_wmav_part::values
	float *unused;              // 0x54  allocated, never used
} s_wmav_pitch_analysis;
CHECK_SIZE(s_wmav_pitch_analysis, 0x58);

typedef struct s_wmav_part   // 0x138 bytes: what the analysis finds out about one part of a frame
{
	int type;                   // 0x0  k_class_...
	float pitch;                // 0x4  samples
	float single_pitch;         // 0x8  pitch lag in samples. part_smooth_pitch tests shorter periods against it. The final choice goes unused
	float correlation;          // 0xc  at `pitch` as the search found it, 0 to 1
	float candidates[k_pitch_candidates]; // 0x10  pitch lags, in the order of the first, coarse search
	float candidate_values[k_pitch_candidates]; // 0x24  their correlations
	float costs[k_pitch_candidates]; // 0x38  of the candidates, for the pitch track
	float energy;               // 0x4c  dB
	float power;                // 0x50  mean square
	float zero_crossings;       // 0x54  how often the signal crosses its mean, as a share of the samples
	float peakiness;            // 0x58  root of the mean square over the mean magnitude: 1 for a flat signal
	int max_lag;                // 0x5c  limits of the pitch, in samples: this one is 15 ms
	int min_lag;                // 0x60  samples
	int step;                   // 0x64  the first search takes every step-th sample
	float *peaks;               // 0x68  buffers that all parts share: the peaks of `values`,
	float *values;              // 0x6c  the correlation at each lag
	float *unused;              // 0x70  buffer that all parts share; not used
	float residual_share;       // 0x74  the share of the energy that the linear prediction leaves
	float filter[k_most_order]; // 0x78  linear prediction
	float lsf[k_most_order];    // 0xb8  line spectral frequencies
	float reflections[k_most_order]; // 0xf8  reflection coefficients
} s_wmav_part;
CHECK_SIZE(s_wmav_part, 0x138);

typedef struct s_wmav_encoder_functions // 0x18 bytes: entries of a music encoder, all empty here
{
	void *(*create)(void);              // 0x0
	void *field_4;                      // 0x4  this one and the next two with numbers are never called
	HRESULT (*init)(void *encoder, dword samples_per_second, word channels, word sample_bytes, dword bytes_per_second,
		int *delay, int *blocks, int *music_buffer_size, word *unused_music_value_count);   // 0x8
	void *field_c;
	void *field_10;
	void (*free)(void *encoder);        // 0x14
} s_wmav_encoder_functions;
CHECK_SIZE(s_wmav_encoder_functions, 0x18);

typedef struct s_wmav_decoder_functions // 0x20 bytes: entries of a music decoder, all empty here
{
	void *(*create)(void);              // 0x0
	HRESULT (*init)(void *decoder, int, dword samples_per_second, word channels, dword bytes_per_second, word packet_size, int, int,
		word music_options, int flag_20, int, int *music_frame_samples); // 0x4  what the four without a name are for is not known
	HRESULT (*decode)(void *decoder, word *samples, int restart, int *done, short *skipped, int *field_f60, int *field_f64,
		byte **read, byte **data, int *left, int *size, dword *bits, int *field_18, dword *bit_count, int *field_1c, int is_last); // 0x8
	HRESULT (*get_pcm)(void *decoder, int music_samples, int *produced, short *samples, int room, int *unused, int *field_f60,
		int *field_f64);                // 0xc  `room` is in bytes
	HRESULT (*reset)(void *decoder);    // 0x10
	HRESULT (*restart)(void *decoder);  // 0x14
	HRESULT (*start_superframe)(void *decoder); // 0x18
	void (*free)(void *decoder);        // 0x1c
} s_wmav_decoder_functions;
CHECK_SIZE(s_wmav_decoder_functions, 0x20);

// How the post filter cuts a frame, from the flags of the format; `codec` is the encoder or the decoder.
#define CHOOSE_POST_FILTER_STEPS(codec) \
	if (format->flags & k_wmav_flag_step_20) \
	{ \
		codec->post_filter_step_samples = 20; \
		codec->post_filter_steps = 8; \
		codec->post_filter_step_share = 0.125f; \
	} \
	else if (format->flags & k_wmav_flag_step_40) \
	{ \
		codec->post_filter_step_samples = 40; \
		codec->post_filter_steps = 4; \
		codec->post_filter_step_share = 0.25f; \
	} \
	else if (format->flags & k_wmav_flag_step_80) \
	{ \
		codec->post_filter_step_samples = 80; \
		codec->post_filter_steps = 2; \
		codec->post_filter_step_share = 0.5f; \
	}

typedef struct s_wmav_stream    // 0x24 bytes: the bit stream of a packet
{
	byte *data;         // 0x0  the packet
	int size;           // 0x4  bytes
	byte *read;         // 0x8
	int left;           // 0xc  bytes that are left from `read` on
	dword bits;         // 0x10  the lowest bit_count bits are taken from the packet and not used yet
	dword bit_count;    // 0x14
	int field_18;       // 0x18  this one and the next: 0 at the start; only the music decoder gets their addresses
	int field_1c;       // 0x1c
	int is_last;        // 0x20  1 = no more data follows
} s_wmav_stream;
CHECK_SIZE(s_wmav_stream, 0x24);

typedef struct s_wmav_bits      // 8 bytes: what a speech mode costs
{
	dword bits;         // 0x0  of one frame, with the code of the mode
	word code_width;    // 0x4  bits of the code of the mode
	short code;         // 0x6  -1 for another sample rate. A mode at this rate without a number keeps its old entry
} s_wmav_bits;
CHECK_SIZE(s_wmav_bits, 0x8);

typedef struct s_wmav_mode_set  // 0x38 bytes: the modes a class of speech may use, cheapest first
{
	int level;          // 0x0  place in `modes` of the one that fits the bit rate on average
	int music_level;    // 0x4  the same for silence and unvoiced speech in streams with music, see silence_at_music_level
	int modes[k_set_modes]; // 0x8  k_no_mode: none
} s_wmav_mode_set;
CHECK_SIZE(s_wmav_mode_set, 0x38);

typedef struct s_wmav_rate_control // 0x13c bytes: how many bits speech may have now, see speech_rate_control.c
{
	int unknown_0;              // nothing uses it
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
	int silent_count;           // 0x50  silent parts among them that take silence_mode; nothing reads it
	int music_bits;             // 0x54  bits of a music superframe
	int music_count;            // 0x58  superframes of music among them
	s_wmav_mode_set sets[k_classes]; // 0x5c  by class: the modes for the bit rate
} s_wmav_rate_control;
CHECK_SIZE(s_wmav_rate_control, 0x13c);

typedef struct s_wmav_mode_choice // 0x14 bytes: modes to try for a frame
{
	word count;         // 0x0  number of modes to try for the frame
	word modes[k_most_mode_choices]; // 0x2  indices in g_encoder_modes, in trial order
	int tested[k_most_mode_choices]; // 0x8  by place in `modes`: the mode was tried
} s_wmav_mode_choice;
CHECK_SIZE(s_wmav_mode_choice, 0x14);

typedef struct s_wmav_memory    // 0x17b8 bytes: what the excitation search keeps from superframe to superframe
{
	float post_filter[k_post_filter_state]; // 0x0
	float output_history[k_most_order]; // 0xc1c  of the synthesis filter after the search
	float zeros_history[k_most_order]; // 0xc5c  weighting filter, zeros
	float poles_history[k_most_order]; // 0xc9c  weighting filter, poles
	float weighting_histories[3 * k_most_order]; // 0xcdc  a third for each of three filters: synthesis, zeros, poles
	float last_lsf[k_most_order];   // 0xd9c  line spectral frequencies of the last frame,
	float last_quantized_lsf[k_most_order]; // 0xddc  and as the decoder has them
	float gain_factors[k_gain_factors]; // 0xe1c  the last factors of the code vector's gain, newest first; they predict the next gain
	float last_residual[k_most_frame_samples]; // 0xe3c  of the last frame
	float input_history[k_most_order]; // 0x10bc  the last samples of the input, newest first: for the synthesis filter in search_warp_residual
	float residual_overrun[k_residual_overrun]; // 0x10fc  samples of the shifted residual after the frame
	float shift;                    // 0x1124  samples by which the shifted residual is late
	word shift_direction;           // 0x1128  -1 or 1: the way the pitch is changed, if the correlation is low, to make the shift smaller; 0: not
	word shift_start;               // 0x112a  samples of the next frame that residual_overrun has already
	float last_pitch;               // 0x112c  pitch at the end of the last frame, 0: none
	word last_type;                 // 0x1130  k_class_...
	word next_epoch;                // 0x1132  last pulse of the last frame, counted from the start of the next one; k_no_epoch
	float excitation[k_most_history]; // 0x1134  the end of the old excitation
	word seed;                      // 0x17b4  state of the random numbers
	word post_filter_mode;          // 0x17b6  k_post_filter_...
} s_wmav_memory;
CHECK_SIZE(s_wmav_memory, 0x17b8);

typedef struct s_wmav_packet    // 0x1390 bytes: bits that are put together, of a frame (s_wmav_search) or of a superframe (s_wmav_encoder)
{
	byte data[k_wmav_superframe_bytes];   // 0x0
	int read;                           // 0x1388  how many bits were read
	int bits;                           // 0x138c  how many bits were written
} s_wmav_packet;
CHECK_SIZE(s_wmav_packet, 0x1390);

typedef struct s_wmav_search    // 0x3fa8 bytes: one frame while its excitation is searched. Each mode tried has a copy (search_copy)
{
	word order;                         // 0x0
	dword samples_per_second;           // 0x4
	word frame_samples;                 // 0x8
	int history_samples;                // 0xc  samples of the old excitation that are kept
	int max_lag;                        // 0x10  samples
	int min_lag;                        // 0x14  samples
	word last_type;                     // 0x18  k_class_... of the frame before
	float last_pitch;                   // 0x1c  pitch at its end, 0: none
	float *output;                      // 0x20  the samples of the frame as the decoder will make them
	float *input;                       // 0x24  the samples to code, from the filtered input
	float *next_filter;                 // 0x28  filter of the frame itself, for the samples after it; those of the parts are in `filters`
	float correlation;                  // 0x2c  of the frame at its pitch
	float pitch;                        // 0x30  lag in samples
	word type;                          // 0x34  k_class_...
	float residual_overrun[k_residual_overrun]; // 0x38  samples of the shifted residual after the frame
	float input_history[k_most_order];  // 0x60  as in s_wmav_memory, and so are the next ones
	float shift;                        // 0xa0  samples by which the shifted residual is late
	word shift_direction;               // 0xa4  -1 or 1: the way the pitch is changed, if the correlation is low, to make the shift smaller; 0: not
	word shift_start;                   // 0xa6  samples of the next frame that residual_overrun has already
	float last_residual[k_most_frame_samples]; // 0xa8  of the frame before
	float zeros_history[k_most_order];  // 0x328  of the weighting filter over the target
	float poles_history[k_most_order];  // 0x368
	word post_filter_modes[k_most_frame_parts]; // 0x3a8  k_post_filter_..., one per part
	word next_epoch;                    // 0x3b8  last pulse of the frame before, counted from the start of this one; k_no_epoch
	float *last_quantized_lsf;          // 0x3bc  line spectral frequencies: as the decoder has them, the frame before,
	float *last_lsf;                    // 0x3c0  as they are, the frame before,
	float *quantized_lsf;               // 0x3c4  and this frame
	float *lsf;                         // 0x3c8  of this frame
	float weighting_histories[3 * k_most_order]; // 0x3cc  a third for each of three filters: synthesis, zeros, poles
	float *output_history;              // 0x48c  end of the coded speech before the frame, for the synthesis filter; lies in s_wmav_memory
	word seed;                          // 0x490  state of the random numbers
	float gain_factors[k_gain_factors]; // 0x494  the last factors of the code vector's gain, newest first
	word post_filter_mode;              // 0x4b4  k_post_filter_...
	s_wmav_bits *mode_bits;             // 0x4b8  s_wmav_encoder::mode_bits, by mode
	float excitation[k_most_history + k_most_frame_samples]; // 0x4bc  the old excitation, history_samples of it, then that of the frame
	float residual[k_most_frame_samples]; // 0xdbc  shifted so that the pitch runs evenly
	float filters[k_most_frame_parts][k_most_order]; // 0x103c  filter of each part, for the weighted target
	float quantized_filters[7][k_most_order]; // 0x123c  the same as the decoder will have it. The search uses eight rows for
	                                    //         modes with eight parts, the next field as the eighth. Only streams of 8000 Hz have
	                                    //         such modes, and their order is 10
	float eighth_quantized_filter[15];  // 0x13fc
	word unknown_1438;                  // nothing uses it
	union
	{
		word part_pitches_from_1[1 + k_most_frame_parts]; // 0x143a  pitch of each part, counted from 1; nothing uses [0]
		struct
		{
			word unused_pitch_slot;     // part_pitches_from_1[0]
			union
			{
				word part_pitch;        // 0x143c  of the first part
				word part_pitches[k_most_frame_parts]; // the same, counted from 0
			};
		};
	};
	word half_pitches[2];               // 0x144c  pitch lag of each half
	short post_filter_class;            // 0x1450  s_wmav_speech_mode::type of the mode, a k_class_..., for the post filter
	word unused_value;                  // 0x1452  from s_wmav_speech_mode; not used
	int measure_noise;                  // 0x1454  work out signal_to_noise
	union
	{
		word code_book;                 // 0x1458  of the first part
		word code_books[k_most_frame_parts]; // k_code_..., one per part
	};
	word pitch_coding;                              // 0x1468  k_pitch_...
	word pad_146a;
	union { int weight_in_bits; float weight_in; }; // 0x146c  factor of the weighting filter's zeros, s_wmav_speech_mode::weight_in
	union { int weight_out_bits; float weight_out; }; // 0x1470  and of its poles
	word parts;                         // 0x1474
	word pad_1476;
	float residual_before[k_residual_margin]; // 0x1478  residual in front of the frame
	float plain_residual[k_most_frame_samples + k_residual_margin]; // 0x15b8  residual of the frame and after it, not shifted
	word part_samples[k_most_frame_parts]; // 0x1978  samples of each part
	int warp;                           // 0x1988  1 = shift the residual to an even pitch first
	float signal_to_noise;              // 0x198c  dB
	int epoch_is_new;                   // 0x1990  1 = the epoch does not follow from the last frame
	word window_width;                  // 0x1994  samples of a window
	word epoch;                         // 0x1996  the epoch that was found; the middle of the first window is this or some pitches before it
	s_wmav_packet packet;               // 0x1998  bits of the frame in this mode
	word part_pulses[k_most_frame_parts]; // 0x2d28  pulses of each part
	word search_width;                  // 0x2d38  how widely the search for pulses looks, 1 to 4; no use in a mode without it
	word pad_2d3a;
	float lags[k_most_frame_samples + k_residual_overrun]; // 0x2d3c  pitch lag at each sample, and a little after the frame
	float work[k_work_unused + k_most_frame_samples]; // 0x2fe4  areas of search_code_frame, k_work_...
	short mode_code;                    // 0x3fa4  code of the mode
	word mode_code_width;               // 0x3fa6  length in bits
} s_wmav_search;
CHECK_SIZE(s_wmav_search, 0x3fa8);

typedef struct s_wmav_speech_mode // 0x24 bytes: how a mode codes the excitation, a row of g_encoder_modes
{
	word parts;         // 0x0  parts of a frame
	word pitch_coding;  // 0x2  k_pitch_...
	word type;          // 0x4  k_class_... it is made for
	word unused_value;  // 0x6  copied to s_wmav_search and never tested
	word code_book;     // 0x8  k_code_...
	word pulses;        // 0xa  of each part
	int measure_noise;  // 0xc  1 = work out s_wmav_search::signal_to_noise
	int weight_in;      // 0x10  bits of a float, factor of the weighting filter's zeros
	int weight_out;     // 0x14  and of its poles
	word search_width;  // 0x18  how much effort pulse_code_search makes
	short warp;         // 0x1a  s_wmav_search::warp
	int bits;           // 0x1c  of a frame, without the code of the mode
	word number;        // 0x20  its place in the mode tree, 0xffff none
	word pad_22;
} s_wmav_speech_mode;
CHECK_SIZE(s_wmav_speech_mode, 0x24);

typedef struct s_wmav_decoder_mode // 0x10 bytes: the same, for the decoder
{
	short number;       // 0x0  mode number from the stream. decoder_read_mode finds this row by number
	word parts;         // 0x2  parts of a frame
	word pitch_coding;  // 0x4  k_pitch_...
	word code_bits;     // 0x6  bits of a part for its code vector,
	word gain_bits;     // 0x8  and for its gains; those of the pitch come on top
	word type;          // 0xa  k_class_...
	word code_book;     // 0xc  k_code_...
	word pulses;        // 0xe  per part
} s_wmav_decoder_mode;
CHECK_SIZE(s_wmav_decoder_mode, 0x10);

// The square of a sum has each product of two terms twice. With two pulses at one place it is the height that doubles, and the energy is
// four times as large.
#define TWICE(value) ((value) * 2.0f)
#define FOUR_TIMES(value) ((value) * 4.0f)

#define k_most_pulses 20            // of a part, and combinations that can be kept

typedef struct s_pulses         // 0x94 bytes: the pulses of a part that the search has chosen so far
{
	short positions[k_most_pulses];         // 0x0  sample offsets within the part
	short count;                 // 0x28  pulses chosen so far
	int signs[k_most_pulses];               // 0x2c  1 or -1 for each pulse
	float correlation;           // 0x7c  of the pulses with the target
	int unknown_80[2];           // never used
	float energy;                // 0x88  of the filtered pulses
	float ratio;                 // 0x8c  correlation * correlation / energy
	int unknown_90;              // never used
} s_pulses;
CHECK_SIZE(s_pulses, 0x94);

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

typedef struct s_wmav_encoder   // 0xc468 bytes: state of the encoder
{
	dword samples_per_second;               // 0x0
	dword bytes_per_second;                 // 0x4
	word channels;                          // 0x8
	word packet_size;                       // 0xa  bytes
	word sample_bytes;                      // 0xc  bytes of a sample, always 2
	word frame_samples;                     // 0xe
	word superframe_frames;                 // 0x10
	word packet_superframes;                // 0x12
	word frame_parts;                       // 0x14  parts of a frame in the analysis of the input
	word buffer_packets;                    // 0x16  packets over which it may save bits
	word lookahead_packets;                 // 0x18  the same as buffer_packets, used to size the coded buffer
	byte pad_1a[2];
	dword lookahead_samples;                // 0x1c  samples that must be there after the packet before it is coded
	int mode;                               // 0x20  k_wmav_speech_only here. Modes 0, 2 and 4 also allow music
	word state;                             // 0x24  k_encoder_...
	byte pad_26[2];
	int ready;                              // 0x28  speech_encoder_set_up has begun
	int wants_output;                       // 0x2c  the caller wants the samples back
	dword calls;                            // 0x30  packets coded by speech_encoder_encode, excluding flush. This 32-bit count wraps to 0
	int packets;                            // 0x34  packets counted before encoder_write_packet, up to 0x7fff. Flushing adds none
	int input_position;                     // 0x38  sample where the next superframe begins in the input
	int output_position;                    // 0x3c  corresponding sample in the output
	dword buffer_size;                      // 0x40  bytes
	byte *buffer;                           // 0x44  coded superframes that are not in a packet yet, as bits
	int buffer_bits;                        // 0x48  how many bits are in it
	int header_bits;                        // 0x4c  bits of a packet's header
	int packet_number_width;                // 0x50  bits of the packet's number, 4
	word packet_number;                     // 0x54  of the next packet, 0 to 15
	byte pad_56[2];
	int superframe_count_width;             // 0x58  bits of the count of superframes
	int joint_lsf_width;                    // 0x5c  bits of the flag for joint lsf, 1
	int end_bit_width;                      // 0x60  bits of the flag for padding after a superframe, 1. The encoder writes 0 for no padding
	int left_bits_width;                    // 0x64  bits of the count of left over bits
	int left_bits;                          // 0x68  bits of the last superframe that did not fit into the packet
	int left_size;                          // 0x6c  bytes of left_buffer
	byte *left_buffer;                      // 0x70  where they wait for the next packet
	int left_samples;                       // 0x74  samples of the superframe that they belong to; nothing reads it
	union
	{
		struct
		{
			int superframe_bits[k_wmav_most_superframes]; // 0x78  first bit of each superframe in the buffer, -1 none
			int superframe_samples[k_wmav_most_superframes]; // 0x1978  samples that count in each of them
		};
		int superframe_bits_and_samples[2 * k_wmav_most_superframes]; // the two lists as one
	};
	int superframe_count;                   // 0x3278  superframes in the buffer, without the newest
	int coded_bits;                         // 0x327c  bits of `coded`
	s_wmav_packet coded;                    // 0x3280  the superframe just coded; `read` stays 0
	s_wmav_superframe *superframes;         // 0x4610  those of the input; [-1] has type and is_transition of the last one of the packet before
	int planned_superframes;                // 0x4614  how many begin in the packet or in the lookahead
	int ready_superframes;                  // 0x4618  how many begin in the packet: these are coded now
	word time_stamp_capacity;               // 0x461c  places of time_stamps
	byte pad_461e[2];
	int packet_samples;                     // 0x4620  samples of a packet
	int speech_started;                     // 0x4624  0 = the superframe before was music, so the filters need a start
	int music_buffer_bytes;                 // 0x4628  bytes of the music encoder's own buffer that count as full
	int most_music_buffer_bytes;            // 0x462c  the most that music_buffer_bytes may be
	int speech_position;                    // 0x4630  arrivals counted for loss, even late or out of range. Rejected duplicates are subtracted
	void *field_4634;                       // 0x4634  nothing allocates it or the unnamed ones up to 0x4668; those are freed only if
	                                        //         the mode has music
	void *unused_lookahead_values;          // 0x4638  allocated, never used
	void *field_463c;                       // 0x463c
	void *field_4640;                       // 0x4640
	void *field_4644;                       // 0x4644
	void *field_4648;                       // 0x4648
	void *field_464c;                       // 0x464c
	byte unknown_4650[4];                   // nothing uses it
	void *field_4654;                       // 0x4654
	void *field_4658;                       // 0x4658
	void *field_465c;                       // 0x465c
	void *field_4660;                       // 0x4660
	void *field_4664;                       // 0x4664
	void *field_4668;                       // 0x4668
	byte unknown_466c[4];                   // nothing uses it
	int first_type;                         // 0x4670  k_superframe_..., what counts as the superframe before the first one
	byte unknown_4674[0x50];                // nothing uses it
	s_wmav_rate_control *rate_control;      // 0x46c4
	s_wmav_mode_choice mode_choices[k_most_superframe_frames]; // 0x46c8  one per frame
	void *unused_frame_values;              // 0x4704  allocated, never used
	dword *most_frame_bits;                 // 0x4708  most bits for each frame of the superframe
	dword *frame_bits;                      // 0x470c  bits wanted for each frame
	int *frame_bit_limits;                  // 0x4710  bits that a frame must not exceed if the frames after it are to get their frame_bits
	byte unknown_4714[0x10];                // nothing uses it
	int silence_at_music_level;             // 0x4724  1 = silence has the music_level of its s_wmav_mode_set; only in k_wmav_music_mode_2
	int unvoiced_at_music_level;            // 0x4728  the same for unvoiced speech
	float enough_signal_to_noise;           // 0x472c  dB with which a mode sounds good enough, so that no richer one is taken
	int is_tight;                           // 0x4730  1 = the buffer is nearly full: only modes within frame_bit_limits may be used
	float speech_share;                     // 0x4734  share of speech in the planned superframes, for the music encoder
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
	word order;                             // 0x478a  the same as filter_order
	dword window_size;                      // 0x478c  samples of `window`
	float lag_window_bandwidth;             // 0x4790  Hz
	float lag_window[k_most_order + 1];     // 0x4794  for the autocorrelation at each lag
	float window[k_most_window];            // 0x47d8  a Hamming window
	word prediction_kind;                   // 0x57d8  which table predicts the line spectral frequencies
	word mean_kind;                         // 0x57da  which means they have
	short lsf_indices[10];                  // 0x57dc  numbers for the line spectral frequencies of the superframe
	word lsf_widths[10];                    // 0x57f0  and their widths in bits
	float **filters;                        // 0x5804  one per frame, as all five
	float **quantized_filters;              // 0x5808
	float **reflections;                    // 0x580c
	float **lsfs;                           // 0x5810
	float **quantized_lsfs;                 // 0x5814
	float last_filter[k_most_order];        // 0x5818  the last good ones of the analysis,
	float last_lsf[k_most_order];           // 0x5858
	float last_quantized_lsf[k_most_order]; // 0x5898  and those of the last superframe as the decoder has them
	s_wmav_pitch_analysis pitch_analysis;   // 0x58d8
	s_wmav_part *part_analyses;             // 0x5930  the parts of the whole input
	int part_analysis_count;                // 0x5934  how many these are
	int max_lag;                            // 0x5938  limits of the pitch, in samples
	int min_lag;                            // 0x593c  samples
	float last_part_pitch;                  // 0x5940  of the last part that part_smooth_pitch has seen, in samples
	float last_part_correlation;            // 0x5944  nothing reads it
	float average_pitches[5];               // 0x5948  [1] to [4]: the last clear pitches, [0]: their mean
	float last_frame_pitch;                 // 0x595c  samples, 0: none
	float *frame_pitches;                   // 0x5960  pitch of each frame, samples
	byte unknown_5964[4];                   // nothing uses it
	float *frame_correlations;              // 0x5968  correlation of each frame at its pitch
	byte *part_types;                       // 0x596c  k_class_... of old and new parts, moved on with each packet in k_wmav_music_mode_2; nothing
	                                        //         else reads it
	int *frame_types;                       // 0x5970  class of each frame
	int last_frame_type;                    // 0x5974  k_class_...
	int last_part_type;                     // 0x5978  k_class_...
	int voiced_count;                       // 0x597c  preceding run of voiced parts, up to k_most_counted_parts
	int silence_count;                      // 0x5980  silent parts in a row, up to k_most_counted_parts
	int pitched_count;                      // 0x5984  preceding run of voiced or transition parts, up to k_most_counted_parts
	float *part_energies;                   // 0x5988  dB, of the same parts as part_types
	float last_part_energy;                 // 0x598c  dB
	byte unknown_5990[4];                   // nothing uses it
	int history_samples;                    // 0x5994  max_lag + k_lag_margin
	s_wmav_memory memory[1];                // 0x5998  state of the excitation search
	s_wmav_search *searches;                // 0x7150  one, or four at 8000 Hz
	s_wmav_bits *mode_bits;                 // 0x7154  by mode
	int output_size;                        // 0x7158  floats of output_buffer
	float *output_buffer;                   // 0x715c  the coded speech as the decoder will have it
	float *output;                          // 0x7160  the start of the packet in it; before it lies what the filters need
	int post_filter_enabled;                // 0x7164
	int post_filter_tilt;                   // 0x7168
	word post_filter_shape;                 // 0x716c  row of the post filter tables, bits 2 to 5 of the format flags
	byte post_filter_high_pass;             // 0x716e  above 8: the output goes through a high-pass filter
	byte pad_716f[1];
	int post_filter_by_part;                // 0x7170  the filter changes with the parts of a frame, else in steps:
	word post_filter_step_samples;          // 0x7174  20, 40 or 80 samples per step
	word post_filter_steps;                 // 0x7176  steps of a frame
	float post_filter_step_share;           // 0x7178  1 / post_filter_steps
	float post_filter_unused;               // 0x717c  12700 / samples_per_second; given to the post filter, which does not use it
	short post_filter_overlap_left;         // 0x7180  values of its overlap that are still to be added
	byte pad_7182[2];
	s_wmav_encoder_functions music;         // 0x7184  no function here
	void *music_encoder;                    // 0x719c
	int music_buffer_size;                  // 0x71a0  bytes of the music encoder's own buffer
	word unused_music_value_count;          // 0x71a4  of unused_music_values, from the music encoder
	byte pad_71a6[2];
	int field_71a8;                         // 0x71a8  set to 0; nothing reads it
	word music_overlap;                     // 0x71ac  samples in which music fades to speech
	word unused_music_samples;              // 0x71ae  the same as music_samples; not used
	float music_end[0x800];                 // 0x71b0  end of the music
	int field_91b0[32];                     // 0x91b0  cleared; nothing reads them
	void *unused_music_values;              // 0x9230  allocated, never used
	byte unknown_9234[0x10];                // nothing uses it
	dword superframe_length;                // 0x9244  samples of a superframe
	int music_samples;                      // 0x9248  samples of a superframe of music, 0 here
	int music_superframe_blocks;            // 0x924c  blocks of it
	byte unknown_9250[4];                   // nothing uses it
	void *forward_fft;                      // 0x9254  fourier_transform_real
	void *inverse_fft;                      // 0x9258  fourier_inverse_real
	s_wmav_time_stamp *time_stamps;         // 0x925c  times that the caller gave for its input; [-1] is the last one before the packet
	union
	{
		struct
		{
			word time_stamp_count;          // 0x9260  entries in use
			byte pad_9262[6];
			int64 superframe_times[k_wmav_most_superframes]; // 0x9268  time of each superframe in the buffer, in units of 100 ns
		};
		int64 superframe_times_from_1[1 + k_wmav_most_superframes]; // the same, counted from 1; [0] is time_stamp_count with its gap
	};
} s_wmav_encoder;
CHECK_SIZE(s_wmav_encoder, 0xc468);

typedef struct s_wmav_decoder   // 0xfc8 bytes: state of the decoder
{
	dword samples_per_second;           // 0x0
	word channels;                      // 0x4  always 1
	word packet_size;                   // 0x6  bytes
	word sample_bytes;                  // 0x8  bytes of a sample, 2
	word frame_samples;                 // 0xa
	word superframe_frames;             // 0xc
	word buffer_packets;                // 0xe  packets of the format's buffer; nothing reads it here
	dword format_field_24;              // 0x10  s_wmav_format::field_24; nothing reads it
	int with_music;                     // 0x14  1 if k_wmav_flag_music is set, else 0
	int unused_packet_size;             // 0x18  a copy of packet_size, not used
	int field_1c;                       // 0x1c  set to 0 with the format, as are the next two; nothing reads them
	int field_20;                       // 0x20
	int field_24;                       // 0x24
	int state;                          // 0x28  k_decoder_...
	int next_step;                      // 0x2c  k_step_...: what comes next in the packet
	int music;                          // 0x30  1 = the current superframe is music
	int ready;                          // 0x34  1 = speech_decoder_set_up is done
	int next_packet_lost;               // 0x38  treat the next packet as if one were missing in front; never set
	int was_reset;                      // 0x3c  1 = a packet was missing in front of this one, so the decoder was reset
	int in_sequence;                    // 0x40  no packet is missing in front of this one
	int music_begin_pending;            // 0x44  music has begun, but the packet ended before a superframe of it was decoded
	int first_kind_pending;             // 0x48  the first superframe since the start or a reset is still to come; its kind decides after_speech
	int after_loss;                     // 0x4c  1 = the decoder began in the middle of the stream, after a loss or a jump
	dword packets;                      // 0x50  calls with new_packet set. This 32-bit count wraps to 0
	int superframes;                    // 0x54  that begin in the packets so far and were not read yet
	int old_superframes;                // 0x58  those of `superframes` that begin before the present packet
	int music_flush;                    // 0x5c  1 = the bits left over from the packet before are music and come first; the new packet waits
	dword next_bits;                    // 0x60  the first bits of the packet that waits
	dword next_bit_count;               // 0x64  how many these are
	s_wmav_stream stream;               // 0x68  the present packet
	void *superframe_data;              // 0x8c  the bits of the current superframe, collected from one or more packets
	dword superframe_size;              // 0x90  bytes of room there
	int superframe_bits;                // 0x94  how many bits were collected
	int superframe_position;            // 0x98  how many of them were read
	word packet_number_width;           // 0x9c  bits of the packet's number, 4
	word packet_number;                 // 0x9e  the number that the packet should have, 0 to 15
	short received_packet_number;       // 0xa0  the number that it has
	word superframe_count_width;        // 0xa2  bits of the count of superframes, 6. An all-ones count continues in the next field
	int packet_superframes;             // 0xa4  superframes that begin in the packet
	word left_bits_width;               // 0xa8  bits of the count of left over bits
	byte pad_aa[2];
	dword left_bits;                    // 0xac  bits at the start of the packet that belong to a superframe before
	word joint_lsf_width;               // 0xb0  bits of the flag for joint_lsf, 1
	byte pad_b2[2];
	int joint_lsf;                      // 0xb4  1 codes the three frames' line spectral frequencies together, 0 codes each frame separately
	dword bits_used;                    // 0xb8  bits read of the packet
	dword skip_bits;                    // 0xbc  bits to skip in this and the next packets, because their superframe began in a lost one
	int after_speech;                   // 0xc0  1 = the last samples handed out were speech
	int music_begins;                   // 0xc4  1 = music begins with the current superframe
	dword is_last_music;                // 0xc8  1 = speech comes after this superframe
	word music_length_width;            // 0xcc  bits of the number for music_length
	word music_length;                  // 0xce  valid samples of the last music superframe, in multiples of 32. Zero means all
	word parts;                         // 0xd0  parts of a frame
	word part_samples;                  // 0xd2  samples of a part
	word type;                          // 0xd4  k_class_... of the frame
	word last_type;                     // 0xd6  k_class_... of the frame before
	short frame;                        // 0xd8  number of the frame in the superframe
	short mode_tree[k_mode_tree_entries]; // 0xda  the mode for each code, see decoder_read_mode_tree; -1: none
	word order;                         // 0x10c  of the linear prediction, 10 or 16
	byte pad_10e[2];
	float **unused_filters;             // 0x110  allocated, never used
	float **lsfs;                       // 0x114  line spectral frequencies, a list for each frame
	float last_superframe_lsf[k_most_order]; // 0x118  those of the last frame of the superframe before
	float last_lsf[k_most_order];       // 0x158  those of the frame before
	float *lsf;                         // 0x198  those of the present frame
	word joint_lsf_bits;                // 0x19c  bits of the line spectral frequencies of a superframe,
	word single_lsf_bits;               // 0x19e  and of one frame
	word prediction_kind;               // 0x1a0  which table predicts the line spectral frequencies
	word mean_kind;                     // 0x1a2  which means they have
	int max_lag;                        // 0x1a4  limits of the pitch, in samples
	int min_lag;                        // 0x1a8  samples
	short pitch;                        // 0x1ac  pitch of the frame, a lag in samples
	word last_pitch;                    // 0x1ae  pitch at the end of the frame before, 0: none
	word pitch_width;                   // 0x1b0  bits of the pitch of a frame,
	word lag_width;                     // 0x1b2  of the code of a lag,
	word lag_difference_width;          // 0x1b4  and of the difference between two of them
	word part_pitches[k_most_frame_parts]; // 0x1b6  pitch of each part
	word half_pitches[2];               // 0x1c6  pitch of each half
	short first_lag;                    // 0x1ca  the ranges of lag_from_code, in samples: the shortest lag, code 0,
	short quarter_lags_end;             // 0x1cc  up to it the lags go in quarters of a sample,
	short half_lags_end;                // 0x1ce  up to it in halves, from it on in whole ones
	short last_lag;                     // 0x1d0  up to the longest
	short lag_codes;                    // 0x1d2  how many codes there are
	word lag_difference_range;          // 0x1d4  how many differences,
	short lowest_lag_difference;        // 0x1d6  from this one
	short highest_lag_difference;       // 0x1d8  to this one
	byte pad_1da[2];
	float *excitation_history;          // 0x1dc  the end of the old excitation
	int history_samples;                // 0x1e0  how many samples that is
	word pitch_coding;                  // 0x1e4  k_pitch_...
	word code_book;                     // 0x1e6  k_code_...
	word pulses;                        // 0x1e8  pulses of a part
	short epoch;                        // 0x1ea  middle of the first window
	short epoch_in_second_half;         // 0x1ec  1 = the epoch was coded with 8 bits
	word window_width;                  // 0x1ee  samples of a window
	word window_counts[2];              // 0x1f0  windows in each half of the frame
	short window_starts[2];             // 0x1f4  where the first window of each half begins, from the start of the half; k_no_epoch: none
	word first_half_empty;              // 0x1f8  the first half has no window
	word seed;                          // 0x1fa  state of the random numbers
	float gain_factors[k_gain_factors]; // 0x1fc  the last factors of the code vector's gain, newest first; they predict the next gain
	float output_history[k_most_order]; // 0x21c  end of the decoded speech, for the synthesis filter
	float *output_buffer;               // 0x25c  allocated: the end of the superframe before, and then
	float *output;                      // 0x260  the start of the superframe in it; before it lies what the filters need
	int output_size;                    // 0x264  floats of output_buffer
	int superframe_ready;               // 0x268  superframe_data holds a whole superframe; stays set when it is decoded, see decoder_synthesize
	dword speech_count;                 // 0x26c  samples of decoded speech in `output`
	int speech_read;                    // 0x270  how many of them the caller has had
	short *samples;                     // 0x274  decoded music
	int sample_capacity;                // 0x278  samples of room there
	int sample_read;                    // 0x27c  how many of them the caller has had
	int sample_count;                   // 0x280  samples of music there
	int post_filter_enabled;            // 0x284
	word post_filter_shape;             // 0x288  row of the post filter tables, bits 2 to 5 of the format flags
	byte pad_28a[2];
	int post_filter_by_part;            // 0x28c  the filter changes with the parts of a frame, else in steps:
	word post_filter_steps;             // 0x290  steps of a frame
	word post_filter_step_samples;      // 0x292  20, 40 or 80 samples per step
	float post_filter_step_share;       // 0x294  1 / post_filter_steps
	short post_filter_overlap_left;     // 0x298  samples of the post filter's tail that are still to be added to the next ones; see post_filter_block
	word post_filter_mode;              // 0x29a  k_post_filter_...
	word last_post_filter_mode;         // 0x29c  that of the frame before
	word pad_29e;
	dword post_filter[k_post_filter_state]; // 0x2a0  memory of the post filter, floats
	float post_filter_unused;           // 0xebc  given to the post filter, which does not use it
	byte post_filter_high_pass;         // 0xec0  above 8: the output goes through a high-pass filter
	byte pad_ec1[3];
	int post_filter_tilt;               // 0xec4  the post filter takes the tilt out
	int blend_blocks;                   // 0xec8  blocks of k_blend_block samples in the fade from speech to music that are done
	float blend_weight;                 // 0xecc  share of the signal without the post filter in the next sample of the fade
	int is_blending;                    // 0xed0  1 = the fade goes on
	float blend_histories[2 * k_most_order]; // 0xed4  of the two filters in the fade
	short *music_tail;                  // 0xf54  in `samples`: the music after its end, for the fade to speech
	word music_tail_count;              // 0xf58  samples of it
	byte pad_f5a[2];
	void *music_decoder;                // 0xf5c
	int field_f60;                      // 0xf60  this one and the next: 0 at the start; only the music decoder gets their addresses
	int field_f64;                      // 0xf64
	int music_frame_samples;            // 0xf68  samples of a frame of music, 0: there is no music decoder
	int music_samples;                  // 0xf6c  samples of the superframe of music that was decoded
	int unknown_f70;                    // nothing uses it
	void *forward_fft;                  // 0xf74  fourier_transform_real
	void *inverse_fft;                  // 0xf78  fourier_inverse_real
	int pad_f7c;
	int64 time;                         // 0xf80  of the sample from which samples_since_time counts, in units of 100 ns
	int64 packet_time;                  // 0xf88  time of the present packet, in units of 100 ns
	int64 samples_since_time;           // 0xf90  samples that the caller has had since `time`; below 0 if a superframe began before it
	int begins_inside;                  // 0xf98  1 = the packet begins within a superframe
	int time_pending;                   // 0xf9c  1 = `time` is to be taken from packet_time at the next superframe
	int has_packet_time;                // 0xfa0  1 = the caller gave a time that is later than `time`
	s_wmav_decoder_functions functions; // 0xfa4  music decoder callbacks, all null here
	byte pad_fc4[4];
} s_wmav_decoder;
CHECK_SIZE(s_wmav_decoder, 0xfc8);

// memory
void *speech_allocate(dword size);
void speech_free(void *block);
// bit streams
void bits_put(byte *to, int position, int value, int count);
void bits_move(const byte *from, int from_position, byte *to, int to_position, int count);
dword bits_get(const byte *from, int position, int count);
// tables
const s_wmav_rate *speech_find_rate(dword samples_per_second, int channels, dword bytes_per_second);
const s_wmav_mode_tree *speech_find_mode_tree(dword samples_per_second, dword bytes_per_second, int mode);
const s_wmav_postfilter *speech_find_post_filter(dword samples_per_second, dword bytes_per_second, int mode);
HRESULT speech_check_format(s_wmav_format *format);
HRESULT speech_check_config(dword *samples_per_second, word *channels, dword *bytes_per_second, word *packet_size, word *buffer_packets, int *mode);
void encoder_clear_music_functions(s_wmav_encoder_functions *functions);

// Lists the places where a half frame may have its extra pulse. The packet has the number of a place in this list, so the encoder
// (window_search_extra_pulse) and the decoder (window_add_pulse) must make the same one; the macro uses the locals that both have.
//
// The list begins near the first window and goes up from there; from the end of the half frame it goes on with the lowest free place. A first
// half with a window has 32 places outside of its windows, the second half after it only 8, windows included, around the place where the
// train of the first half goes on (`next`, read only then). If the first half has no window, each half has 16 places outside of the windows.
#define k_most_repeats 10                                 // windows a pitch apart that are looked at
#define k_most_tries 500                                  // places
#define LIST_EXTRA_PLACES(no_first_window, width, count) \
	if ((no_first_window) == 0 && part == 0) \
	{ \
		place_count = k_most_extra_places; \
		allowed_in_window = 0; \
		if (start != (short)k_no_epoch) \
			candidate_start = start - k_most_extra_places / 2; \
		else \
			candidate_start = 0; \
	} \
	else if ((no_first_window) == 0 && part == 1) \
	{ \
		place_count = k_extra_places_after; \
		allowed_in_window = 1; \
		if (start != (short)k_no_epoch) \
			candidate_start = *next - k_extra_places_after / 2; \
		else \
			candidate_start = 0; \
	} \
	else \
	{ \
		place_count = k_extra_places_alone; \
		allowed_in_window = 0; \
		if (start != (short)k_no_epoch) \
			candidate_start = start - k_extra_places_alone / 2; \
		else \
			candidate_start = 0; \
	} \
	short_fill(allowed, 1, count); \
	if (start != (short)k_no_epoch) \
	{ \
		for (j = 0; j < k_most_repeats; j++) \
		{ \
			for (i = 0; i < width; i++) \
			{ \
				if (start + i >= 0 && start + i < count) \
					allowed[start + i] = allowed_in_window; \
			} \
			start += pitch; \
		} \
	} \
	memset(positions, 0, sizeof(positions)); \
	tries = found_count = 0; \
	while (found_count < place_count && tries < k_most_tries) \
	{ \
		tries++; \
		place = candidate_start; \
		while (place < 0) \
			place += pitch; \
		if (place >= count) \
		{ \
			for (i = 0; i < count; i++) \
			{ \
				if (allowed[i] != 0) \
					break; \
			} \
			place = i; \
		} \
		if (place < count && allowed[place] != 0) \
		{ \
			positions[found_count] = place; \
			allowed[place] = 0; \
			found_count++; \
		} \
		candidate_start++; \
	}
