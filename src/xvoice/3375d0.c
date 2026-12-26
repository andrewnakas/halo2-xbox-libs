// Low-rate speech codec: information, encoding and decoding of one frame, creating and releasing a codec.
// @flags /O2
#include "nelly_lib.h"

double ceil(double);
char *strcpy(char *, const char *);

short NellyInitEncodeSC3(s_nelly_encoder **state, dword value, dword mode);
short NellyFreeEncodeSC3(s_nelly_encoder **state);
short NellyInitDecodeSC3(s_nelly_decoder **state, dword value, dword mode);
short NellyFreeDecodeSC3(s_nelly_decoder **state);
short NellyinitFadeSC(s_nelly_fade **fade);
short NellyfreeFadeSC(s_nelly_fade **fade);
void NellyFadeSC(s_nelly_fade *fade, s_nelly_params *params);
int GetCurrentFrameStateSC(s_nelly_fade *fade);
void UpdateFadeStateSC(s_nelly_fade *fade, int request);
byte voxGetDecReqDataFlagSC(s_nelly_decoder *state);
short NellyEncodeSC(void *input, s_nelly_encoder *state, s_nelly_params *params, int downsample);
void NellyQuantSC3(s_nelly_codes *codes, s_nelly_encoder *state, s_nelly_params *params);
void NellyPackSC3(s_nelly_codes *codes, byte *data, word *position, byte *bits, int size, int check);
void NellyUnPackSC3(s_nelly_codes *codes, byte *data, dword *position, byte *bits, word size, word *check);
void NellyUnQuantSC3(s_nelly_codes *codes, s_nelly_decoder *state, s_nelly_params *params);
void NellyDecodeSC(s_nelly_decoder *state, s_nelly_params *params, void *output, dword *size, float *a, float *b);
int nciSeekForwardSC(s_nci_codec *codec, s_nci_io *io, int count, dword *position, byte *bits);
void copyCBuf2LBuf(byte *data, word *position, byte *bits, int size, dword count, byte *out);

short function_337e70(s_nci_functions **functions);

int nciGetInfoSCMR3200(s_nci_info *info)
{
	info->field_0 = 4;
	strcpy(info->version, "SC.01.08.00");
	info->field_24 = 0x3000003;
	info->field_28 = 0x3010003;
	info->samples_per_second = 8000;
	info->bits_per_sample = 16;
	info->samples_per_frame = 160;
	info->bits_per_second = 3200;
	info->field_3c = 64;
	info->field_40 = 64;
	info->field_44 = 64;
	info->field_48 = (word)ceil(145.0 / 160.0);
	info->field_4a = info->field_48 * 160 - 145;
	info->field_32 = 1;
	info->field_34 = 1;
	return 0;
}

int nciEncodeSCMR3200(s_nci_codec *codec, s_nci_io *io, const s_voice_font_block *font)
{
	s_nelly_params params;
	s_nelly_encoder *state;
	int result;

	if (io == 0)
		return NCI_ERROR_POINTER;
	if (io->output == 0)
		return NCI_ERROR_OUTPUT;
	if (io->input == 0)
		return NCI_ERROR_INPUT;
	if (io->field_e >= io->field_c)
		return NCI_ERROR_FIELD_E;
	if (io->field_12 >= io->field_c)
		return NCI_ERROR_FIELD_12;
	if (io->field_10 > 7)
		return NCI_ERROR_FIELD_10;
	if (io->field_14 > 7)
		return NCI_ERROR_FIELD_14;
	if (codec == 0 || codec->magic != 0xface)
		return NCI_ERROR_HANDLE;
	if (codec->type != 10)
		return NCI_ERROR_NOT_ENCODER;
	state = codec->state.encoder;
	if (font == 0)
		state->use_font = 0;
	else
	{
		s_voice_font local;

		state->use_font = 1;
		result = VFntCopyExpBlockToLocBlock(font, &local);
		if (result != 0)
			return result;
		SetVoiceFontCustomEncodeSCMR3200(state->font, &local);
	}
	{
		s_nelly_codes codes;

		NellyEncodeSC(io->input, codec->state.encoder, &params, 0);
		NellyQuantSC3(&codes, codec->state.encoder, &params);
		NellyPackSC3(&codes, io->output, &io->field_12, &io->field_14, io->field_c, 0);
	}
	return 0;
}

int nciEncodeSCMR3200WithDownsampling(s_nci_codec *codec, s_nci_io *io, const s_voice_font_block *font)
{
	s_nelly_params params;
	s_nelly_encoder *state;
	int result;

	if (io == 0)
		return NCI_ERROR_POINTER;
	if (io->output == 0)
		return NCI_ERROR_OUTPUT;
	if (io->input == 0)
		return NCI_ERROR_INPUT;
	if (io->field_e >= io->field_c)
		return NCI_ERROR_FIELD_E;
	if (io->field_12 >= io->field_c)
		return NCI_ERROR_FIELD_12;
	if (io->field_10 > 7)
		return NCI_ERROR_FIELD_10;
	if (io->field_14 > 7)
		return NCI_ERROR_FIELD_14;
	if (codec == 0 || codec->magic != 0xface)
		return NCI_ERROR_HANDLE;
	if (codec->type != 10)
		return NCI_ERROR_NOT_ENCODER;
	state = codec->state.encoder;
	if (font == 0)
		state->use_font = 0;
	else
	{
		s_voice_font local;

		state->use_font = 1;
		result = VFntCopyExpBlockToLocBlock(font, &local);
		if (result != 0)
			return result;
		SetVoiceFontCustomEncodeSCMR3200(state->font, &local);
	}
	{
		s_nelly_codes codes;

		NellyEncodeSC(io->input, codec->state.encoder, &params, 1);
		NellyQuantSC3(&codes, codec->state.encoder, &params);
		NellyPackSC3(&codes, io->output, &io->field_12, &io->field_14, io->field_c, 0);
	}
	return 0;
}

int nciDecodeSCMR3200(s_nci_codec *codec, s_nci_io *io, float *out)
{
	s_nelly_params params;
	s_nelly_codes codes;
	float b[13];
	float a[12];
	word check;
	dword position;
	byte bits;
	s_nelly_decoder *state;
	float *from;
	int result, i;

	if (codec == 0 || codec->magic != 0xface)
		return NCI_ERROR_HANDLE;
	if (codec->type != 11)
		return NCI_ERROR_NOT_DECODER;
	state = codec->state.decoder;
	codec->io = io;
	if (GetCurrentFrameStateSC(state->fade) != 0)
	{
		if (io == 0)
			return NCI_ERROR_POINTER;
		if (io->output == 0)
			return NCI_ERROR_OUTPUT;
		if (io->input == 0)
			return NCI_ERROR_INPUT;
		if (io->field_e >= io->field_c)
			return NCI_ERROR_FIELD_E;
		if (io->field_12 >= io->field_c)
			return NCI_ERROR_FIELD_12;
		if (io->field_10 > 7)
			return NCI_ERROR_FIELD_10;
		if (io->field_14 > 7)
			return NCI_ERROR_FIELD_14;
		if (voxGetDecReqDataFlagSC(state))
		{
			result = nciSeekForwardSC(codec, io, 1, &position, &bits);
			if (result != 0)
				return result;
			copyCBuf2LBuf(io->output, &io->field_e, &io->field_10, io->field_c, 64, state->packet);
		}
		position = 0;
		bits = 0;
		NellyUnPackSC3(&codes, state->packet, &position, &bits, 8, &check);
		NellyUnQuantSC3(&codes, state, &params);
	}
	else
	{
		if (io == 0)
			return NCI_ERROR_POINTER;
		if (io->input == 0)
			return NCI_ERROR_INPUT;
	}
	NellyFadeSC(state->fade, &params);
	NellyDecodeSC(state, &params, io->input, &io->field_4, a, b);
	i = voxGetDecReqDataFlagSC(state);
	UpdateFadeStateSC(state->fade, i);
	if (state->field_80 != 0)
	{
		*out = params.gain;
		from = b;
		for (i = 0; i < 12; i++)
			out[i + 1] = *from++;
		out += 13;
		from = a;
		for (i = 0; i < 12; i++)
			*out++ = *from++;
	}
	return 0;
}

static void free_functions(s_nci_functions **functions)
{
	if (functions != 0)
		NCISysFree(*functions, 0x8012);
}

int nciFreeEncodeSCMR3200(s_nci_codec **codec)
{
	s_nci_codec *block;

	if (codec == 0)
		return NCI_ERROR_POINTER;
	block = *codec;
	if (block == 0 || block->magic != 0xface)
		return NCI_ERROR_HANDLE;
	if (block->type != 10)
		return NCI_ERROR_NOT_DECODER;
	block->magic = 0;
	NellyFreeEncodeSC3(&block->state.encoder);
	free_functions(&block->functions);
	NCISysFree(block, 0x8010);
	*codec = 0;
	return 0;
}

int nciFreeDecodeSCMR3200(s_nci_codec **codec)
{
	s_nci_codec *block;
	s_nelly_decoder *state;

	if (codec == 0)
		return NCI_ERROR_POINTER;
	block = *codec;
	if (block == 0 || block->magic != 0xface)
		return NCI_ERROR_HANDLE;
	if (block->type != 11)
		return NCI_ERROR_NOT_DECODER;
	state = block->state.decoder;
	block->magic = 0;
	NellyfreeFadeSC(&state->fade);
	NCISysFree(state->packet, 0x8011);
	NellyFreeDecodeSC3(&block->state.decoder);
	free_functions(&block->functions);
	NCISysFree(block, 0x8010);
	return 0;
}

int nciInitEncodeSCMR3200(s_nci_codec **codec, dword mode)
{
	s_nci_codec *block;

	if (codec == 0)
		return NCI_ERROR_POINTER;
	*codec = 0;
	block = NCISysAlloc(sizeof(s_nci_codec), 0x8010);
	*codec = block;
	if (block == 0)
		return NCI_ERROR_MEMORY;
	block->type = 10;
	block->magic = 0xface;
	block->field_4 = 0x3000003;
	block->field_8 = 0x3010003;
	if (NellyInitEncodeSC3(&block->state.encoder, block->field_18, mode) != 0)
	{
		nciFreeEncodeSCMR3200(codec);
		return NCI_ERROR_MEMORY;
	}
	if (function_337e70(&block->functions) != 0)
	{
		nciFreeEncodeSCMR3200(codec);
		return NCI_ERROR_MEMORY;
	}
	return 0;
}

int nciInitDecodeSCMR3200(s_nci_codec **codec, dword mode)
{
	s_nci_codec *block;
	s_nelly_decoder *state;

	if (codec == 0)
		return NCI_ERROR_POINTER;
	block = NCISysAlloc(sizeof(s_nci_codec), 0x8010);
	*codec = block;
	if (block == 0)
		return NCI_ERROR_MEMORY;
	block->type = 11;
	block->magic = 0xface;
	if (NellyInitDecodeSC3(&block->state.decoder, block->field_18, mode) != 0)
	{
		nciFreeDecodeSCMR3200(codec);
		return NCI_ERROR_MEMORY;
	}
	state = block->state.decoder;
	if (NellyinitFadeSC(&state->fade) != 0)
	{
		nciFreeDecodeSCMR3200(codec);
		return NCI_ERROR_MEMORY;
	}
	state->packet = NCISysAlloc(9, 0x8011);
	if (state->packet == 0)
		return NCI_ERROR_MEMORY;
	if (function_337e70(&block->functions) != 0)
		return NCI_ERROR_MEMORY;
	return 0;
}

short function_337e70(s_nci_functions **functions)
{
	*functions = NCISysAlloc(sizeof(s_nci_functions), 0x8012);
	if (*functions == 0)
		return 1;
	(*functions)->get_info = nciGetInfoSCMR3200;
	(*functions)->encode = nciEncodeSCMR3200;
	(*functions)->init_encode = nciInitEncodeSCMR3200;
	(*functions)->free_encode = nciFreeEncodeSCMR3200;
	(*functions)->decode = nciDecodeSCMR3200;
	(*functions)->init_decode = nciInitDecodeSCMR3200;
	(*functions)->free_decode = nciFreeDecodeSCMR3200;
	return 0;
}
