# dsound: sound

This library plays the sounds of the game. It is DirectSound together with the driver of the console's audio chip, which mixes the sounds
without help from the main processor. The game (*the title* in the comments) first gets the one device with `DirectSoundCreate` (37d797).
Then it makes buffers for short sounds with `IDirectSound_CreateSoundBuffer` (37d4be) and streams for long ones with
`IDirectSound_CreateSoundStream` (37d4e2).

## Start here

1. The head of [dsound_lib.h](../../include/dsound_lib.h) explains the words that all files use.
2. `c_device::open` ([device.cpp](device.cpp)) makes everything that has to be there before the first sound.
3. `c_hardware_buffer::play` ([hardware_buffer.cpp](hardware_buffer.cpp)) starts a sound.
4. `c_hardware_voice::start` ([hardware_voice.cpp](hardware_voice.cpp)) gives it to the chip.

## How it works

**A short sound, from the call to the speaker.** A buffer plays the samples that lie in one piece of memory, once or again and again.

1. `c_buffer::open` ([buffer.cpp](buffer.cpp)) makes two objects: the settings, which are what the game asked for, and the *hardware side*,
   which deals with the chip.
2. `c_hardware_buffer::prepare` ([hardware_buffer.cpp](hardware_buffer.cpp)) takes what the buffer needs from the chip: steps 3 and 4 when
   the buffer is made, step 5 when it gets its samples. With the flag `k_voice_takes_late` all of that waits until the buffer is to play.
3. `c_processor::take_voices` ([processor.cpp](processor.cpp)) looks for free *processor voices*. The chip has 256 of them, and each plays
   one or two channels. The first 64 can place a sound in space, and only sounds that ask for one of these get them.
4. `c_hardware_voice::take_voices` ([hardware_voice.cpp](hardware_voice.cpp)) writes format, volumes and pitch into the registers of these
   voices. It also writes the *mix bins*: the chip adds all voices up in 32 sums, and a mix bin is one of them.
5. The game hands over its samples with `IDirectSoundBuffer_SetBufferData` (37cc4a). They are not copied. `c_page_pool::map`
   ([page_pool.cpp](page_pool.cpp)) enters their memory pages into a table, through which the chip reads them.
6. `IDirectSoundBuffer_Play` (37b6df) leads to `c_hardware_buffer::play_range` ([hardware_buffer_samples.cpp](hardware_buffer_samples.cpp)),
   which writes where the samples begin and end and whether they repeat. `c_hardware_voice::start` puts the voice into one of the chip's
   three lists. From here on the chip reads and mixes the samples alone.
7. Two small processors inside the chip, the *signal processors*, finish the mix. The first runs effects such as reverb
   (`c_hardware::init_effects` in [hardware.cpp](hardware.cpp)) and writes into memory that it shares with the second
   (`c_encoder::share_input` in [encoder.cpp](encoder.cpp)).
8. The second one writes two rings in memory: plain samples, and an encoded stream for a digital receiver (`c_encoder::set_analog_output`,
   `c_encoder::set_digital_output`).
9. The output chip plays the rings again and again. The digital output has the encoded stream if the console is set to that, else the plain
   samples too (`c_hardware::init_output`). At the end of a ring `c_output_channel::next_block` ([output.cpp](output.cpp)) counts on.
10. When the samples are over, the audio chip interrupts too. `c_processor::handle_interrupt` ([processor_events.cpp](processor_events.cpp))
    takes the voice out of its list. Then `c_hardware_buffer::poll` stops the buffer.

**A long sound.** A stream gets its samples in packets, one after the other.

1. `c_hardware_stream::add_packet` ([hardware_stream.cpp](hardware_stream.cpp)) puts a packet into the list of those that wait.
2. Each voice of a stream has two *parts*, lists of pieces that the chip plays in turn. `c_hardware_stream::fill_part` fills an empty part, and the first
   one that is filled starts the stream. `c_hardware_stream::add_to_part` cuts the packets where their memory is not contiguous for the chip.
3. When a part was played, `c_hardware_stream::poll` fills it again. If both are empty and no packet waits, the stream pauses until the next
   one comes, or stops if the game has said that this was the end.
4. `DirectSoundDoWork` (37b844) gives the played packets back to the game. With `k_voice_packets_at_once` a stream does it by itself.

**A sound in space.** The game says where the sound is (`IDirectSoundBuffer_SetPosition`, 37c668), and where the player is and looks. With `k_ds3d_deferred`
that is only marked, until `c_device::commit_deferred_settings` ([device.cpp](device.cpp)) lets all sounds move at once; without it step 1 follows immediately.

1. `c_hardware_voice::update_3d` ([hardware_voice_sound.cpp](hardware_voice_sound.cpp)) calls `sound_3d_locate` ([sound_3d.cpp](sound_3d.cpp)) for direction,
   distance and speed, and `sound_3d_compute` for what they do to the sound. The formulas are in [flat_3d.cpp](flat_3d.cpp).
2. `flat_3d_front_and_rear` shares the volume between front and rear. Left and right are not volumes: `flat_3d_head_filters` chooses a filter for each
   ear by the direction, and the ear on the far side also hears the sound later.
3. `flat_3d_doppler` changes the pitch, by an octave at most when the sound comes closer. But nothing here sets a speed other than 0.
4. `c_hardware_voice::apply_3d` tells the chip only what has changed by that: volumes, pitch, the filters for the ears, and the low-pass filters.

## The files

| File | What it does |
| --- | --- |
| **What the game calls** | |
| [public_entries.cpp](public_entries.cpp) | The functions that the game calls. Most only find the object and call its method. |
| [device.cpp](device.cpp) | Makes the one device, buffers and streams. Holds the listener of the 3-D sound. |
| [voice.cpp](voice.cpp) | What buffers and streams share: volume, pitch, mix bins, filters, place in space. |
| [buffer.cpp](buffer.cpp) | Buffers: samples, play, stop, position. |
| [stream.cpp](stream.cpp) | Streams: packets, end, flush. |
| [settings.cpp](settings.cpp) | Keeps what the game asked for, and turns the formats of samples into the library's own. |
| **The hardware side of a sound** | |
| [hardware_voice.cpp](hardware_voice.cpp) | Starts, pauses and stops the chip's voices. Decides in which list a voice plays. |
| [hardware_voice_sound.cpp](hardware_voice_sound.cpp) | Turns volume, pitch, filters, envelopes and the place in space into values of registers. |
| [hardware_voice_helpers.cpp](hardware_voice_helpers.cpp) | Asks whether a part was played. Turns bytes into samples and back. |
| [hardware_buffer.cpp](hardware_buffer.cpp) | Plays, pauses and stops buffers. It could signal when one reaches a chosen position, but no call here chooses any. |
| [hardware_buffer_samples.cpp](hardware_buffer_samples.cpp) | Tells the chip where a buffer's samples are, and where in them to begin. |
| [hardware_stream.cpp](hardware_stream.cpp) | Cuts packets into pieces, keeps the chip supplied, gives packets back. |
| **The chip** | |
| [hardware.cpp](hardware.cpp) | Sets up the chip, its signal processors and the output. |
| [processor.cpp](processor.cpp) | Gives out the 256 voices. Starts the signal processors again after an error. |
| [processor_events.cpp](processor_events.cpp) | The chip's interrupt, and the timers and events of the voices. |
| [output.cpp](output.cpp) | The output chip, which plays the finished rings. |
| [encoder.cpp](encoder.cpp) | Loads the program of the second signal processor and tells it where to read and write. |
| [effects.cpp](effects.cpp) | Loads the effects into the first signal processor, and changes their parameters. |
| [effects_cipher.cpp](effects_cipher.cpp) | Decrypts the effects, which the game loads as an encrypted image. |
| [effect_parameters.cpp](effect_parameters.cpp) | Turns hertz and decibels into the numbers that an effect reads. |
| [signal_processor.cpp](signal_processor.cpp) | The memory of the two signal processors. |
| **3-D sound** | |
| [sound_3d.cpp](sound_3d.cpp) | Calculates where a sound is from the listener, and what that does to volume, pitch and filters. |
| [flat_3d.cpp](flat_3d.cpp) | The formulas for it: direction, distance, front and rear, the Doppler effect, a filter for each ear. The game chooses them, and they ignore height. |
| [vector_length.cpp](vector_length.cpp) | The length of a vector. |
| [reverb.cpp](reverb.cpp) | Turns the description of a room into the parameters of the reverb effect. Says how much of each sound goes there. |
| **Memory and helpers** | |
| [memory.cpp](memory.cpp) | Decides from where the library takes its memory. |
| [shared_heap.cpp](shared_heap.cpp) | A small heap in what is left over at the end of the chip's memory blocks. |
| [page_pool.cpp](page_pool.cpp) | Gives out the page table through which the chip reads samples. |
| [physical_memory.cpp](physical_memory.cpp) | Finds how far memory is contiguous for the chip. |
| [objects.cpp](objects.cpp) | Counts references, and takes the library's lock. |
| [lists.cpp](lists.cpp) | Linked lists. |
| [units.cpp](units.cpp) | Decibels and pitches from plain factors and sample rates. |
| **For other libraries** | |
| [audio_decoder.c](audio_decoder.c) | Two functions of the music decoder in [wmadec](../wmadec/README.md). |
| [video_cable.cpp](video_cable.cpp) | The kind of video cable, for [libcmt](../libcmt/README.md) and [xapilib](../xapilib/README.md). |

## Good to know

- **The echo of a room** is made by a program of the first signal processor, an effect in the image that the game loads (`XAudioDownloadEffectsImage` in
  [public_entries.cpp](public_entries.cpp)). It writes the sound into 14 *delay lines*, pieces of memory, and reads it again later at several places: first
  single reflections, then the dense late reverb, which dies away. The game describes the room by twelve numbers of the public guideline I3DL2
  (`s_reverb_values` in [dsound_parameters.h](../../include/dsound_parameters.h)), such as volumes, delays, and the time until all is silent.
  `XAudioSetEffectData` ([effect_parameters.cpp](effect_parameters.cpp)) has `c_reverb_converter::convert` ([reverb.cpp](reverb.cpp)) turn them into the
  places, volumes and filters of the effect. A sound gets an echo if the game lets it play into the mix bin `_mixbin_reverb`. For a sound in space
  `sound_3d_reverb` ([reverb.cpp](reverb.cpp)) makes that part softer and duller by the walls that the game gives with `IDirectSoundBuffer_SetI3DL2Source`.
  `c_processor::update_reverb` ([processor.cpp](processor.cpp)) is not the way of the game's rooms: it only brings the usual values, once.
- The game has to call `DirectSoundDoWork` again and again. What may not be done in an interrupt waits for it, such as giving packets back.
- A buffer plays samples of the game, or allocates room for them itself. The game's must stay valid as long as the buffer has them, and
  those of a packet until the packet comes back. `c_buffer::lock` keeps no memory locked: it only says where to write.
- There are two locks. `c_library_lock` keeps other threads out. `c_irql_lock` raises the interrupt level, which keeps deferred procedures
  out as well, but not the interrupt itself. Code at a raised level may not wait, so there the first lock does nothing.
- The game gives volumes in hundredths of a decibel, 0 or below. A pitch 4096 higher is an octave higher.
- `c_buffer::stop` ends a sound at once, also one that repeats. `IDirectSoundBuffer_StopEx` (37b71b) can let it leave its loop and fade out.
  Its time is in units of 100 nanoseconds: 0 is now, and a negative time counts from now.
- The library runs on a PC of today, on a made-up chip with a small mixer: [NATIVE_SOUND.md](../../docs/NATIVE_SOUND.md) says how, and shows what the
  chip is told when a sound begins.
- A port without this chip finds the border at `c_processor`, `c_hardware_voice`, and the classes for a buffer and for a stream that are made
  from it, all in [dsound_hardware.h](../../include/dsound_hardware.h). What lies above them never touches a register: the calls of the game,
  the settings, the 3-D sound. `compute_volumes` and `compute_pitch` ([hardware_voice_sound.cpp](hardware_voice_sound.cpp)) say how loud a
  voice is in each mix bin and how fast it plays. What the chip does by itself has no source here, so a port has to write it: unpacking
  compressed samples, filters, oscillators and envelopes, the mix, the effects.
- The programs of the signal processors are data, in the executable or in a file of the game. The source loads them and does not say what is
  in them.
