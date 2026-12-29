// Online library: the coder for the logon messages: encoders and decoders with their buffers, errors and memory, and the calls that
// code a whole message. Begin with asn1_encode and asn1_decode at the end: they look up the function of a type in the tables of the
// module (kerberos_init_module in kerberos_read.cpp), and that one calls the functions for single values in asn1_read.cpp and asn1_write.cpp.
// kerberos_begin_coding makes a coder, kerberos_encode and kerberos_decode call these two.
// The names of the errors are those of the public msasn1.h. A function that returns a long returns 1 if all went well and 0 after an error,
// which is then in the coder; the functions create, decode and encode return the error itself, and asn1_encoder_set_error and
// asn1_decoder_set_error the error that they were given.
// The code for the packed rules is here, but this library never uses these rules.
// @flags /O1 /Oi
#include "xonline_asn1.h"

#define k_decoder_magic 'DCED'                  // the bytes "DECD"
#define k_encoder_magic 'DCNE'                  // the bytes "ENCD"
#define k_buffer_step   0x80                    // bytes: the least size of a buffer, and the least step of the packed rules
#define k_largest_step  0x100                   // the most that a buffer grows at once with the tagged rules


typedef long (__stdcall *write_type)(s_encoder *, const void *value);
typedef long (__stdcall *write_tagged)(s_encoder *, dword tag, const void *value);
typedef long (__stdcall *read_type)(s_decoder *, void *value);
typedef long (__stdcall *read_tagged)(s_decoder *, dword tag, void *value);

extern const dword g_asn1_largest_depth;        // of a decoder that gets a child
extern const dword g_asn1_largest_message;      // bytes

// Takes memory of an arena, in whole dwords. Returns 0 if there is not enough.
__forceinline byte *allocate(s_arena *arena, dword size)
{
	byte *result = arena->next;
	arena->next += ALIGNED(size);
	if (arena->next > arena->end)
	{
		arena->next = result;
		result = 0;
	}
	return result;
}

// Takes a new piece of memory with the old contents. Returns 0 if there is not enough. `size` is that of the new piece; as many bytes, rounded
// up to whole dwords, are copied, also if the old piece was smaller.
__forceinline byte *copy_to_new(s_arena *arena, const byte *old, dword size)
{
	byte *result = arena->next;
	size = ALIGNED(size);
	arena->next += size;
	if (arena->next > arena->end)
	{
		arena->next = result;
		result = 0;
	}
	else
		memcpy(result, old, size);
	return result;
}

// Makes a piece of memory larger, and returns 0 if there is not enough: at its place if it is the last one of the arena, else as a copy in a new
// piece. Then as many bytes are copied as the new piece has.
__forceinline byte *grow(s_arena *arena, byte *old, dword old_size, dword size)
{
	old_size = ALIGNED(old_size);
	byte *next = arena->next;
	if (next == old + old_size)
	{
		size = ALIGNED(size);
		arena->next += size - old_size;
		if (arena->next > arena->end)
		{
			arena->next = next;
			return 0;
		}
		return old;
	}
	return copy_to_new(arena, old, size);
}

// Notes the length of a finished message; one without contents becomes a zero byte. If the encoder has no buffer yet it only gets one, and no
// length is noted. Returns 0 if there is no memory for that, else 1
__forceinline long note_length(s_encoder *encoder)
{
	if (encoder->buffer != 0)
	{
		if (encoder->buffer == encoder->at)
		{
			*encoder->at = 0;
			encoder->at++;
		}
		encoder->length = encoder->at - encoder->buffer;
		return 1;
	}
	return asn1_encoder_reserve(encoder, 1);
}

// Goes to the start of the next byte if the decoder is inside of one. Only the packed rules need this function and the next one: their
// values need not begin on a whole byte.
// @retail 0x3c9fe2
void __stdcall asn1_decoder_align(s_decoder *decoder)
{
	if (decoder->bit != 0)
	{
		decoder->bit = 0;
		decoder->at++;
	}
}

// Goes to the start of the next byte if the encoder is inside of one.
// @retail 0x3c9ff6
void __stdcall asn1_encoder_align(s_encoder *encoder)
{
	if (encoder->bit != 0)
	{
		encoder->at++;
		encoder->bit = 0;
	}
}

// Takes an encoder off its parent. Its memory belongs to the arena and is not freed.
// @retail 0x3ca00a
void __stdcall asn1_encoder_detach(s_encoder *encoder)
{
	if (encoder != 0)
	{
		s_encoder *parent = encoder->parent;
		if (encoder != parent)
			parent->child = 0;
	}
}

// Ends an encoder: takes it off its parent, no more. Nothing happens for 0.
// @retail 0x3ca020
void __stdcall asn1_encoder_close(s_encoder *encoder)
{
	if (encoder != 0)
		asn1_encoder_detach(encoder);
}

// Takes a decoder off its parent. Its memory belongs to the arena and is not freed.
// @retail 0x3ca02f
void __stdcall asn1_decoder_detach(s_decoder *decoder)
{
	if (decoder != 0)
	{
		s_decoder *parent = decoder->parent;
		if (decoder != parent)
			parent->child = 0;
	}
}

// Calls the function of a type that releases a decoded value, if the type has one.
// @retail 0x3ca045
void __stdcall asn1_release_value(s_decoder *decoder, void *value, dword type)
{
	if (decoder != 0 && value != 0 && type != -1)
	{
		s_asn_module *module = decoder->module;
		if (type < module->count)
		{
			release_type release = module->release[type];
			if (release != 0)
				release(value);
		}
	}
}

// Fills in the description of a set of messages. The functions that write and read them are entered only for rules that are known.
// @retail 0x3ca078
void __stdcall asn1_init_module(s_asn_module *module, dword unused_version, dword rules, dword flags, dword count, const void *const *write,
	const void *const *read, const release_type *release, const dword *sizes, dword name)
{
	module->name = name;
	module->rules = rules;
	module->flags = flags;
	module->count = count;
	module->release = release;
	module->sizes = sizes;
	if ((rules & k_rules_packed) || (rules & k_rules_tagged))
	{
		module->write = write;
		module->read = read;
	}
}

// Returns how many bytes a value needs: one, and one more for each limit that it reaches. The limits go up.
// @retail 0x3ca0bb
dword __stdcall asn1_count_bytes(dword value, const dword *limits, dword count)
{
	for (dword i = 0; i < count; i++)
		if (value < limits[i])
			return i + 1;
	return count + 1;
}

// Writes a length: up to 127 as one byte, else first a byte with 0x80 and how many follow. `bytes` counts all of them, also the first one.
// Does not check whether there is room.
// @retail 0x3ca0df
void __stdcall asn1_put_length(s_encoder *encoder, dword length, dword bytes)
{
	if (bytes > 1)
	{
		*encoder->at = (byte)bytes + 0x7f;     // 0x80 + bytes - 1
		encoder->at++;
	}
	// each case falls through to the next one
	switch (bytes)
	{
	case 5:
		*encoder->at = (byte)(length >> 24);
		encoder->at++;
	case 4:
		*encoder->at = (byte)(length >> 16);
		encoder->at++;
	case 3:
		*encoder->at = (byte)(length >> 8);
		encoder->at++;
	default:
		*encoder->at = (byte)length;
		encoder->at++;
	}
}

// Copies bits between any two positions; bit 0 is the highest of a byte. In a byte that is only partly written the bits of the target must
// be 0 before. Bits after the last one may be set as well; the caller clears them.
// @retail 0x3ca13c
void __stdcall asn1_copy_bits(byte *to, dword to_bit, const byte *from, dword from_bit, dword count)
{
	if (count == 0)
		return;
	if (to_bit >= 8)
	{
		to += to_bit >> 3;
		to_bit &= 7;
	}
	if (from_bit >= 8)
	{
		from += from_bit >> 3;
		from_bit &= 7;
	}
	// first up to a whole byte of the target
	if (to_bit != 0)
	{
		dword left = 8 - to_bit;
		if (count >= left)
		{
			// fills this byte up. The bits come from one byte of the source, or from two if they begin further right in theirs
			if (from_bit < to_bit)
			{
				*to |= (*from >> (to_bit - from_bit)) & g_asn1_last_bits[left];
				to++;
				count -= left;
				from_bit += left;
			}
			else if (from_bit == to_bit)
			{
				*to |= *from & g_asn1_last_bits[left];
				from++;
				to++;
				count -= left;
				from_bit = 0;
			}
			else
			{
				*to |= ((*from & g_asn1_last_bits[8 - from_bit]) << (from_bit - to_bit)) | (from[1] >> (8 - (from_bit - to_bit)));
				from++;
				to++;
				from_bit -= to_bit;
				count -= left;
			}
		}
		else
		{
			// there are fewer: all go into this byte
			if (from_bit <= to_bit)
				*to |= ((*from >> (8 - count - from_bit)) & g_asn1_last_bits[count]) << (left - count);
			else
			{
				*to |= (*from & g_asn1_last_bits[8 - from_bit]) << (from_bit - to_bit);
				if (count > 8 - from_bit)
					*to |= (from[1] >> (16 - count - from_bit)) << (left - count);
			}
			return;
		}
	}
	// then whole bytes, then the rest
	if (count >= 8)
	{
		if (from_bit == 0)
		{
			dword bytes = count >> 3;
			memcpy(to, from, bytes);
			to += bytes;
			from += bytes;
			count &= 7;
		}
		else
		{
			dword shift = 8 - from_bit;
			do
			{
				*to = (*from << from_bit) | (from[1] >> shift);
				to++;
				from++;
				count -= 8;
			} while (count >= 8);
		}
	}
	if (count != 0)
	{
		*to = (*from << from_bit) & g_asn1_first_bits[count];
		if (count + from_bit > 8)
			*to |= (from[1] & g_asn1_first_bits[count + from_bit - 8]) >> (8 - from_bit);
	}
}

// Sets the error of an encoder and of all its parents, and returns it.
// @retail 0x3ca33c
long __stdcall asn1_encoder_set_error(s_encoder *encoder, long error)
{
	for (; encoder != 0; encoder = encoder->parent)
	{
		encoder->error = error;
		if (encoder == encoder->parent)
			break;
	}
	return error;
}

// Sets the error of a decoder and of all its parents, and returns it.
// @retail 0x3ca359
long __stdcall asn1_decoder_set_error(s_decoder *decoder, long error)
{
	for (; decoder != 0; decoder = decoder->parent)
	{
		decoder->error = error;
		if (decoder == decoder->parent)
			break;
	}
	return error;
}

// Returns true if that many bits are left; else sets the error: ASN1_ERR_EOD, or ASN1_ERR_LARGE if the place after them, in bits from the start
// of the data, does not fit into 32 bits. For the packed rules.
// @retail 0x3ca718
long __stdcall asn1_has_bits(s_decoder *decoder, dword bits)
{
	if ((((__int64)decoder->at - (__int64)decoder->buffer) * 8 + decoder->bit + bits) >> 32 != 0)
	{
		asn1_decoder_set_error(decoder, ASN1_ERR_LARGE);
		return 0;
	}
	if ((decoder->at - decoder->buffer) * 8 + decoder->bit + bits <= decoder->size * 8)
		return 1;
	asn1_decoder_set_error(decoder, ASN1_ERR_EOD);
	return 0;
}

// Notes in the decoder how many bytes were read, and sets the warning ASN1_WRN_NOEOD if data is left.
__forceinline void note_bytes_read(s_decoder *decoder)
{
	decoder->length = decoder->at - decoder->buffer;
	if (decoder->length < decoder->size)
		asn1_decoder_set_error(decoder, ASN1_WRN_NOEOD);
}

// Ends the reading of a message of the packed rules: goes to a whole byte and notes how much was read. A message without contents must be one
// zero byte; if it is not the result is 0. Else it is 1, with the warning ASN1_WRN_NOEOD if data is left.
// @retail 0x3ca784
long __stdcall asn1_finish_packed_decoding(s_decoder *decoder)
{
	asn1_decoder_align(decoder);
	if (decoder->buffer == decoder->at)
	{
		if (!asn1_has_bits(decoder, 8))
			return 0;
		if (*decoder->at == 0)
			decoder->at++;
		else
		{
			asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
			return 0;
		}
	}
	note_bytes_read(decoder);
	return 1;
}

// Makes room for a number of bytes in the buffer: makes one, or makes it larger if it is not the caller's; it may move then. Returns 1, or 0 with
// the error ASN1_ERR_OVERFLOW if the caller's buffer is full, ASN1_ERR_MEMORY if the arena is. As in the original it is not tested for a buffer
// of the tagged rules whether the room is enough for a long value: the result is 1 even then.
// @retail 0x3ca7de
long __stdcall asn1_encoder_reserve(s_encoder *encoder, dword bytes)
{
	if (bytes != 0)
	{
		byte *old = encoder->buffer;
		if (old != 0)
		{
			// there is a buffer: is the room enough, or can it grow?
			if (encoder->size - (encoder->bit != 0) - (dword)encoder->at + (dword)old >= bytes)
				return 1;
			if (encoder->flags & k_coder_set_buffer)
			{
				asn1_encoder_set_error(encoder, ASN1_ERR_OVERFLOW);
				return 0;
			}
			dword old_size = encoder->size;
			if (encoder->rules & k_rules_packed)
				encoder->size = encoder->size + MAX(bytes, k_buffer_step);
			else
				encoder->size = encoder->size + MIN(MAX(bytes, old_size), k_largest_step);
			encoder->buffer = grow(encoder->arena, old, old_size, encoder->size);
			if (encoder->buffer != 0)
			{
				encoder->at += encoder->buffer - old;
				return 1;
			}
		}
		else
		{
			// the first buffer
			dword reserved = encoder->reserved;
			encoder->size = MAX(bytes + reserved, k_buffer_step);
			encoder->buffer = allocate(encoder->arena, encoder->size);
			if (encoder->buffer != 0)
			{
				encoder->at = encoder->buffer + encoder->reserved;
				return 1;
			}
			encoder->at = 0;
		}
		asn1_encoder_set_error(encoder, ASN1_ERR_MEMORY);
		return 0;
	}
	return 1;
}

// Makes a decoder in an arena, alone or as the child of another. `data` may be 0; then asn1_decode gets them. Returns 0 or an error:
// ASN1_ERR_LARGE for data of more than 2000 bytes or a parent more than 5 deep, ASN1_ERR_MEMORY, ASN1_ERR_BADARGS.
// @retail 0x3ca92b
long __stdcall asn1_decoder_create(s_arena *arena, s_asn_module *module, s_decoder **out, byte *data, dword size, s_decoder *parent)
{
	if ((parent != 0 && parent->depth > g_asn1_largest_depth) || (data != 0 && size > g_asn1_largest_message))
		return ASN1_ERR_LARGE;
	if (module != 0 && out != 0)
	{
		*out = 0;
		s_decoder *decoder = (s_decoder *)allocate(arena, sizeof(s_decoder));
		if (decoder != 0)
		{
			memset(decoder, 0, sizeof(*decoder));
			decoder->error = 0;
			decoder->arena = arena;
			decoder->magic = k_decoder_magic;
			decoder->flags = module->flags;
			decoder->module = module;
			if (data != 0)
			{
				decoder->flags |= k_coder_set_buffer;
				decoder->at = data;
				decoder->buffer = data;
				decoder->size = size;
			}
			// a child follows the rules of its parent; without one it is its own parent
			if (parent != 0)
			{
				decoder->parent = parent;
				decoder->rules = parent->rules;
				decoder->depth = parent->depth + 1;
			}
			else
			{
				decoder->parent = decoder;
				decoder->rules = module->rules;
			}
			if (parent != 0)
				parent->child = decoder;
			*out = decoder;
			return 0;
		}
		return ASN1_ERR_MEMORY;
	}
	return ASN1_ERR_BADARGS;
}

// Ends the reading of a message: notes how much was read, and warns (ASN1_WRN_NOEOD) if data is left. Always returns 1.
// @retail 0x3caa0b
long __stdcall asn1_finish_decoding(s_decoder *decoder)
{
	note_bytes_read(decoder);
	return 1;
}

// Returns true if that many bytes are left; else sets the error.
// @retail 0x3caa2e
long __stdcall asn1_has_bytes(s_decoder *decoder, dword bytes)
{
	if (decoder->at + bytes >= decoder->at && decoder->at + bytes <= decoder->buffer + decoder->size)
		return 1;
	asn1_decoder_set_error(decoder, ASN1_ERR_EOD);
	return 0;
}

// Allocates memory for a decoded value: from the arena, or from a block of fixed size if the decoder has one; 0 and ASN1_ERR_MEMORY if there is
// none.
// @retail 0x3caeed
void *__stdcall asn1_decoder_allocate(s_decoder *decoder, dword size)
{
	byte *result = 0;
	dword wanted = size;
	size = ALIGNED(size);
	decoder->total += size;
	if (decoder->fixed)
	{
		if (decoder->fixed_left >= size)
		{
			result = decoder->fixed_next;
			decoder->fixed_next += size;
			decoder->fixed_left -= size;
		}
	}
	else
		result = wanted > size ? 0 : allocate(decoder->arena, size);      // greater only if rounding up went past 32 bits
	if (result == 0)
		asn1_decoder_set_error(decoder, ASN1_ERR_MEMORY);
	return result;
}

// Allocates a larger piece of memory with the old contents, or a first one if `old` is 0; 0 and ASN1_ERR_MEMORY if there is none. The old one is
// not given back. As many bytes are copied as the new piece has, so also some from after the old one. From a block of fixed size only a first
// piece can come.
// @retail 0x3caf58
void *__stdcall asn1_decoder_reallocate(s_decoder *decoder, void *old, dword size)
{
	void *result = 0;
	dword wanted = size;
	size = ALIGNED(size);
	decoder->total += size;
	if (decoder->fixed)
	{
		if (old == 0)
			result = asn1_decoder_allocate(decoder, wanted);
	}
	else if (wanted <= size)
	{
		if (old != 0)
			result = copy_to_new(decoder->arena, (byte *)old, size);
		else
			result = allocate(decoder->arena, size);
	}
	if (result == 0)
		asn1_decoder_set_error(decoder, ASN1_ERR_MEMORY);
	return result;
}

// Ends the writing of a message of the packed rules: goes to a whole byte and notes the length (see note_length).
// @retail 0x3caff1
long __stdcall asn1_finish_packed_encoding(s_encoder *encoder)
{
	asn1_encoder_align(encoder);
	return note_length(encoder);
}

// Makes an encoder in an arena, alone or as the child of another. `data` is the caller's buffer, or 0: a child then gets one here, any other
// encoder when it needs one. Returns 0 or an error: ASN1_ERR_MEMORY, ASN1_ERR_RULE, ASN1_ERR_BADARGS.
// @retail 0x3cb028
long __stdcall asn1_encoder_create(s_arena *arena, s_asn_module *module, s_encoder **out, byte *data, dword size, s_encoder *parent)
{
	if (module != 0 && out != 0)
	{
		*out = 0;
		s_encoder *encoder = (s_encoder *)allocate(arena, sizeof(s_encoder));
		if (encoder != 0)
		{
			memset(encoder, 0, sizeof(*encoder));
			encoder->error = 0;
			encoder->arena = arena;
			encoder->magic = k_encoder_magic;
			encoder->flags = module->flags;
			encoder->module = module;
			if (data != 0 && size != 0)
			{
				encoder->flags |= k_coder_set_buffer;
				encoder->buffer = data;
				encoder->at = data;
				encoder->size = size;
			}
			// a child follows the rules of its parent; without one it is its own parent
			if (parent != 0)
			{
				encoder->parent = parent;
				encoder->rules = parent->rules;
			}
			else
			{
				encoder->parent = encoder;
				encoder->rules = module->rules;
			}
			if (!(encoder->flags & k_coder_set_buffer) && parent != 0)
			{
				if (encoder->rules & k_rules_packed)          // two empty branches only for the compiler: with one condition it puts the
					;                                         // return below at another place
				else if (encoder->rules & k_rules_tagged)
					;
				else
					return ASN1_ERR_RULE;
				if (!asn1_encoder_reserve(encoder, 1))
					return ASN1_ERR_MEMORY;
				*encoder->buffer = 0;
			}
			if (parent != 0)
				parent->child = encoder;
			*out = encoder;
			return 0;
		}
		return ASN1_ERR_MEMORY;
	}
	return ASN1_ERR_BADARGS;
}

// Decodes a message of the given type into new memory. A byte string in one piece points into the message. Keep the message valid
// as long as the string is in use. A byte string in parts gets a copy.
// k_coder_set_buffer reads from `data`. k_coder_from_start reads the current buffer from the start. k_coder_append resumes reading.
// Returns 0 on success or ASN1_WRN_NOEOD if data remains. On error it returns a negative number and sets `*value` to 0 if `value` is valid.
// @retail 0x3cb105
long __stdcall asn1_decode(s_decoder *decoder, void **value, dword type, dword flags, byte *data, dword size)
{
	long result;
	if (decoder != 0 && value != 0)
	{
		asn1_decoder_set_error(decoder, 0);
		*value = 0;
		// Select the input buffer and the position where reading starts.
		if (flags & k_coder_set_buffer)
		{
			if (data == 0 || size == 0)
			{
				result = asn1_decoder_set_error(decoder, ASN1_ERR_BADARGS);
				goto done;
			}
			decoder->buffer = data;
			decoder->size = size;
			decoder->at = data;
			decoder->length = 0;
			decoder->bit = 0;
		}
		else if ((flags & k_coder_from_start) || !((decoder->flags | flags) & k_coder_append))
		{
			decoder->at = decoder->buffer;
			decoder->length = 0;
			decoder->bit = 0;
		}
		if (decoder->size > g_asn1_largest_message)
		{
			result = asn1_decoder_set_error(decoder, ASN1_ERR_LARGE);
			goto done;
		}
		// Allocate the record of the requested type.
		if (type < decoder->module->count)
		{
			decoder->total = 0;
			if (decoder->fixed_memory == 0 || decoder->fixed_size == 0)
				decoder->fixed = 0;
			dword bytes = decoder->module->sizes[type];
			*value = asn1_decoder_allocate(decoder, bytes);
			if (*value != 0)
			{
				// Call the reader for this type. Only the tagged rules pass a tag to the reader.
				if (decoder->rules & k_rules_packed)
				{
					read_type read = (read_type)decoder->module->read[type];
					if (read == 0)
					{
						result = asn1_decoder_set_error(decoder, ASN1_ERR_BADPDU);
						goto done;
					}
					if (read(decoder, *value))
						asn1_finish_packed_decoding(decoder);
					else if (decoder->parent->error >= 0)
						asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
				}
				else if (decoder->rules & k_rules_tagged)
				{
					read_tagged read = (read_tagged)decoder->module->read[type];
					if (read == 0)
					{
						result = asn1_decoder_set_error(decoder, ASN1_ERR_BADPDU);
						goto done;
					}
					if (read(decoder, 0, *value))
						asn1_finish_decoding(decoder);
					else if (decoder->parent->error >= 0)
						asn1_decoder_set_error(decoder, ASN1_ERR_CORRUPT);
				}
				else
				{
					result = asn1_decoder_set_error(decoder, ASN1_ERR_RULE);
					goto done;
				}
				if (decoder->parent->error < 0)          // Detach all child decoders still open after the error.
				{
					s_decoder *child = decoder->child;
					while (child != 0)
					{
						s_decoder *next = child->child;
						child->parent = child;
						asn1_decoder_detach(child);
						child = next;
					}
					decoder->child = 0;
				}
				result = decoder->parent->error;
			}
			else
			{
				result = ASN1_ERR_MEMORY;
				goto done;
			}
		}
		else
		{
			result = asn1_decoder_set_error(decoder, ASN1_ERR_BADPDU);
			goto done;
		}
	}
	else
		result = ASN1_ERR_BADARGS;
done:
	// Release the partial value on error. A warning leaves the value available to the caller.
	if (result < 0 && value != 0)
	{
		asn1_release_value(decoder, *value, type);
		*value = 0;
	}
	return result;
}

// Ends the writing of a message of the tagged rules: notes its length (see note_length).
// @retail 0x3cb7ca
long __stdcall asn1_finish_encoding(s_encoder *encoder)
{
	return note_length(encoder);
}

// Allocates memory for a decoded value, as asn1_decoder_allocate does. The functions for the types (kerberos_read.cpp) call this one.
// @retail 0x3cbc2d
void *__stdcall asn1_allocate(s_decoder *decoder, dword size)
{
	return asn1_decoder_allocate(decoder, size);
}

// Encodes a value of the given type. `flags`: k_coder_set_buffer writes into `data`, k_coder_own_buffer into a new buffer, k_coder_from_start
// into the present one, k_coder_append after what is there. The message is then in encoder->buffer and has encoder->length bytes. Returns 0
// or an error below 0. If writing the value fails an encoder with k_coder_own_buffer has no buffer anymore.
// @retail 0x3cbc32
long __stdcall asn1_encode(s_encoder *encoder, const void *value, dword type, dword flags, byte *data, dword size)
{
	if (encoder != 0)
	{
		asn1_encoder_set_error(encoder, 0);
		// where the message goes
		if (flags & k_coder_set_buffer)
		{
			encoder->flags |= k_coder_set_buffer;
			encoder->buffer = data;
			encoder->at = data;
			encoder->size = size;
			encoder->length = 0;
			encoder->bit = 0;
		}
		else if ((encoder->flags | flags) & k_coder_own_buffer)
		{
			encoder->flags &= ~k_coder_set_buffer;
			encoder->buffer = 0;
			encoder->at = 0;
			encoder->size = 0;
			encoder->length = 0;
			encoder->bit = 0;
		}
		else if ((flags & k_coder_from_start) || !((encoder->flags | flags) & k_coder_append))
		{
			encoder->at = encoder->buffer;
			encoder->length = 0;
			encoder->bit = 0;
		}
		// the function that writes this type
		if (type < encoder->module->count)
		{
			if (encoder->rules & k_rules_packed)
			{
				write_type write = (write_type)encoder->module->write[type];
				if (write == 0)
					goto bad_type;
				if (write(encoder, value))
					asn1_finish_packed_encoding(encoder);
				else if (encoder->parent->error >= 0)
					asn1_encoder_set_error(encoder, ASN1_ERR_CORRUPT);
			}
			else if (encoder->rules & k_rules_tagged)
			{
				write_tagged write = (write_tagged)encoder->module->write[type];
				if (write == 0)
					goto bad_type;
				if (write(encoder, 0, value))
					asn1_finish_encoding(encoder);
				else if (encoder->parent->error >= 0)
					asn1_encoder_set_error(encoder, ASN1_ERR_CORRUPT);
			}
			else
				return asn1_encoder_set_error(encoder, ASN1_ERR_RULE);
			if (encoder->parent->error < 0)              // the message is lost, and the inner encoders that are still open are taken off
			{
				if ((encoder->flags | flags) & k_coder_own_buffer)
				{
					encoder->buffer = 0;
					encoder->at = 0;
					encoder->bit = 0;
					encoder->length = 0;
					encoder->size = 0;
				}
				s_encoder *child = encoder->child;
				while (child != 0)
				{
					s_encoder *next = child->child;
					child->parent = child;
					asn1_encoder_close(child);
					child = next;
				}
				encoder->child = 0;
			}
			return encoder->parent->error;
		}
bad_type:
		return asn1_encoder_set_error(encoder, ASN1_ERR_BADPDU);
	}
	return ASN1_ERR_BADARGS;
}
