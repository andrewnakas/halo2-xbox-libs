// Speech codec "wmav" (encoder, decoder, rate control): formats, tables and states shared by its C sources.
#pragma once
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef __int64 int64;
typedef long HRESULT;

#define WMAV_OK 0
#define WMAV_FAIL ((HRESULT)0x80004005)
#define WMAV_BAD_ARGUMENT ((HRESULT)0x80070057)
#define WMAV_NO_MEMORY ((HRESULT)0x8007000e)
#define WMAV_BAD_FORMAT ((HRESULT)0x80040000)
#define WMAV_LOST ((HRESULT)0x80040002)
#define WMAV_NEED_DATA ((HRESULT)0x80040004)

typedef struct s_wmav_format    // 0x40 bytes: what a stream is made of, filled in by wmavencInitFormat
{
	dword samples_per_second;    // 0x0
	dword bytes_per_second;      // 0x4
	word channels;               // 0x8
	word field_a;                // 0xa
	word tag;                    // 0xc
	word field_e;                // 0xe   bytes of a sample
	word field_10;               // 0x10  samples of a frame
	word field_12;               // 0x12  frames of a superframe
	word field_14;               // 0x14
	word field_16;               // 0x16
	word field_18;               // 0x18
	word unknown_1a;
	dword field_1c;              // 0x1c
	word field_20;               // 0x20
	word unknown_22;
	dword field_24;              // 0x24
	int field_28;                // 0x28
	dword field_2c;              // 0x2c
	word field_30;               // 0x30
	word unknown_32;
	dword flags;                 // 0x34
	dword mode_tree[2];          // 0x38  17 numbers of three bits
} s_wmav_format;

typedef struct s_wmav_layout    // how a superframe is divided
{
	word field_0;                // samples of a frame
	word field_2;                // frames of a superframe
	word field_4;
	word field_6;
	dword field_8;
	word field_c;
} s_wmav_layout;

typedef struct s_wmav_analysis  // 0x10 bytes: linear prediction
{
	word order;                  // 0x0
	dword window_size;           // 0x4
	float field_8;               // 0x8
	word field_c;                // 0xc
	word field_e;                // 0xe
} s_wmav_analysis;

typedef struct s_wmav_rate      // 0x20 bytes: one bit rate
{
	dword bits_per_second;       // 0x0
	word field_4;                // 0x4
	word field_6;                // 0x6
	dword field_8;               // 0x8
	word field_c;                // 0xc
	int field_10;                // 0x10
	word field_14;               // 0x14
	const s_wmav_layout *layout; // 0x18
	const s_wmav_analysis *analysis; // 0x1c
} s_wmav_rate;

typedef struct s_wmav_rates     // 0xc bytes: the bit rates of a sample rate
{
	dword samples_per_second;    // 0x0
	word channels;               // 0x4
	word count;                  // 0x6
	const s_wmav_rate *rates;    // 0x8
} s_wmav_rates;

typedef struct s_wmav_postfilter // 0x1c bytes
{
	dword bits_per_second;       // 0x0
	int field_4;                 // 0x4
	dword field_8;               // 0x8
	dword field_c;               // 0xc
	word field_10;               // 0x10
	dword field_14;              // 0x14
	word field_18;               // 0x18
	word field_1a;               // 0x1a
} s_wmav_postfilter;

typedef struct s_wmav_mode_bits { word field_0; word field_2; } s_wmav_mode_bits;

typedef struct s_wmav_mode_tree // 0x4c bytes: how many bits each speech mode has
{
	dword bits_per_second;       // 0x0
	int field_4;                 // 0x4
	s_wmav_mode_bits modes[17];  // 0x8
} s_wmav_mode_tree;

typedef struct s_wmav_packet_info // 0x1c bytes: a superframe of the encoder
{
	byte type;                   // 0x0   1 speech, 0 music
	int field_4;                 // 0x4   first sample
	int field_8;                 // 0x8
	int field_c;                 // 0xc
	int field_10;                // 0x10
	int field_14;                // 0x14
	int field_18;                // 0x18
} s_wmav_packet_info;

typedef struct s_wmav_time_stamp // 0x10 bytes
{
	int64 sample;                // 0x0
	int64 time;                  // 0x8   in units of 100 ns
} s_wmav_time_stamp;

typedef struct s_wmav_pcp       // 0x58 bytes: pitch and voicing of a frame, what lasts from frame to frame
{
	dword samples_per_second;    // 0x0
	word field_4;                // 0x4   parts of a frame
	word field_6;                // 0x6   samples of a frame
	int field_8;                 // 0x8
	float *filtered;             // 0xc   low-pass filtered input
	int filtered_count;          // 0x10
	float *decimated;            // 0x14
	float minimum;               // 0x18  smallest smoothed energy
	float smoothed;              // 0x1c
	float *energies;             // 0x20  ring of smoothed energies
	int field_24;                // 0x24
	int field_28;                // 0x28
	int field_2c;                // 0x2c
	float last_energy;           // 0x30  dB
	float field_34;              // 0x34
	int energy_count;            // 0x38
	int energy_index;            // 0x3c
	int field_40;                // 0x40
	float speech_level;          // 0x44  dB
	float noise_level;           // 0x48  dB
	float *peaks;                // 0x4c
	float *correlation;          // 0x50
	float *field_54;             // 0x54
} s_wmav_pcp;

typedef struct s_wmav_sub_pcp   // 0x138 bytes: the same, one part of a frame
{
	int type;                    // 0x0   0 silence, 1 unvoiced, 2 voiced, 3 transition
	float pitch;                 // 0x4
	float field_8;               // 0x8   pitch, multiples excluded
	float correlation;           // 0xc   of the best pitch
	float candidates[5];         // 0x10  pitch lags, best first
	float candidate_values[5];   // 0x24  their correlations
	float costs[5];              // 0x38  of the candidates, for the pitch track
	float energy;                // 0x4c  dB
	float field_50;              // 0x50
	float zero_crossings;        // 0x54
	float field_58;              // 0x58
	int max_lag;                 // 0x5c
	int min_lag;                 // 0x60
	int step;                    // 0x64  decimation
	float *peaks;                // 0x68
	float *values;               // 0x6c  correlation per lag
	float *field_70;             // 0x70
	float field_74;              // 0x74  what the linear prediction leaves of the energy
	float field_78[16];          // 0x78  filter
	float field_b8[16];          // 0xb8  line spectral frequencies
	float field_f8[16];          // 0xf8  reflection coefficients
} s_wmav_sub_pcp;

typedef struct s_wmav_encoder_functions // 0x18 bytes: entries of a music encoder, all empty here
{
	void *(*create)(void);       // 0x0
	void *field_4;
	HRESULT (*init)(void *encoder, dword samples_per_second, word channels, word field_e, dword bytes_per_second,
		int *, int *, int *, word *);   // 0x8
	void *field_c;
	void *field_10;
	void (*free)(void *encoder); // 0x14
} s_wmav_encoder_functions;

typedef struct s_wmav_decoder_functions // 0x20 bytes: entries of a music decoder, all empty here
{
	void *(*create)(void);       // 0x0
	HRESULT (*init)(void *decoder, int, dword samples_per_second, word channels, dword bytes_per_second, word, int, int, word,
		int, int, int *);         // 0x4
	HRESULT (*decode)(void *decoder, word *samples, int restart, int *done, short *skipped, int *field_f60, int *field_f64,
		byte **read, byte **data, int *left, int *size, dword *bits, int *field_18, dword *bit_count, int *field_1c, int field_20);  // 0x8
	HRESULT (*get_pcm)(void *decoder, int, int *, short *, int, int *, int *, int *);   // 0xc
	HRESULT (*reset)(void *decoder);        // 0x10
	HRESULT (*restart)(void *decoder);      // 0x14
	HRESULT (*start_superframe)(void *decoder); // 0x18
	void (*free)(void *decoder); // 0x1c
} s_wmav_decoder_functions;

typedef struct s_wmav_stream    // 0x24 bytes: the bit stream of a packet
{
	byte *data;                  // 0x0
	int size;                    // 0x4
	byte *read;                  // 0x8
	int left;                    // 0xc   bytes behind read
	dword bits;                  // 0x10  bits taken from the stream and not used yet
	dword bit_count;             // 0x14
	int field_18;
	int field_1c;
	int field_20;
} s_wmav_stream;

typedef struct s_wmav_bits      // 8 bytes: what a speech mode costs
{
	dword bits;                  // 0x0   of one frame
	word field_4;                // 0x4   of them for the mode and one more number
	short field_6;               // 0x6   code of the mode, -1 none
} s_wmav_bits;

typedef struct s_wmav_mode_set  // 0x38 bytes: the modes a class of speech may use, cheapest first
{
	int level;                   // 0x0   the one in use
	int field_4;                 // 0x4
	int modes[12];               // 0x8   -1: none
} s_wmav_mode_set;

typedef struct s_wmav_rate_control // 0x13c bytes
{
	int field_0;                 // 0x0
	float bits_per_sample;       // 0x4
	int field_8;                 // 0x8
	int field_c;                 // 0xc
	int field_10;                // 0x10
	int bits_per_part;           // 0x14
	int levels[4];               // 0x18  one per class
	int average_levels[4];       // 0x28
	int field_38;                // 0x38
	int field_3c;                // 0x3c  a mode
	int counts[4];               // 0x40  parts of each class
	int field_50;                // 0x50
	int music_bits;              // 0x54  bits of a music superframe
	int music_count;             // 0x58
	s_wmav_mode_set sets[4];     // 0x5c
} s_wmav_rate_control;

typedef struct s_wmav_mode_choice // 0x14 bytes: modes to try for a frame
{
	union
	{
		struct
		{
			word count;          // 0x0
			word modes[9];       // 0x2
		};
		struct
		{
			word unknown_0[4];
			int tested[3];       // 0x8   the mode was tried
		};
	};
} s_wmav_mode_choice;

typedef struct s_wmav_memory    // 0x17b8 bytes: what the excitation search keeps from packet to packet
{
	float post_filter[0x307];    // 0x0   state of the post filter
	float field_c1c[16];         // 0xc1c
	float field_c5c[16];         // 0xc5c
	float field_c9c[16];         // 0xc9c
	float field_cdc[48];         // 0xcdc
	float field_d9c[16];         // 0xd9c
	float field_ddc[16];         // 0xddc
	float field_e1c[8];          // 0xe1c
	float field_e3c[0xa0];       // 0xe3c
	float field_10bc[16];        // 0x10bc
	float field_10fc[10];        // 0x10fc
	float field_1124;            // 0x1124
	word field_1128;             // 0x1128
	word field_112a;             // 0x112a
	float field_112c;            // 0x112c last pitch
	word field_1130;             // 0x1130
	word field_1132;             // 0x1132
	float excitation[0x1a0];     // 0x1134
	word field_17b4;             // 0x17b4 seed of the noise
	word field_17b6;             // 0x17b6
} s_wmav_memory;

typedef struct s_wmav_search    // 0x3fa8 bytes: one frame while its excitation is searched; add fields as they become known
{
	word order;                  // 0x0
	dword samples_per_second;    // 0x4
	word field_8;                // 0x8   samples of a frame
	int field_c;                 // 0xc   samples of the old excitation
	int max_lag;                 // 0x10
	int min_lag;                 // 0x14
	word field_18;               // 0x18
	float field_1c;              // 0x1c
	float *output;               // 0x20
	float *input;                // 0x24
	float *field_28;             // 0x28
	float field_2c;              // 0x2c
	float pitch;                 // 0x30
	word type;                   // 0x34  class of the frame
	float field_38[10];          // 0x38
	float field_60[16];          // 0x60
	float field_a0;              // 0xa0
	word field_a4;               // 0xa4
	word field_a6;               // 0xa6
	float field_a8[0xa0];        // 0xa8
	float field_328[16];         // 0x328
	float field_368[16];         // 0x368
	word field_3a8[8];           // 0x3a8 field_1458s as the post filter wants it
	word field_3b8;              // 0x3b8
	float *field_3bc;            // 0x3bc
	float *field_3c0;            // 0x3c0
	float *field_3c4;            // 0x3c4
	float *field_3c8;            // 0x3c8
	float field_3cc[48];         // 0x3cc
	float *field_48c;            // 0x48c
	word seed;                   // 0x490
	float field_494[8];          // 0x494
	word field_4b4;              // 0x4b4
	s_wmav_bits *mode_bits;      // 0x4b8
	float excitation[0x240];     // 0x4bc
	float field_dbc[0xa0];       // 0xdbc
	float field_103c[8][16];     // 0x103c filter of each part, for the weighted target
	float field_123c[7][16];     // 0x123c filter of each part, up to 8
	byte unknown_13fc[0x143a - 0x13fc];
	word pitches[1];             // 0x143a  one per part of the frame
	union
	{
		word field_143c;         // 0x143c
		word field_143cs[8];     // pitch of each part
	};
	word field_144c[2];          // 0x144c pitch lag of each half
	short field_1450;            // 0x1450
	word field_1452;             // 0x1452
	int field_1454;              // 0x1454
	union
	{
		word field_1458;         // 0x1458
		word field_1458s[8];     // one per part
	};
	word field_1468;             // 0x1468  0 no pitch, 2 pitch per part
	word unknown_146a;
	union { int field_146c; float weight_in; };   // 0x146c factor of the filter's zeros
	union { int field_1470; float weight_out; };  // 0x1470 and of its poles
	word field_1474;             // 0x1474
	word unknown_1476;
	float field_1478[80];        // 0x1478 residual, half a frame in front of it
	float field_15b8[240];       // 0x15b8
	word field_1978[8];          // 0x1978 samples of each part
	int field_1988;              // 0x1988
	float field_198c;            // 0x198c signal to noise, dB
	int field_1990;              // 0x1990 the epoch is known
	word field_1994;             // 0x1994 width of the window around an epoch
	word field_1996;             // 0x1996 epoch
	byte packet[0x1388];         // 0x1998
	int field_2d20;              // 0x2d20
	int field_2d24;              // 0x2d24
	word field_2d28[8];          // 0x2d28 one per part
	word field_2d38;             // 0x2d38
	word unknown_2d3a;
	float field_2d3c[170];       // 0x2d3c pitch lag at each sample
	float field_2fe4[0x3f0];     // 0x2fe4
	short field_3fa4;            // 0x3fa4 code of the mode
	word field_3fa6;             // 0x3fa6 its length
} s_wmav_search;

typedef struct s_wmav_speech_mode // 0x24 bytes: how the encoder's modes code the excitation
{
	word field_0;                // 0x0   parts of a frame
	word field_2;                // 0x2   0 no pitch, 2 pitch per part
	word field_4;                // 0x4
	word field_6;                // 0x6
	word field_8;                // 0x8
	word field_a;                // 0xa
	int field_c;                 // 0xc
	int field_10;                // 0x10
	int field_14;                // 0x14
	word field_18;               // 0x18
	short field_1a;              // 0x1a
	int field_1c;                // 0x1c  bits
	word field_20;               // 0x20  its place in the mode tree, 0xffff none
	word unknown_22;
} s_wmav_speech_mode;

typedef struct s_wmav_decoder_mode // 0x10 bytes: the same, for the decoder
{
	word field_0;                // 0x0   number of the mode
	word field_2;                // 0x2   parts of a frame
	word field_4;                // 0x4   0 no pitch, 1 one pitch, 2 pitch per part
	word field_6;                // 0x6   bits of a part
	word field_8;                // 0x8
	word field_a;                // 0xa   class
	word field_c;                // 0xc
	word field_e;                // 0xe
} s_wmav_decoder_mode;

typedef struct s_shift_limits   // 0x1c bytes: distances in samples, for the sample rate in use
{
	word half;                   // 0x0   half a frame
	word ahead;                  // 0x2   a sixteenth of a frame
	word samples;                // 0x4   a frame
	word field_6;                // 0x6   half a window of the energy
	word field_8;                // 0x8
	word field_a;                // 0xa
	word field_c;                // 0xc
	word field_e;                // 0xe
	word field_10;               // 0x10
	word field_12;               // 0x12
	word field_14;               // 0x14
	float field_18;              // 0x18
} s_shift_limits;

typedef struct s_wmav_packet    // 0x1390 bytes: bits of a frame
{
	byte data[0x1388];           // 0x0
	int read;                    // 0x1388 bits read
	int bits;                    // 0x138c bits written
} s_wmav_packet;

typedef struct s_wmav_encoder   // 0xc468 bytes: state of the encoder
{
	dword samples_per_second;       // 0x0
	dword bytes_per_second;         // 0x4
	word channels;                  // 0x8
	word field_a;                   // 0xa
	word field_c;                   // 0xc  bytes of a sample
	word field_e;                   // 0xe  samples of a frame
	word field_10;                  // 0x10  frames of a superframe
	word field_12;                  // 0x12
	word field_14;                  // 0x14
	word field_16;                  // 0x16
	word field_18;                  // 0x18
	byte unknown_1a[2];
	dword field_1c;                 // 0x1c
	int field_20;                   // 0x20
	word field_24;                  // 0x24  3 nothing encoded yet, 1 running, 2 flushed
	byte unknown_26[2];
	int ready;                      // 0x28
	int field_2c;                   // 0x2c  the caller wants the samples back
	dword field_30;                 // 0x30
	int field_34;                   // 0x34  superframes encoded, up to 0x7fff
	int field_38;                   // 0x38
	int field_3c;                   // 0x3c
	dword buffer_size;              // 0x40
	byte *buffer;                   // 0x44  bits of the superframes
	int buffer_bits;               // 0x48
	int header_bits;                // 0x4c
	int field_50;                   // 0x50  width of the packet number
	word packet_number;             // 0x54
	byte unknown_56[2];
	int field_58;                   // 0x58  width of the superframe count
	int field_5c;                   // 0x5c
	int field_60;                   // 0x60
	int field_64;                   // 0x64  width of the count of left over bits
	int left_bits;                  // 0x68
	int left_size;                  // 0x6c
	byte *left_buffer;              // 0x70
	int field_74;                   // 0x74
	int superframe_bits[0x640];     // 0x78  first bit of each superframe in the buffer, -1 none
	int superframe_samples[0x640];  // 0x1978
	int superframe_count;           // 0x3278
	int field_327c;                 // 0x327c  bits in field_3280
	byte field_3280[0x1388];        // 0x3280
	int field_4608;                 // 0x4608
	int field_460c;                 // 0x460c
	s_wmav_packet_info *superframes;// 0x4610
	int field_4614;                 // 0x4614
	int field_4618;                 // 0x4618
	word field_461c;                // 0x461c
	byte unknown_461e[2];
	int field_4620;               // 0x4620  samples of a superframe
	int field_4624;                 // 0x4624
	int field_4628;                 // 0x4628
	int field_462c;                 // 0x462c
	int field_4630;                 // 0x4630
	void *field_4634;               // 0x4634
	void *field_4638;               // 0x4638
	void *field_463c;               // 0x463c
	void *field_4640;               // 0x4640
	void *field_4644;               // 0x4644
	void *field_4648;               // 0x4648
	void *field_464c;               // 0x464c
	byte unknown_4650[4];
	void *field_4654;               // 0x4654
	void *field_4658;               // 0x4658
	void *field_465c;               // 0x465c
	void *field_4660;               // 0x4660
	void *field_4664;               // 0x4664
	void *field_4668;               // 0x4668
	byte unknown_466c[4];
	int field_4670;                 // 0x4670
	byte unknown_4674[0x50];
	s_wmav_rate_control *rate_control; // 0x46c4
	s_wmav_mode_choice mode_choices[3]; // 0x46c8  one per frame
	void *field_4704;               // 0x4704
	dword *field_4708;              // 0x4708  most bits for each frame
	dword *field_470c;              // 0x470c  bits wanted for each frame
	int *field_4710;                // 0x4710
	byte unknown_4714[0x10];
	int field_4724;                 // 0x4724
	int field_4728;                 // 0x4728
	float field_472c;               // 0x472c
	int field_4730;                 // 0x4730
	float field_4734;               // 0x4734  share of speech
	dword input_size;                // 0x4738  samples, history included
	dword input_count;              // 0x473c
	int field_4740;                 // 0x4740
	int history;                    // 0x4744  samples kept in front of the input
	short *field_4748;              // 0x4748
	short *field_474c;              // 0x474c  field_4748 + history
	short *field_4750;              // 0x4750
	short *field_4754;              // 0x4754  field_4750 + history
	int field_4758;                 // 0x4758
	float *field_475c;              // 0x475c
	float *field_4760;              // 0x4760  field_475c + history
	float field_4764[7];            // 0x4764
	int field_4780;                 // 0x4780
	void *field_4784;               // 0x4784
	word field_4788;                // 0x4788  order of the linear prediction
	word order;                     // 0x478a
	dword window_size;              // 0x478c
	float field_4790;               // 0x4790
	float lag_window[17];           // 0x4794
	float window[0x400];            // 0x47d8
	word field_57d8;                // 0x57d8
	word field_57da;                // 0x57da
	word field_57dc[10];            // 0x57dc  indices of the spectrum
	word field_57f0[10];            // 0x57f0  their widths
	float **field_5804;             // 0x5804
	float **field_5808;             // 0x5808
	float **field_580c;             // 0x580c
	float **field_5810;             // 0x5810
	float **field_5814;             // 0x5814
	float field_5818[16];           // 0x5818
	float field_5858[16];           // 0x5858
	float field_5898[16];           // 0x5898
	s_wmav_pcp pcp;                 // 0x58d8
	s_wmav_sub_pcp *sub_pcp;        // 0x5930
	int sub_pcp_count;              // 0x5934
	int max_lag;                    // 0x5938
	int min_lag;                    // 0x593c
	float field_5940;               // 0x5940
	float field_5944;               // 0x5944
	float field_5948[5];           // 0x5948
	float field_595c;               // 0x595c
	float *field_5960;              // 0x5960  pitch of each frame
	byte unknown_5964[4];
	float *field_5968;              // 0x5968
	byte *field_596c;               // 0x596c
	int *field_5970;                // 0x5970  class of each frame
	int field_5974;                 // 0x5974
	int field_5978;                 // 0x5978
	int field_597c;                 // 0x597c
	int field_5980;                 // 0x5980
	int field_5984;                 // 0x5984
	float *field_5988;              // 0x5988
	float field_598c;               // 0x598c
	byte unknown_5990[4];
	int field_5994;                 // 0x5994  max_lag + 8
	s_wmav_memory field_5998[1];    // 0x5998  state of the excitation search
	s_wmav_search *field_7150;      // 0x7150  one, or four at 8000 Hz
	s_wmav_bits *mode_bits;         // 0x7154  by mode
	int field_7158;                 // 0x7158
	float *field_715c;              // 0x715c
	float *output;                  // 0x7160
	int field_7164;                 // 0x7164
	int field_7168;                 // 0x7168
	word field_716c;                // 0x716c
	byte field_716e;                // 0x716e
	byte unknown_716f[1];
	int field_7170;                 // 0x7170
	word field_7174;                // 0x7174
	word field_7176;                // 0x7176
	float field_7178;               // 0x7178
	float field_717c;               // 0x717c
	word field_7180;                // 0x7180
	byte unknown_7182[2];
	s_wmav_encoder_functions music; // 0x7184
	void *music_encoder;            // 0x719c
	int field_71a0;                 // 0x71a0
	word field_71a4;                // 0x71a4
	byte unknown_71a6[2];
	int field_71a8;                 // 0x71a8
	word field_71ac;                // 0x71ac
	word field_71ae;                // 0x71ae
	float field_71b0[0x800];        // 0x71b0  end of the music
	int field_91b0[32];             // 0x91b0
	void *field_9230;               // 0x9230
	byte unknown_9234[0x10];
	dword field_9244;               // 0x9244  samples of a superframe
	int field_9248;               // 0x9248
	int field_924c;                 // 0x924c
	byte unknown_9250[4];
	void *real_fft;                 // 0x9254
	void *complex_fft;              // 0x9258
	s_wmav_time_stamp *time_stamps; // 0x925c
	word time_stamp_count;          // 0x9260
	byte unknown_9262[6];
	int64 superframe_times[0x640];  // 0x9268
} s_wmav_encoder;

typedef struct s_wmav_decoder   // 0xfc8 bytes: state of the decoder
{
	dword samples_per_second;       // 0x0
	word field_4;                   // 0x4  channels
	word field_6;                   // 0x6
	word field_8;                   // 0x8  bytes of a sample
	word field_a;                   // 0xa  samples of a frame
	word field_c;                   // 0xc  frames of a superframe
	word field_e;                   // 0xe
	dword field_10;                 // 0x10
	int field_14;                   // 0x14
	int field_18;                   // 0x18
	int field_1c;                   // 0x1c
	int field_20;                   // 0x20
	int field_24;                   // 0x24
	int state;                      // 0x28
	int field_2c;                   // 0x2c  what comes next in the bit stream
	int music;                      // 0x30
	int ready;                      // 0x34
	int field_38;                   // 0x38
	int field_3c;                   // 0x3c
	int field_40;                   // 0x40
	int field_44;                   // 0x44
	int field_48;                   // 0x48
	int field_4c;                   // 0x4c
	dword field_50;                 // 0x50
	int superframes;                // 0x54
	int field_58;                   // 0x58
	int field_5c;                   // 0x5c
	dword field_60;                 // 0x60
	dword field_64;                 // 0x64
	s_wmav_stream stream;           // 0x68
	void *field_8c;                 // 0x8c
	dword field_90;                 // 0x90
	int field_94;                   // 0x94
	int field_98;                   // 0x98
	word field_9c;                  // 0x9c  width of the packet number
	word packet_number;             // 0x9e
	short field_a0;                 // 0xa0  packet number of the last packet
	word field_a2;                  // 0xa2  width of the superframe count
	int field_a4;                   // 0xa4
	word field_a8;                  // 0xa8  width of the count of left over bits
	byte unknown_aa[2];
	dword field_ac;                 // 0xac
	word field_b0;                  // 0xb0
	byte unknown_b2[2];
	int field_b4;                   // 0xb4
	dword bits_used;                // 0xb8
	dword field_bc;                 // 0xbc  bits to skip in the next packet
	int field_c0;                   // 0xc0
	int field_c4;                   // 0xc4
	dword field_c8;                 // 0xc8
	word field_cc;                  // 0xcc
	word field_ce;                  // 0xce
	word field_d0;                  // 0xd0  parts of a frame
	word field_d2;                  // 0xd2  samples of a part
	word field_d4;                  // 0xd4  class of the frame
	word field_d6;                  // 0xd6
	short field_d8;                 // 0xd8  frame
	short mode_tree[25];            // 0xda
	word order;                     // 0x10c
	byte unknown_10e[2];
	float **field_110;              // 0x110
	float **field_114;              // 0x114
	float field_118[16];            // 0x118
	float field_158[16];            // 0x158
	float *field_198;               // 0x198
	word field_19c;                 // 0x19c
	word field_19e;                 // 0x19e
	word field_1a0;                 // 0x1a0
	word field_1a2;                 // 0x1a2
	int max_lag;                    // 0x1a4
	int min_lag;                    // 0x1a8
	short field_1ac;                // 0x1ac pitch
	word field_1ae;                 // 0x1ae
	word field_1b0;                 // 0x1b0
	word field_1b2;                 // 0x1b2
	word field_1b4;                 // 0x1b4
	word field_1b6[8];              // 0x1b6 pitch of each part
	word field_1c6[2];              // 0x1c6 pitch of each half
	short field_1ca;                // 0x1ca
	short field_1cc;                // 0x1cc
	short field_1ce;                // 0x1ce
	short field_1d0;                // 0x1d0
	short field_1d2;                // 0x1d2
	word field_1d4;               // 0x1d4
	short field_1d6;                // 0x1d6
	short field_1d8;                // 0x1d8
	byte unknown_1da[2];
	float *field_1dc;               // 0x1dc
	int field_1e0;                  // 0x1e0
	word field_1e4;                 // 0x1e4 0 no pitch, 2 pitch per part
	word field_1e6;                 // 0x1e6
	word field_1e8;                 // 0x1e8
	short field_1ea;                // 0x1ea first window
	short field_1ec;                // 0x1ec
	word field_1ee;                 // 0x1ee width of a window
	word field_1f0;                 // 0x1f0 windows in each half
	word field_1f2;                 // 0x1f2
	short field_1f4;                // 0x1f4 first window of each half, 0xff01 none
	short field_1f6;                // 0x1f6
	word field_1f8;                 // 0x1f8
	word field_1fa;                 // 0x1fa
	float field_1fc[8];             // 0x1fc
	float field_21c[16];            // 0x21c
	float *field_25c;               // 0x25c
	float *field_260;               // 0x260
	int field_264;                  // 0x264
	int field_268;                  // 0x268
	dword field_26c;                // 0x26c
	int field_270;                  // 0x270
	short *samples;                 // 0x274
	int field_278;                  // 0x278
	int sample_read;                // 0x27c
	int sample_count;               // 0x280
	int field_284;                  // 0x284
	word field_288;                 // 0x288
	byte unknown_28a[2];
	int field_28c;                  // 0x28c
	word field_290;                 // 0x290
	word field_292;                 // 0x292
	float field_294;                // 0x294
	word field_298;                 // 0x298
	word field_29a;                 // 0x29a
	word field_29c;                 // 0x29c
	word unknown_29e;
	dword field_2a0[0x307];         // 0x2a0
	float field_ebc;                // 0xebc
	byte field_ec0;                 // 0xec0
	byte unknown_ec1[3];
	int field_ec4;                  // 0xec4
	int field_ec8;                  // 0xec8
	float field_ecc;                // 0xecc
	int field_ed0;                  // 0xed0
	float field_ed4[32];            // 0xed4
	short *field_f54;               // 0xf54
	word field_f58;                 // 0xf58
	byte unknown_f5a[2];
	void *music_decoder;            // 0xf5c
	int field_f60;                  // 0xf60
	int field_f64;                  // 0xf64
	int field_f68;                  // 0xf68
	int field_f6c;                  // 0xf6c
	int unknown_f70;
	void *real_fft;                 // 0xf74
	void *complex_fft;              // 0xf78
	int unknown_f7c;
	int64 time;                     // 0xf80
	int64 field_f88;                // 0xf88
	int64 field_f90;                // 0xf90  samples since time
	int field_f98;                  // 0xf98
	int field_f9c;                  // 0xf9c
	int field_fa0;                  // 0xfa0
	s_wmav_decoder_functions functions;// 0xfa4
	byte unknown_fc4[4];
} s_wmav_decoder;

// memory
void *function_33e14b(dword size);
void function_33e157(void *block);
// bit streams
void prvInsertBits(byte *to, int position, dword value, int count);
void prvMoveBits(const byte *from, int from_position, byte *to, int to_position, int count);
dword prvExtractBits(const byte *from, int position, int count);
// tables
const s_wmav_rate *prvGetRateEntry(dword samples_per_second, int channels, dword bytes_per_second);
const s_wmav_mode_tree *prvGetSpeechModeTreeInfo(dword samples_per_second, dword bytes_per_second, int mode);
const s_wmav_postfilter *prvGetPostfilterInfo(dword samples_per_second, dword bytes_per_second, int mode);
HRESULT prvCheckFormat(s_wmav_format *format);
HRESULT prvCheckConfig(dword *samples_per_second, word *channels, dword *bytes_per_second, word *field_a, word *field_18, int *mode);
void prvSetFuncPtrWMAENC(s_wmav_encoder_functions *functions);
