# xvoice: voices

This library carries the voices of the players from headset to headset, and records voice mail. It has four parts: the *engine*, two
*codecs* (programs that pack sound into few bytes), and Intel's signal functions, which only the chat codec uses. The game (*the title* in
the comments) makes the engine with `XHVEngineCreate` (333055), registers the players, and puts each one here into a *mode*: talk, for
example. Then it calls `XHVEngine_DoWork` (332f22) often, and hands over what other consoles send with `XHVEngine_SubmitIncomingVoicePacket`
(332df4).

## Start here

1. The heads of [xhv_lib.h](../../include/xhv_lib.h) for the engine, of [chat_codec.h](../../include/chat_codec.h) for the chat codec and of
   [wmav_lib.h](../../include/wmav_lib.h) for the codec of the mails explain the words.
2. `c_chat_mode::process_frame` ([chat_mode.cpp](chat_mode.cpp)) runs every 20 ms while the players talk, and starts most of the work.
3. `c_packet_queue::add_packet` ([packet_queue.cpp](packet_queue.cpp)) puts what the network brings into order.
4. `encoder_analyze_frame` ([chat_encoder.c](chat_encoder.c)) turns speech into a description of it.

## How it works

**Speech, from one headset to another.** A *frame* is 20 ms of sound.

1. The microphone fills a packet of 20 ms. `c_local_talker::microphone_packet_done` ([local_talker.cpp](local_talker.cpp)) shows it to the
   game and copies it.
2. A timer of the engine calls `c_chat_mode::process_frame`. For each player here who talks `c_chat_encoder::detect_voice`
   ([voice_codecs.cpp](voice_codecs.cpp)) decides whether somebody speaks: is a sample loud, or was one in the last 200 ms? A voice ends 200
   ms after its last loud sample, so the soft end of a word can be lost. The game can also decide this itself.
3. Who speaks is queued, two players at most in one frame. `c_chat_mode::run_work` empties the queue in steps of about a millisecond, and
   what is left at the next frame or the next `XHVEngine_DoWork`.
4. `c_chat_encoder::encode` calls the chat codec. The codec does not pack the samples. It describes the voice: pitch, loudness, how much of
   it is voice and how much hiss, and the shape of its spectrum, that is how strong each frequency is. A disguise changes this description,
   see below.
5. `frame_quantize` ([chat_codes.c](chat_codes.c)) rounds the description to 15 numbers, which become 8 bytes together with two bits that are
   always 0. Two more bytes have the number of the frame and that of its *spurt*, a stretch of speech without a pause, of 30 seconds at most.
   The game gets the packet by `c_chat_mode::do_work` and sends it over the network itself.
6. On the other console `c_packet_queue::add_packet` ([packet_queue.cpp](packet_queue.cpp)) sorts packets by number and keeps each for a
   delay, 240 ms at first, in case an earlier one is still on its way. When the number of the spurt changes, `c_packet_queue::adapt_delay`
   may change that delay by 20 ms. As a rule that is in a pause, where nobody hears it; but it can also be after 30 seconds of speech without
   one, or if a packet of the last spurt comes late.
7. `c_packet_queue::take_packet` gives out one packet for each frame. If one is missing, the last one is played a second time. After that
   there is silence.
8. `c_chat_mode::schedule_remote_talkers` lets at most 16 voices be decoded in a frame, or as many as the game has set. The players at the
   front of its list come first, the others are silent for this frame.
9. `chat_codec_decode` ([chat_codec.c](chat_codec.c)) makes a voice from the description: `harmonics_synthesize`
   ([chat_harmonics.c](chat_harmonics.c)) adds up a sine for each multiple of the pitch, and several with random phases for the hiss.
10. `c_remote_talker::chat_packet_done` ([remote_talker.cpp](remote_talker.cpp)) gives the samples to a stream of the [sound
    library](../dsound/README.md). The sound chip mixes the voices for each headphone into a ring in memory, and
    `c_local_talker::headphone_packet_done` copies them from there to the headset.

**A voice is disguised.** With `XHVEngine_SetVoiceMask` (332dad) the game sets how large the head is, how high the voice, a whisper, a robot. The change is
in two places of [chat_encoder.c](chat_encoder.c): `encoder_find_parameters` stretches or squeezes the spectrum, which moves the resonances of mouth and
throat; `voice_effect_apply` changes the pitch, or takes the voice away and leaves the hiss. The other consoles never get the real voice.

**A headset is pulled out.** Every 20 ms `CXHVEngine::CheckDeviceChanges` ([voice_engine.cpp](voice_engine.cpp)) compares the headsets that
are there with those of the last time. At the next `XHVEngine_DoWork` `c_local_talker::apply_device_changes` closes the one that is gone and
tells the game. When one comes back, the player is put into the old mode again.

**Voice mail** uses the other codec, the *speech codec*, which takes 625 bytes for a second and not 400. `c_mail_mode::record_mail`
([mail_mode.cpp](mail_mode.cpp)) begins a mail. `speech_encoder_encode` ([speech_encoder.c](speech_encoder.c)) codes three frames together,
tries one or more ways for each, and chooses one. For the way back `speech_decoder_decode` ([speech_decoder.c](speech_decoder.c)) collects
three frames, and `speech_decoder_get_samples` turns them into sound.

## The files

| File | What it does |
| --- | --- |
| **The engine** | |
| [voice_engine.cpp](voice_engine.cpp) | The calls of the game, the timer, headsets that come and go, and which player is in which mode. |
| [voice_modes.cpp](voice_modes.cpp) | What all modes have in common. The two simple ones: doing nothing, and hearing oneself. |
| [chat_mode.cpp](chat_mode.cpp) | Talk: who is heard, and the queue of frames to encode and to decode. |
| [mail_mode.cpp](mail_mode.cpp) | Records and plays voice mail. |
| [local_talker.cpp](local_talker.cpp) | A player here: opens and closes the headset, and moves its packets. |
| [microphone_input.cpp](microphone_input.cpp) | The way of the microphone's packets to the encoders. |
| [remote_talker.cpp](remote_talker.cpp) | A player elsewhere: the stream, and how loud it is for each port. |
| [packet_queue.cpp](packet_queue.cpp) | Orders packets and chooses the delay. |
| [queue_start.cpp](queue_start.cpp) | The time from which all queues count. |
| [voice_codecs.cpp](voice_codecs.cpp) | Decides whether somebody speaks. Calls the codecs, and writes the header of a packet and of a mail. |
| [codec_stack.cpp](codec_stack.cpp) | A stack of its own for the codecs, when a deferred procedure has called. |
| [voice_memory.cpp](voice_memory.cpp) | Memory of the engine. |
| [delete_elements.cpp](delete_elements.cpp) | A helper of the compiler, for arrays of objects. |
| **The chat codec: the frame** | |
| [chat_codec.c](chat_codec.c) | Encodes and decodes a frame. Makes and frees a codec. |
| [chat_codec_entries.cpp](chat_codec_entries.cpp) | Two of its entries. |
| [chat_encoder.c](chat_encoder.c) | From samples to a description. Changes it for a disguise. |
| [chat_decoder.c](chat_decoder.c) | From a description to samples. |
| [chat_codes.c](chat_codes.c) | The description as 17 numbers, and these as 64 bits. |
| [chat_bits.c](chat_bits.c) | Numbers of up to 8 bits in a row of bytes. |
| [chat_value_codes.c](chat_value_codes.c) | Rounds pitch, loudness, and voice or hiss. |
| [chat_spectrum_codes.c](chat_spectrum_codes.c) | Rounds the spectrum, two values at a time, each pair guessed from those before it. |
| [chat_pair_codes.c](chat_pair_codes.c) | Rounds one pair in two steps: a near entry of a table, then what is left. |
| [chat_tables.c](chat_tables.c) | Finds the nearest entry of a table. |
| [chat_effect_settings.c](chat_effect_settings.c) | The settings of a disguise: another pitch, a robot, a whisper. |
| **The chat codec: finding the description** | |
| [chat_input.c](chat_input.c) | Takes every second sample of the microphone, and keeps the last ones. |
| [chat_window.c](chat_window.c) | Cuts out the samples to look at, softly at both ends. |
| [chat_onset.c](chat_onset.c) | Finds where the voice changes, so that the window can stay away from there. |
| [chat_pitch.c](chat_pitch.c) | The pitch: chooses among candidates. |
| [chat_pitch_list.c](chat_pitch_list.c) | The candidates, by a score for each of 89 pitches. |
| [chat_pitch_refine.c](chat_pitch_refine.c) | A finer value of the one that was chosen. |
| [chat_peaks.c](chat_peaks.c) | The peaks of the spectrum. |
| [chat_envelope.c](chat_envelope.c) | The curve over the peaks. |
| [chat_filter.c](chat_filter.c) | That curve as a filter, and back. |
| [chat_voicing.c](chat_voicing.c) | How much is voice and how much is hiss. Pitch and voicing of the first half of a frame. |
| [chat_creak.c](chat_creak.c) | Recognizes a creaky voice, whose pitch seems to be half as high. |
| **The chat codec: making the voice** | |
| [chat_harmonics.c](chat_harmonics.c) | Adds up the sines. |
| [chat_phases.c](chat_phases.c) | Their phases, so that the voice goes on without a jump. Random ones for the hiss. |
| [chat_random.c](chat_random.c) | The random numbers for that. |
| [chat_cycle.c](chat_cycle.c) | One period of the voice, and reading it at any speed. |
| [chat_output.c](chat_output.c) | The samples as numbers of 16 bits. |
| [chat_concealment.c](chat_concealment.c) | Noise in place of lost frames. Never used here, because the codec is not told of a loss. |
| [chat_fft.c](chat_fft.c) | Calls Intel's transforms. |
| [chat_math.c](chat_math.c) | Quick roots, powers and logarithms. |
| [chat_memory.c](chat_memory.c) | Memory of the codec. |
| [chat_processor.c](chat_processor.c) | Asks whether the processor has SSE. |
| **The speech codec: encoder** | |
| [speech_encoder.c](speech_encoder.c) | Turns samples into packets. |
| [speech_encoder_setup.c](speech_encoder_setup.c) | Makes and frees an encoder. |
| [speech_format.c](speech_format.c) | The formats that there are. |
| [speech_input_analysis.c](speech_input_analysis.c) | What has to be known before coding: filter, pitch and kind of each piece of speech. |
| [speech_pitch.c](speech_pitch.c) | Pitch and kind of one piece. |
| [speech_epochs.c](speech_epochs.c) | Where the pulses of the voice lie. |
| [speech_rate_control.c](speech_rate_control.c) | How many bits a frame may have: silence saves some for loud speech. |
| [speech_modes.c](speech_modes.c) | Which ways to code a frame are worth trying, and which one wins. |
| [speech_encode_frames.c](speech_encode_frames.c) | Codes three frames, one after the other. |
| [speech_code_frame.c](speech_code_frame.c) | Codes one frame in one of these ways. |
| [speech_search_state.c](speech_search_state.c) | What the search remembers from one try and one frame to the next. |
| [speech_weighting.c](speech_weighting.c) | Lets errors count less where speech hides them. |
| [speech_residual_shift.c](speech_residual_shift.c) | Bends a frame a little until its pitch runs evenly. |
| [speech_residual_pieces.c](speech_residual_pieces.c) | The steps of that: which piece moves how far. |
| **The speech codec: decoder** | |
| [speech_decoder.c](speech_decoder.c) | Turns packets into samples. |
| [speech_decoder_setup.c](speech_decoder_setup.c) | Makes and frees a decoder. |
| [speech_decoder_packets.c](speech_decoder_packets.c) | What surrounds the speech in a packet. |
| [speech_decode_superframe.c](speech_decode_superframe.c) | Collects the bits of three frames, then turns them into samples. |
| [speech_decode_frame.c](speech_decode_frame.c) | Decodes one frame. |
| [speech_post_filter.c](speech_post_filter.c) | Hides the noise of the codec. |
| [speech_music_joints.c](speech_music_joints.c) | Joins speech and music, though this program has no music. |
| **The speech codec: shared** | |
| [speech_adaptive_code.c](speech_adaptive_code.c) | A part of what drives the filter: the same as one pitch ago. |
| [speech_noise_code.c](speech_noise_code.c) | Noise from a table, for silence and hiss. |
| [speech_gains.c](speech_gains.c) | How loud each part is. |
| [speech_window_search.c](speech_window_search.c) | Finds a few pulses near those of the voice. |
| [speech_window_decode.c](speech_window_decode.c) | Makes them again from their numbers. |
| [speech_pulse_search.c](speech_pulse_search.c) | Finds pulses on rows of evenly spaced places. |
| [speech_pulse_code.c](speech_pulse_code.c) | Such pulses on five rows, as bits and back. |
| [speech_prediction.c](speech_prediction.c) | Finds the filter that stands for mouth and throat. |
| [speech_filters.c](speech_filters.c) | Applies it, in both directions. |
| [speech_lsf.c](speech_lsf.c) | The filter as a row of frequencies, which can be rounded without making it unstable. |
| [speech_lsf_quantizer.c](speech_lsf_quantizer.c) | Rounds these frequencies. |
| [speech_lsf_reader.c](speech_lsf_reader.c) | Reads them again. |
| [speech_bits.c](speech_bits.c) | Writes and reads bits. |
| [speech_vectors.c](speech_vectors.c) | Sums and products of rows of numbers. |
| [speech_math.c](speech_math.c) | Functions of the C library under names of the codec's own. |
| [speech_fourier.c](speech_fourier.c) | The transform for `speech_post_filter.c`. |
| [speech_cpu.c](speech_cpu.c) | Asks whether the processor has SSE. |
| [speech_memory.cpp](speech_memory.cpp) | Memory of the codec. |
| **Intel's functions** | |
| [fft_real.asm](fft_real.asm) | Fourier transforms of real numbers: from samples to a spectrum and back. Begin here. |
| [fft_tables.asm](fft_tables.asm) | Their tables, and how a long transform is cut into blocks that fit the cache. |
| [fft_recombine.asm](fft_recombine.asm) | From a transform of half the length to that of real numbers. |
| [fft_radix4.asm](fft_radix4.asm) | The transforms themselves, for complex numbers. |
| [fft_radix4_split.asm](fft_radix4_split.asm) | The same with real and imaginary parts apart. |
| [fft_short.asm](fft_short.asm) | Transforms of 1, 2, 4 and 8 numbers, written out. |
| [fft_short_complex.asm](fft_short_complex.asm) | The same for complex numbers. |
| [fft_columns.asm](fft_columns.asm) | Columns to rows, for long transforms. |
| [fft_order.asm](fft_order.asm) | Puts the numbers into the order that a transform needs. |
| [fft_multiply.asm](fft_multiply.asm) | Two products of vectors. |
| [vector_entries.asm](vector_entries.asm) | The entries that copy a vector and calculate the sum of the products of two, which check their arguments. |
| [vector_fill.asm](vector_fill.asm) | Copies and fills vectors. |
| [vector_sum_products.asm](vector_sum_products.asm) | Sums of the products of two vectors. |
| [vector_extremes.asm](vector_extremes.asm) | The smallest or the largest element. |
| [vector_find_largest.asm](vector_find_largest.asm) | The largest element and its place. |
| [vector_largest.asm](vector_largest.asm) | The entry to that, which checks its arguments. |
| [vector_search.asm](vector_search.asm) | The place of an element of known value. |

## Good to know

- The game carries the packets. This library knows nothing of the network, and encrypts nothing.
- A player whom nobody hears may be muted: every voice begins so, and `c_remote_talker::set_playback_priority` lets it be heard, for each
  headset and for the loudspeakers apart.
- Of a chat packet only 8 bytes are speech. The voice that comes out is made anew, and its samples are not those of the microphone.
- The headset has 16,000 samples a second; both codecs work with 8,000.
- Much of the work runs in deferred procedures, which the kernel calls in the middle of whatever runs at that time. They must save the state
  of the floating point unit. They have little stack, so the codecs get one of their own there.
- The speech codec knows music by name only: its tables of functions for that are empty here.
- A port finds the ties to the console in the files of the engine. The headset: `headset_open` and `input_get_devices` of the
  [device library](../xpp/README.md), called in [local_talker.cpp](local_talker.cpp) and [voice_engine.cpp](voice_engine.cpp). It gives and
  takes packets of 20 ms, 320 samples of 16 bits. A sound stream for each voice that comes in: [remote_talker.cpp](remote_talker.cpp). The
  mix for each headphone, which the sound chip writes into a ring: `CXHVEngine::GetSRCInfo` ([voice_engine.cpp](voice_engine.cpp)). Timers
  and deferred procedures of the kernel: [voice_engine.cpp](voice_engine.cpp) and [chat_mode.cpp](chat_mode.cpp). The game gives an object
  with six functions, `ITitleXHV` in [xhv_lib.h](../../include/xhv_lib.h), of which one gets each packet for the network. The codecs only
  calculate and ask for memory, some of it in assembly for this processor. [docs/NATIVE.md](../../docs/NATIVE.md) builds them for a PC of today, also
  with addresses of 64 bits, and says what was compared with the original.
- `processor_check` ([chat_processor.c](chat_processor.c)) takes only a processor of family 6, as the console's is. Many of today have another number,
  and the chat codec would refuse them: a port leaves the question out.
- Intel's functions are assembly, some by hand and some from Intel's compiler. [in_c/xvoice](../../in_c/xvoice) has nearly all in C.
