//== call_chat_codec_on_stack, all of it
	// Deferred procedure calls of the console have a small stack, a thread of today's systems has not: the codec stays on this one.
	return function(codec, block, effect);
//== call_mail_decode_on_stack, all of it
	return function(codec, data, bytes, used, is_new_block, time, samples);
//== call_mail_take_samples_on_stack, all of it
	return function(codec, samples, buffer, bytes, written, time);
