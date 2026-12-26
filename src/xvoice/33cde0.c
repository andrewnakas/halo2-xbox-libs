// SCMR3200 speech codec: setting up the decoder, decoding one frame, and finding the next frame in the ring buffer.
// @flags /O2
#include "nelly_lib.h"

void *__cdecl memcpy(void *, const void *, unsigned int);
word NellyInitHFRegen(void **out);
word NellyFreeHFRegen(void **regen);
int ippNellyInit(void);
int ippNellyInitRealFft(void);
void ippNellyFreeRealFft(void);
void PreOutputManagerSC(float *output, int count, int);
void PostOutputManagerSC(float *output, int *output_count, int count, int, int);
void NellyAskToEnv(float *lsp, float gain, float *magnitude, float *phase, int, int);
void SubFrameSynth(s_nelly_decoder *decoder, s_nelly_params *params, float *output, float *magnitude, float *phase, int *count);
int BitUnpackCBuffer(s_bit_buffer *bits, byte *out, int count);
extern int data_4188a8[];

word NellyInitDecodeSC3(s_nelly_decoder **out, int mode, int want_parameters)
{
	s_nelly_decoder *decoder = NCISysAlloc(sizeof(s_nelly_decoder), 0x8005);

	*out = decoder;
	if (decoder == 0)
		return 1;
	decoder->field_50 = mode;
	if (want_parameters)
		decoder->field_80 = 1;
	decoder->field_c = NCISysAlloc(0x140, 0x8002);
	if (decoder->field_c == 0)
		return 1;
	decoder->field_10 = NCISysAlloc(0x280, 0x8003);
	if (decoder->field_10 == 0)
		return 1;
	if (NellyInitHFRegen(&decoder->high_frequency))
		return 1;
	decoder->field_58 = 1.0f;
	decoder->field_5c = 1.0f;
	decoder->field_60 = 1;
	decoder->field_64 = 80.0f;
	decoder->field_84 = 1;
	decoder->field_88 = 1;
	decoder->field_18 = 1;
	decoder->field_1c = NCISysAlloc(65 * sizeof(float), 0x8004);
	if (decoder->field_1c == 0)
		return 1;
	decoder->field_20 = NCISysAlloc(65 * sizeof(float), 0x8004);
	if (decoder->field_20 == 0)
		return 1;
	decoder->field_24 = 100.0f;
	decoder->field_28[0] = 100.0f;
	if (ippNellyInit())
		return NCI_ERROR_TABLES;
	if (ippNellyInitRealFft())
		return 1;
	return 0;
}

word NellyFreeDecodeSC3(s_nelly_decoder **out)
{
	s_nelly_decoder *decoder = *out;

	if (decoder != 0)
	{
		NCISysFree(decoder->field_c, 0x8002);
		NCISysFree(decoder->field_10, 0x8003);
		NellyFreeHFRegen(&decoder->high_frequency);
		NCISysFree(decoder->field_1c, 0x8004);
		NCISysFree(decoder->field_20, 0x8004);
		NCISysFree(decoder, 0x8005);
	}
	ippNellyFreeRealFft();
	return 0;
}

static void function_33cf60(s_nelly_decoder *decoder)
{
	if (decoder->field_60)
	{
		decoder->field_5c = decoder->field_58;
		decoder->field_70 = decoder->field_6c;
		if (decoder->field_6c == 0 && (decoder->field_78 == 0 || decoder->field_74 != 0))
			decoder->field_7c = 0;
		else
			decoder->field_7c = 1;
		if (decoder->field_74 != 0)
			decoder->field_78++;
		else
			decoder->field_78 = 0;
		decoder->field_6c = 0;
		decoder->field_74 = 0;
		decoder->field_60 = 0;
	}
}

static void function_33cfb0(s_nelly_decoder *decoder, const s_nelly_params *params, const float *magnitude, const float *phase)
{
	int i;

	if (decoder->field_60)
	{
		for (i = 0; i < 2; i++)
			(&decoder->field_84)[i] = (&decoder->field_8c)[i];
		for (i = 0; i < 2; i++)
			(&decoder->field_8c)[i] = 0;
		memcpy(decoder->field_1c, magnitude, 65 * sizeof(float));
		memcpy(decoder->field_20, phase, 65 * sizeof(float));
		memcpy(decoder->field_28, &params->field_28, sizeof(decoder->field_28));
		decoder->field_24 = params->field_0;
	}
}

void NellyDecodeSC(s_nelly_decoder *decoder, s_nelly_params *params, int a3, int a4, int a5, int a6)
{
	float magnitude[65];
	float phase[65];
	float *output;
	int count = 0;

	function_33cf60(decoder);
	PreOutputManagerSC(decoder->field_10, decoder->field_14, a3);
	output = decoder->field_10;
	NellyAskToEnv(params->field_54, params->gain, magnitude, phase, a5, a6);
	SubFrameSynth(decoder, params, output, magnitude, phase, &count);
	PostOutputManagerSC(decoder->field_10, &decoder->field_14, count, a3, a4);
	function_33cfb0(decoder, params, magnitude, phase);
}

void copyCBuf2LBuf(byte *data, word *position, byte *bit, word size, dword count, byte *out)
{
	s_bit_buffer bits;

	bits.size = size;
	bits.read = position;
	bits.read_bit = bit;
	bits.data = data;
	while (count >= 8)
	{
		BitUnpackCBuffer(&bits, out, 8);
		out++;
		count -= 8;
	}
	BitUnpackCBuffer(&bits, out, (short)count);
}

word seekForward(byte *data, int read, int write, int size, int count, int *steps);

dword nciSeekForwardSC(s_nci_codec *codec, s_nci_io *io, word count, word *position, byte *bit)
{
	int *steps = 0;
	word found;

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
	if (codec != 0 && codec->magic == 0xface)
	{
		if (codec->unknown_28 != 0 && codec->unknown_28->steps != 0)
			steps = codec->unknown_28->steps;
		found = seekForward(io->output, io->field_e, io->field_12, io->field_c, count, steps);
		if (found == 0xffff)
			return 0x180b;
		if (found == 0xfffe)
			return 0x1829;
		*position = found;
		*bit = 0;
		return 0;
	}
	return NCI_ERROR_HANDLE;
}

byte voxGetDecReqDataFlagSC(s_nelly_decoder *decoder)
{
	return (byte)decoder->field_60;
}

float NellyGetDecPrevPvSC(s_nelly_decoder *decoder)
{
	return decoder->field_28[1];
}

float NellyGetDecPrevPitchSC(s_nelly_decoder *decoder)
{
	return decoder->field_28[0];
}

word seekForward(byte *data, int read, int write, int size, int count, int *steps)
{
	int passed;
	int *step;
	int last;
	int rest;

	if (read == write)
		return 0xffff;
	passed = write > read;
	if (steps == 0)
		steps = data_4188a8;
	while (count > 0)
	{
		count--;
		step = steps;
		do
		{
			
			rest = size - read;
			if (rest <= *step)
			{
				if (write > read)
					return 0xffff;
				read = *step - rest;
				passed = 1;
			}
			else
				read += *step;
			step++;
			if (passed && read > write)
				return 0xffff;
			if (read != 0)
				last = data[read - 1] & 0x80;
			else
				last = data[size - 1] & 0x80;
			if (*step == 0 && last)
				return 0xfffe;
			if (write == read)
			{
				if (last)
					return 0xffff;
				break;
			}
		} while (last);
	}
	return read;
}
