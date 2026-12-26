// The header of a payload, the decoder's entries for the parser, and the decoder's control: packets, frames and blocks,
// the state of the channels, and the setup of a decoder for a stream.
// @flags /O1 /Oi /Ob1
#include "wmadec_lib.h"

#define READ_PACKET(at, count) function_387cea(stream, stream->packet_reader, (at), (count), &data)

extern const dword data_392c18[], data_39b898[], data_39bc50[];
extern const dword data_395f70[], data_39ec78[], data_39f1a8[];
extern const dword data_3932e8[], data_39c6d8[], data_39d148[];

dword __stdcall function_389dcb(s_stream *stream)
{
	s_packet_header *header = &stream->header;
	s_payload_header *payload = &stream->payload;
	byte *data;
	dword size;
	word total = 0;
	dword offset;

	if (stream == 0)
		return 2;
	if (READ_PACKET(stream->packet + header->parse_offset, 2) != 2)
		return 3;
	payload->payload_offset = (word)header->parse_offset;
	payload->payload_stream = data[0] & 3;
	payload->object_number = data[1];
	switch (header->offset_type)
	{
	case 1:
		READ_PACKET(stream->packet + header->parse_offset + 2, 1);
		payload->object_offset = *data;
		break;
	case 2:
		READ_PACKET(stream->packet + header->parse_offset + 2, 2);
		payload->object_offset = *(word *)data;
		break;
	case 3:
		READ_PACKET(stream->packet + header->parse_offset + 2, 4);
		payload->object_offset = *(dword *)data;
		break;
	}
	offset = header->offset_size + 2;
	READ_PACKET(stream->packet + header->parse_offset + offset, 1);
	payload->replicated_size = *data;
	payload->object_time = 0xffffffff;
	if (payload->replicated_size == 1)
	{
		payload->object_size = 0;
		payload->object_time = payload->object_offset;
		payload->object_offset = 0;
		payload->is_compressed = 1;
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 3);
		if (data[0] > 0)
		{
			if (header->has_many_payloads)
				total = *(word *)(data + 1);
			else
				total = 0;
		}
	}
	else if (payload->replicated_size >= 8)
	{
		READ_PACKET(stream->packet + header->parse_offset + offset + 1, 8);
		payload->object_size = *(dword *)data;
		payload->object_time = *(dword *)(data + 4);
		payload->is_compressed = 0;
	}
	payload->payload_header_size = payload->replicated_size + header->offset_size + 3;
	if (header->has_many_payloads)
	{
		switch (header->payload_length_type)
		{
		case 1:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 1);
			size = *data;
			break;
		case 2:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 2);
			size = *(word *)data;
			break;
		case 3:
			READ_PACKET(stream->packet + header->parse_offset + payload->payload_header_size, 4);
			size = *(dword *)data;
			break;
		}
	}
	else
	{
		if (header->packet_length > 0)
			size = header->packet_length - header->padding - payload->payload_header_size - header->parse_offset;
		else
			size = stream->packet_size - header->padding - payload->payload_header_size - header->parse_offset;
	}
	if (total == 0)
		total = (word)size;
	payload->payload_size = (word)size;
	payload->payload_header_size += (word)(header->payload_length_size + size);
	payload->sub_payload_total = total;
	header->parse_offset += payload->payload_header_size;
	if (header->parse_offset > stream->packet_size
		|| (header->parse_offset == stream->packet_size && stream->payload_index < header->payload_count - 1))
		return 6;
	return 0;
}

long __stdcall function_38a0c5(s_decoder_handle **out, void *context, data_callback read, word version, word block_samples,
	word sample_rate, word channels, word byte_rate, word block_size, word options, dword field_28)
{
	long result;
	s_decoder_handle *handle = (s_decoder_handle *)malloc(sizeof(s_decoder_handle));

	if (handle == 0)
		return 0x8007000e;
	handle->decoder = function_38a21a(0, 0);
	if (handle->decoder == 0)
		return 0x8007000e;
	result = function_38ae77(handle->decoder, version, block_samples, sample_rate, channels, byte_rate, block_size, options,
		field_28, read, context, 0);
	if (result == 0x80040000)
		return 0x80040000;
	if (result < 0)
		return 0x80004005;
	*out = handle;
	return 0;
}

long __stdcall function_38a13f(s_decoder_handle **out)
{
	s_decoder_handle *handle = *out;

	if (handle != 0)
	{
		if (handle->decoder != 0)
		{
			function_38a1f6(handle->decoder);
			handle->decoder = 0;
		}
		free(handle);
		*out = 0;
	}
	return 0;
}

long __stdcall function_38a16b(s_decoder_handle *handle)
{
	if (handle == 0 || handle->decoder == 0)
		return 0x80070057;
	return function_38a4af(handle->decoder);
}

long __stdcall function_38a189(s_decoder_handle *handle)
{
	if (handle == 0 || handle->decoder == 0)
		return 0x80070057;
	return function_38a4e3(handle->decoder);
}

long __stdcall function_38a1a7(s_decoder_handle *handle)
{
	word count;

	if (handle == 0 || handle->decoder == 0)
		return 0x80070057;
	return function_38a6bd(handle->decoder, &count);
}

long __stdcall function_38a1cc(s_decoder_handle *handle, word *count, short *to, dword size)
{
	if (handle == 0 || handle->decoder == 0)
		return 0x80070057;
	return function_38a855(handle->decoder, count, to, size);
}

void __stdcall function_38a1f6(s_decoder *decoder)
{
	function_38b182(2, 0, 0);
	function_38b43f(decoder->codec);
	decoder->codec = 0;
	function_38b192(decoder);
}

s_decoder *__stdcall function_38a21a(dword a, dword b)
{
	s_decoder *decoder;

	function_38b182(0, a, b);
	decoder = (s_decoder *)function_38b185(sizeof(s_decoder));
	if (decoder == 0)
		return 0;
	decoder->codec = 0;
	decoder->is_packet_lost = 0;
	decoder->frames_left = 0;
	decoder->data = 0;
	decoder->data_size = 0;
	decoder->state = 0;
	decoder->block_state = 0;
	decoder->header_state = 0;
	decoder->field_20 = 0;
	decoder->channel = 0;
	decoder->field_26 = 0;
	decoder->is_at_end = 0;
	decoder->is_frame_done = 1;
	memset(&decoder->bits, 0, sizeof(decoder->bits));
	decoder->field_168 = 0;
	decoder->field_16c = 0;
	decoder->field_170 = 0;
	decoder->field_174 = 0;
	decoder->field_178 = 0;
	decoder->field_17c = 0;
	decoder->field_180 = 0;
	decoder->field_184 = 0;
	decoder->field_188 = 0;
	decoder->field_18c = 0;
	decoder->field_190 = 0;
	decoder->field_194 = 0;
	decoder->decode_block = 0;
	decoder->read_values = 0;
	return decoder;
}

void __stdcall function_38a2d3(s_codec *codec)
{
	s_channel *channel;
	word frame = (word)codec->frame_samples;
	short *overlap = codec->samples + frame * codec->channel_count;
	short i;

	for (i = 0; i < codec->channel_count; i++)
	{
		channel = &codec->channels[i];
		channel->field_0 = 0;
		channel->field_4 = codec->field_3a8 + codec->field_350 * i;
		channel->code_lengths = 0;
		channel->table_18 = 0;
		channel->table_1c = 0;
		channel->field_20 = codec->last_line - codec->first_line;
		channel->is_coded = 0;
		channel->field_28 = 0;
		channel->spectrum = codec->spectra + codec->block_samples * i;
		channel->field_34 = 0;
		channel->position = codec->field_9c;
		channel->spectrum_middle = channel->spectrum + codec->block_samples / 2;
		channel->samples = codec->samples + i;
		channel->overlap = overlap + (frame >> 4) * i;
		channel->field_48 = channel->samples;
		channel->field_4c = 0;
		channel->field_50 = 0;
		channel->field_54 = 0;
		channel->field_58 = 0;
		channel->field_5c = 0;
		channel->output = channel->spectrum;
		channel->field_6c = 0.0f;
		if (codec->field_334 == 0)
		{
			channel->field_2c = codec->field_3e4 + codec->block_samples * i;
			channel->field_68 = codec->field_3e4 + codec->block_samples * i;
		}
		else
		{
			channel->field_2c = codec->channels[i].field_4;
			channel->field_68 = codec->channels[i].field_4;
		}
		channel->field_8 = 0;
		channel->field_c = 0;
		channel->field_10 = 0;
		channel->field_64 = 0;
		codec->channels[i].field_8 = codec->field_3d0 + codec->field_350 * i;
		codec->channels[i].field_c = codec->field_3d4 + codec->field_350 * i;
		codec->channels[i].field_10 = codec->field_3d8 + codec->field_350 * i;
		codec->channels[i].field_64 = codec->field_3dc + codec->field_350 * i;
	}
}

long __stdcall function_38a4af(s_decoder *decoder)
{
	s_codec *codec;

	if (decoder != 0)
	{
		codec = decoder->codec;
		function_38ce55(&decoder->bits);
		decoder->bits.packet_header = 0;
		if (codec->status == 5)
			codec->status = 1;
		codec->packet_number = -2;
	}
	return 0;
}

long __stdcall function_38a4e3(s_decoder *decoder)
{
	s_codec *codec;
	dword size;
	dword number, header;
	long skip = 0, result;
	long channels, samples, overlap;
	short i;

	decoder->state = 0;
	decoder->is_packet_lost = 0;
	decoder->frames_left = 1;
	if (decoder->codec->has_packet_headers)
	{
		while (decoder->bits.packet_header == 0)
		{
			function_38ce55(&decoder->bits);
			result = function_38ce6e(&decoder->bits, &size);
			if (result < 0)
				return result;
			if (decoder->is_at_end)
				return 0x80040004;
		}
		number = decoder->bits.packet_header >> 28;
		if (number - decoder->codec->packet_number != 1 && number - decoder->codec->packet_number + 16 != 1)
			decoder->is_packet_lost = 1;
		else
			decoder->is_packet_lost = 0;
		decoder->codec->packet_number = number;
		header = decoder->bits.packet_header;
		decoder->frames_left = (word)((header >> 24) & 0xf);
		skip = (header << 8) >> (29 - decoder->codec->field_8);
		if (skip == 0)
			function_38cffa(&decoder->bits);
		decoder->bits.packet_header = 0;
	}
	else
	{
		if (decoder->codec->packet_number < 0)
			decoder->codec->packet_number = decoder->bits.packet_header;
		if (decoder->bits.packet_header - decoder->codec->packet_number != 0)
			function_38cffa(&decoder->bits);
		while (decoder->bits.packet_header == decoder->codec->packet_number)
		{
			function_38ce55(&decoder->bits);
			result = function_38ce6e(&decoder->bits, &size);
			if (result < 0)
				return result;
			if (decoder->is_at_end)
				return 0x80040004;
		}
		decoder->codec->packet_number = decoder->bits.packet_header;
		if (decoder->is_at_end)
			return 0x80004005;
	}
	if (decoder->is_packet_lost)
	{
		codec = decoder->codec;
		channels = codec->channel_count;
		samples = channels * codec->frame_samples;
		size = samples * 2;
		overlap = samples / 8 + channels * 2;
		while (skip > 24)
		{
			result = function_38d1cd(&decoder->bits, 24);
			if (result < 0)
				return result;
			skip -= 24;
		}
		result = function_38d1cd(&decoder->bits, skip);
		if (result < 0)
			return result;
		for (i = 0; i < codec->channel_count; i++)
			codec->channels[i].position = (short)codec->field_394;
		if (codec->samples != 0)
			memset(codec->samples, 0, overlap + size);
		codec->field_50 = 1;
		codec->field_4c = 1;
	}
	return 0;
}

long __stdcall function_38a6bd(s_decoder *decoder, word *count)
{
	s_codec *codec = decoder->codec;
	long result = 0;
	dword size = 0;
	dword left;
	short i;

	*count = 0;
	if (decoder->is_at_end)
	{
		result = function_38ce6e(&decoder->bits, &left);
		if (result < 0)
			goto done;
	}
	for (;;)
	{
		switch (decoder->state)
		{
		case 0:
			decoder->codec->field_78 = 1;
			decoder->state = 1;
		case 1:
			decoder->codec->frame_count++;
			decoder->codec->block_index = 0;
			decoder->is_frame_done = 0;
			decoder->state = 2;
			if (decoder->frames_left == 0)
			{
				result = 4;
				goto done;
			}
			break;
		case 2:
			if (decoder->is_frame_done == 0)
			{
				for (i = 0; i < codec->channel_count; i++)
				{
					s_channel *channel = &codec->channels[i];
					if (channel->position != codec->field_394 && channel->position < codec->field_398)
					{
						result = 0x80040002;
						goto done;
					}
					function_38d3c3(codec, channel, 0);
					codec->channels[i].position = 0x7fff;
				}
				decoder->state = 3;
				decoder->block_state = 0;
				decoder->header_state = 0;
				decoder->channel = 0;
				decoder->field_26 = 0;
			}
			else
				decoder->state = 5;
		case 3:
			result = decoder->decode_block(decoder, &size);
			if (result < 0)
				goto done;
			if (decoder->block_state == 2)
				decoder->state = 4;
		case 4:
			function_38c773(codec, count);
			decoder->codec->block_index++;
		case 5:
			if (decoder->is_frame_done != 0)
			{
				if (codec->has_packet_headers)
				{
					memcpy(&codec->blocks, &codec->next_blocks, sizeof(s_blocks));
					memcpy(&codec->next_blocks, &codec->later_blocks, sizeof(s_blocks));
				}
				decoder->frames_left--;
				decoder->state = 1;
				if (decoder->frames_left <= 0)
					result = 4;
				goto done;
			}
			decoder->state = 2;
			goto done;
		}
	}
done:
	return result;
}

long __stdcall function_38a855(s_decoder *decoder, word *count, short *to, dword size)
{
	long result = 0;

	if (decoder->state == 1 || decoder->state == 2)
		result = function_38ca58(decoder->codec, count, to, size);
	else
		*count = 0;
	return result;
}

long __stdcall function_38a886(s_decoder *decoder, dword *size)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	s_channel *channel;
	float *left, *right;
	float a, b, scale;
	long i, n;

	switch (decoder->block_state)
	{
	case 0:
		result = function_38fb92(decoder, size);
		if (result < 0)
			break;
		if (decoder->header_state != 6)
			break;
		decoder->block_state = 1;
		decoder->codec->field_74 = 0;
		decoder->channel = 0;
		decoder->field_20 = 0;
	case 1:
		result = decoder->read_values(decoder, codec->channels, size);
		if (result < 0)
			break;
		decoder->block_state = 2;
	case 2:
		if (codec->status == 3)
		{
			for (i = 0; i < codec->channel_count; i++)
			{
				channel = &codec->channels[i];
				if (channel->is_coded)
					function_38c519(channel->field_0, channel->field_20, channel, codec->status);
			}
		}
		codec->gain = function_38c0d5(codec->field_344);
		for (i = 0; i < codec->channel_count; i++)
		{
			if (codec->channels[i].is_coded == 0)
				memset(codec->channels[i].output, 0, codec->block_samples * sizeof(float));
			else
			{
				result = codec->dequantize(codec, &codec->channels[i], codec->channels[i].field_2c);
				if (result < 0)
					goto done;
			}
		}
		if (codec->channel_count == 2 && codec->field_338 == 1 && (codec->channels[0].is_coded || codec->channels[1].is_coded))
		{
			left = codec->channels[0].spectrum;
			right = codec->channels[1].spectrum;
			for (n = codec->block_samples; n > 0; n--)
			{
				a = *left;
				b = *right;
				*left++ = a + b;
				*right++ = a - b;
			}
			codec->channels[0].is_coded = 1;
			codec->channels[1].is_coded = 1;
		}
		if (codec->field_30 == 0)
		{
			n = (codec->block_samples - codec->last_line) * sizeof(float);
			for (i = 0; i < codec->channel_count; i++)
				memset(codec->channels[i].spectrum + codec->last_line, 0, n);
		}
		if (codec->field_44 == 1)
			scale = codec->scale;
		else
			scale = 2.0f / codec->block_samples;
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			if (channel->is_coded)
				codec->transform(codec, channel->output, scale, 0);
			channel->field_4c = codec->field_358;
			channel->field_50 = codec->field_35c;
			channel->field_54 = codec->field_360;
			channel->field_58 = codec->field_364;
			channel->field_5c = codec->field_368;
		}
		break;
	}
done:
	return result;
}

long __stdcall function_38aaef(s_decoder *decoder, long size, long first, long second)
{
	s_codec *codec = decoder->codec;
	s_blocks *next = &codec->next_blocks;
	long index;
	if (size == 0)
	{
		decoder->is_frame_done = 1;
		return 0;
	}
	if (first != 0)
	{
		codec->blocks.count = 1;
		codec->blocks.sizes[0] = first;
	}
	if (second != 0)
	{
		next->starts[0] = 0;
		next->sizes[0] = second;
		next->count = 1;
	}
	index = codec->block_index;
	if (codec->next_blocks.starts[index] + codec->next_blocks.sizes[index] >= codec->frame_samples)
	{
		decoder->is_frame_done = 1;
		codec->later_blocks.starts[0] = 0;
		codec->later_blocks.sizes[0] = size;
		codec->later_blocks.count = 1;
	}
	else
	{
		next->starts[index + 1] = next->starts[index] + next->sizes[index];
		next->sizes[index + 1] = size;
		if (next->starts[index + 1] + size > codec->frame_samples)
			return 0x80040002;
		next->count++;
	}
	return 0;
}

long __stdcall function_38abac(s_decoder *decoder, dword *size)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	s_channel *channel;
	float *left, *right;
	float a, b, scale;
	long i, n;
	short k;

	switch (decoder->block_state)
	{
	case 0:
		result = function_38fb92(decoder, size);
		if (result < 0)
			break;
		codec->gain = function_38c0d5(codec->field_344);
		if (decoder->header_state != 6)
			break;
		for (k = 0; k < codec->channel_count; k++)
			memset(codec->channels[k].spectrum, 0, codec->last_line * sizeof(float));
		decoder->block_state = 1;
		decoder->codec->field_74 = (short)codec->first_line - 1;
		decoder->channel = 0;
		decoder->field_20 = 0;
	case 1:
		while (decoder->channel < codec->channel_count)
		{
			channel = &codec->channels[decoder->channel];
			if (channel->is_coded)
			{
				result = function_38c180(decoder->codec, decoder, channel, size);
				if (result < 0)
					return result;
			}
			if (codec->field_44 == 1)
			{
				*size += decoder->bits.bits_left & 7;
				decoder->bits.bits_left -= decoder->bits.bits_left & 7;
			}
			decoder->codec->field_74 = (short)codec->first_line - 1;
			decoder->channel++;
		}
		decoder->block_state = 2;
	case 2:
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			if (channel->is_coded)
			{
				channel->field_28 = 0;
				if (codec->status == 3)
					function_38c557(channel->spectrum, codec->block_samples, channel, codec->status);
			}
			else
			{
				memset(channel->output, 0, codec->block_samples * sizeof(float));
				channel->field_28 = 0;
			}
		}
		if (codec->channel_count == 2 && codec->field_338 == 1 && (codec->channels[0].is_coded || codec->channels[1].is_coded))
		{
			left = codec->channels[0].spectrum;
			right = codec->channels[1].spectrum;
			for (n = codec->last_line; n > 0; n--)
			{
				a = *left;
				b = *right;
				*left++ = a + b;
				*right++ = a - b;
			}
			codec->channels[0].is_coded = 1;
			codec->channels[1].is_coded = 1;
		}
		if (codec->field_44 == 1)
			scale = codec->scale;
		else
			scale = 2.0f / codec->block_samples;
		for (i = 0; i < codec->channel_count; i++)
		{
			channel = &codec->channels[i];
			if (channel->is_coded)
				codec->transform(codec, channel->output, scale, 0);
			channel->field_4c = codec->field_358;
			channel->field_50 = codec->field_35c;
			channel->field_54 = codec->field_360;
			channel->field_58 = codec->field_364;
			channel->field_5c = codec->field_368;
		}
		break;
	}
	return result;
}

// the reader used when the caller gives none: hands out the data the decoder holds, once
long __stdcall function_38ae2a(byte **data, dword *size, void *context, byte *copy)
{
	s_decoder *decoder = (s_decoder *)context;

	if (decoder == 0 || data == 0 || size == 0)
	{
		if (data != 0)
			*data = 0;
		if (size != 0)
			*size = 0;
		return 0x80070057;
	}
	if (decoder->data != 0)
	{
		*data = (byte *)decoder->data;
		*size = decoder->data_size;
		decoder->data = 0;
		decoder->data_size = 0;
	}
	return 3;
}

long __stdcall function_38ae77(s_decoder *decoder, dword version, dword block_samples, dword sample_rate, word channels,
	dword byte_rate, dword block_size, word options, dword field_28, data_callback read, void *context, dword *out)
{
	long result = 0;
	s_codec *codec = decoder->codec;
	long samples;
	long *frame = &samples;

	if (codec == 0)
	{
		codec = function_38b19f();
		if (codec != 0)
			decoder->codec = codec;
		else
		{
			result = 0x8007000e;
			goto done;
		}
	}
	codec->field_3f4 = function_38f46b;
	if (codec->status == 3)
		goto done;
	*frame = function_38b086(sample_rate, byte_rate * 8, channels, version);
	result = function_38caf0(codec, version, samples, sample_rate, channels, byte_rate, block_size, options, field_28);
	if (result < 0)
		goto done;
	function_38a2d3(codec);
	if (channels == 1)
		decoder->read_values = function_390118;
	else
		decoder->read_values = function_390138;
	function_38ce1a(&decoder->bits, codec->has_packet_headers);
	decoder->bits.decoder = decoder;
	if (read == 0)
	{
		read = function_38ae2a;
		context = decoder;
	}
	decoder->bits.read = read;
	decoder->bits.context = context;
	if (codec->has_packet_headers)
		decoder->bits.get_bits = function_38d0da;
	else
		decoder->bits.get_bits = function_38d059;
	if (codec->table_index == 3)
	{
		codec->channels[0].code_lengths = data_392c18;
		codec->channels[0].table_18 = data_39b898;
		codec->channels[0].table_1c = data_39bc50;
	}
	else if (codec->table_index == 1)
	{
		codec->channels[0].code_lengths = data_395f70;
		codec->channels[0].table_18 = data_39ec78;
		codec->channels[0].table_1c = data_39f1a8;
	}
	else if (codec->table_index == 2)
	{
		codec->channels[0].code_lengths = data_3932e8;
		codec->channels[0].table_18 = data_39c6d8;
		codec->channels[0].table_1c = data_39d148;
	}
	else
	{
		result = 0x80070057;
		goto done;
	}
	codec->blocks.count = 1;
	codec->blocks.sizes[0] = codec->frame_samples;
	codec->blocks.starts[0] = 0;
	codec->blocks.field_84 = -1;
	codec->blocks.field_88 = -1;
	memcpy(&codec->next_blocks, &codec->blocks, sizeof(s_blocks));
	memcpy(&codec->later_blocks, &codec->blocks, sizeof(s_blocks));
	codec->status = 3;
	codec->packet_number = -2;
	if (codec->field_334 != 0 && codec->field_30 == 0)
		decoder->decode_block = function_38abac;
	else
		decoder->decode_block = function_38a886;
	if (out != 0)
		*out = function_38b17f();
	function_38b182(1, 0, 0);
done:
	return result;
}

// the number of samples in a frame
long __stdcall function_38b086(long sample_rate, dword bit_rate, long channels, long version)
{
	long samples;
	dword size;

	if (bit_rate == 0 || version > 2)
		return 0;
	if (sample_rate <= 8000)
		samples = 0x200;
	else if (sample_rate <= 11025)
		samples = 0x200;
	else if (sample_rate <= 16000)
		samples = 0x200;
	else if (sample_rate <= 22050)
		samples = 0x400;
	else if (sample_rate <= 32000)
		samples = version == 1 ? 0x400 : 0x800;
	else if (sample_rate <= 44100)
		samples = 0x800;
	else if (sample_rate <= 48000)
		samples = 0x800;
	else
		return 0;
	size = ((samples * bit_rate + sample_rate / 2) / sample_rate + 7) / 8;
	if (size == 0 && samples * bit_rate == 0)
	{
		bit_rate = sample_rate;
		size = ((samples * bit_rate + sample_rate / 2) / sample_rate + 7) / 8;
	}
	if (size <= 1)
	{
		while (size == 0)
		{
			samples *= 2;
			size = ((samples * bit_rate + sample_rate / 2) / sample_rate + 7) / 8;
		}
	}
	return samples;
}
