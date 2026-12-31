//== line: 		decoder->stream.bits = decoder->stream.bits << stream.bit_count | stream.bits << (32 - stream.bit_count) >> (32 - stream.bit_count);
		// the processor of the console takes a shift by 32 for one by 0; here `& 31` says so
		decoder->stream.bits = decoder->stream.bits << stream.bit_count | stream.bits << (32 - stream.bit_count & 31) >> (32 - stream.bit_count & 31);
