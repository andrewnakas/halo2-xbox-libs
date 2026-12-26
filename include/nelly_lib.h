// Low-rate speech codec ("SCMR3200", "Nelly"): blocks and states shared by its C sources.
#pragma once
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;

enum
{
	NCI_ERROR_MEMORY = 6000,
	NCI_ERROR_TABLES = 6005,
	NCI_ERROR_HANDLE = 6100,
	NCI_ERROR_NOT_ENCODER = 6110,
	NCI_ERROR_NOT_DECODER = 6115,
	NCI_ERROR_INPUT = 6125,
	NCI_ERROR_OUTPUT = 6130,
	NCI_ERROR_FIELD_10 = 6135,
	NCI_ERROR_FIELD_14 = 6140,
	NCI_ERROR_FIELD_E = 6145,
	NCI_ERROR_FIELD_12 = 6150,
	NCI_ERROR_POINTER = 6170,
	NCI_ERROR_FONT_CHECK = 6602,
	NCI_ERROR_MASK = 6650,
	NCI_ERROR_FONT = 6651
};

typedef struct                  // 0x18 bytes: one call of the encoder or decoder
{
	void *input;                 // 0x0   samples
	dword field_4;               // 0x4   samples written by the decoder
	byte *output;                // 0x8   bit stream
	word field_c;                // 0xc   size of the bit stream
	word field_e;                // 0xe   read position, bytes
	byte field_10;               // 0x10  read position, bits
	byte unknown_11;
	word field_12;               // 0x12  write position, bytes
	byte field_14;               // 0x14  write position, bits
	byte unknown_15[3];
} s_nci_io;

typedef struct                  // 0x4c bytes: what the codec is
{
	word field_0;
	char version[34];            // 0x2
	dword field_24, field_28;
	word samples_per_second;     // 0x2c
	word bits_per_sample;        // 0x2e
	word samples_per_frame;      // 0x30
	word field_32, field_34;
	word unknown_36;
	dword bits_per_second;       // 0x38
	dword field_3c, field_40, field_44;
	word field_48, field_4a;
} s_nci_info;

typedef struct                  // 0x54 bytes: voice mask as the codec uses it
{
	word field_0;
	word unknown_2;
	dword field_4;               // check sum
	word field_8, field_a;
	float field_c;
	float field_10, field_14, field_18, field_1c, field_20, field_24, field_28;
	dword unknown_2c[3];
	float field_38, field_3c;
	word field_40, field_42, field_44;
	word unknown_46;
	float field_48, field_4c, field_50;
} s_voice_font;

typedef struct                  // 0x48 bytes: voice mask as the caller keeps it
{
	word field_0;
	word unknown_2;
	dword field_4;               // check sum
	word field_8, field_a;
	float field_c, field_10, field_14, field_18, field_1c, field_20, field_24, field_28, field_2c, field_30;
	word field_34, field_36, field_38;
	word unknown_3a;
	float field_3c, field_40, field_44;
} s_voice_font_block;

typedef struct { float field_0, field_4, field_8, field_c; } s_voice_mask;

typedef struct                  // 0x44 bytes: the 17 values that are packed for a frame
{
	int gain;                    // 0x0
	int field_4;                 // 0x4   voicing
	int pitch;                   // 0x8
	int field_c[13];             // 0xc
	int check;                   // 0x40
} s_nelly_codes;

typedef struct                  // 0xb4 bytes: speech parameters of a frame
{
	float field_0;               // 0x0   first half of the frame: pitch
	float field_4[9];            // 0x4   voicing
	float field_28;              // 0x28  second half: pitch
	float field_2c[9];           // 0x2c  voicing
	float gain;                  // 0x50
	float field_54[12];          // 0x54  spectrum
	float field_84[12];          // 0x84
} s_nelly_params;

typedef struct { float pitch; float voicing[9]; } s_nelly_half;   // field_0 or field_28 of s_nelly_params and what follows

typedef struct s_circular_buffer s_circular_buffer;

typedef struct                  // 0x54 bytes
{
	s_circular_buffer *input;    // 0x0
	void *preprocess;            // 0x4
	int field_8;
	int unknown_c;
	void *pitch_state;           // 0x10
	void *vocal_fry;             // 0x14
	void *onset;                 // 0x18
	int field_1c;
	int field_20;
	int field_24;
	int field_28;
	float field_2c;
	float field_30;              // 0x30  voicing of the last frame
	float field_34;              // 0x34  pitch of the last frame
	float field_38;
	float field_3c;
	dword field_40;
	int use_font;                // 0x44
	s_voice_font *font;          // 0x48
	int unknown_4c[2];
} s_nelly_encoder;

typedef struct                  // 0x14 bytes: fades the voice out when frames are missing
{
	int field_0;
	int field_4;
	float gain;                  // 0x8
	float *spectrum;             // 0xc
	int field_10;
} s_nelly_fade;

typedef struct                  // 0x94 bytes
{
	s_nelly_fade *fade;          // 0x0
	byte *packet;                // 0x4
	void *high_frequency;        // 0x8
	float *field_c;
	float *field_10;
	int field_14;
	int field_18;
	float *field_1c;             // 0x1c  65 values
	float *field_20;             // 0x20  65 values
	float field_24;
	float field_28[10];          // 0x28
	dword field_50;
	int unknown_54;
	float field_58, field_5c;
	int field_60;
	float field_64;
	int unknown_68;
	int field_6c, field_70, field_74, field_78, field_7c;
	int field_80;
	int field_84, field_88, field_8c, field_90;
} s_nelly_decoder;

struct s_nelly_setup            // what the caller may attach to a codec
{
	byte unknown_00[0x44];
	int *steps;                  // 0x44: distances from frame to frame, 0 at the end
};

struct s_nci_codec;
typedef struct                  // 0x1c bytes: the entries of the codec
{
	int (*get_info)(s_nci_info *);
	int (*encode)(struct s_nci_codec *, s_nci_io *, const s_voice_font_block *);
	int (*decode)(struct s_nci_codec *, s_nci_io *, float *);
	int (*init_encode)(struct s_nci_codec **, dword);
	int (*init_decode)(struct s_nci_codec **, dword);
	int (*free_encode)(struct s_nci_codec **);
	int (*free_decode)(struct s_nci_codec **);
} s_nci_functions;

typedef struct s_nci_codec      // 0x2c bytes
{
	dword magic;                 // 0x0   0xface
	dword field_4, field_8;
	byte type;                   // 0xc   10 encoder, 11 decoder
	union
	{
		s_nelly_encoder *encoder;
		s_nelly_decoder *decoder;
	} state;                     // 0x10
	int unknown_14;
	dword field_18;
	s_nci_io *io;                // 0x1c
	int unknown_20;
	s_nci_functions *functions;  // 0x24
	struct s_nelly_setup *unknown_28;
} s_nci_codec;

// position in a bit stream
typedef struct                  // 0x18 bytes
{
	byte *data;                  // 0x0
	word size;                   // 0x4
	word *read;                  // 0x8   next byte to read
	byte *read_bit;              // 0xc
	word *write;                 // 0x10  next byte to write
	byte *write_bit;             // 0x14
} s_bit_buffer;

int nciGetInfoSCMR3200(s_nci_info *info);
int nciEncodeSCMR3200(s_nci_codec *codec, s_nci_io *io, const s_voice_font_block *font);
int nciEncodeSCMR3200WithDownsampling(s_nci_codec *codec, s_nci_io *io, const s_voice_font_block *font);
int nciDecodeSCMR3200(s_nci_codec *codec, s_nci_io *io, float *out);
int nciInitEncodeSCMR3200(s_nci_codec **codec, dword mode);
int nciInitDecodeSCMR3200(s_nci_codec **codec, dword mode);
int nciFreeEncodeSCMR3200(s_nci_codec **codec);
int nciFreeDecodeSCMR3200(s_nci_codec **codec);
word nciCreateVoiceFontSCMR3200(s_voice_font_block *font, const s_voice_mask *mask);

void *NCISysAlloc(dword size, dword tag);
void NCISysFree(void *block, dword tag);

word VFntInitializeVoiceFontBlock(const s_voice_mask *mask, s_voice_font *font);
word VFntCopyLocBlockToExpBlock(const s_voice_font *from, s_voice_font_block *to);
word VFntCopyExpBlockToLocBlock(const s_voice_font_block *from, s_voice_font *to);
word SetVoiceFontCustomEncodeSCMR3200(s_voice_font *to, const s_voice_font *from);
