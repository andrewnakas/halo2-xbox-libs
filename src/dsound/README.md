# dsound: DirectSound

DirectSound plays buffers and streams through the console's audio chip. A buffer can play the same samples repeatedly.
A stream takes packets as they arrive. The game (the *title*) can also send a stream through a buffer that gives it a place in space.

## Start here

1. [dsound_lib.h](../../include/dsound_lib.h) explains the terms used throughout the library.
2. `DirectSoundCreate` (37d797) gets the shared device. If needed, `c_device::open` ([device.cpp](device.cpp)) sets up the chip
   and starts four buffers that play silence into mix bins 0 through 30. A *mix bin* is one of the chip's 32 sums of sounds.
3. Use `IDirectSound_CreateSoundBuffer` (37d4be) or `IDirectSound_CreateSoundStream` (37d4e2) on that device.
   The shortcuts `DirectSoundCreateBuffer` and `sound_create_stream` can create the device themselves.

## How it works

**A buffer, from the call to the speaker.** Follow a buffer that plays samples from the game.

1. `c_buffer::open` ([buffer.cpp](buffer.cpp)) creates the settings and the *hardware side*, the object that talks to the chip.
2. `c_hardware_buffer::prepare` ([hardware_buffer.cpp](hardware_buffer.cpp)) takes processor voices when the buffer opens and
   maps the data when available. With `k_voice_takes_late` both steps wait for playback. Either can fail if resources run out.
3. `c_processor::take_voices` ([processor.cpp](processor.cpp)) assigns one of 256 processor voices per pair of channels or single
   remaining channel. Voices 0 through 63 serve sounds with `k_voice_3d` or `k_voice_takes_first_64`. Other sounds use the rest.
4. `c_hardware_voice::take_voices` ([hardware_voice.cpp](hardware_voice.cpp)) writes the format, mix bins, volumes and pitch to the chip.
5. `IDirectSoundBuffer_SetBufferData` (37cc4a) lets the buffer borrow the game's samples. `c_page_pool::map`
   ([page_pool.cpp](page_pool.cpp)) reuses a matching page range or locks the pages and enters their physical addresses in a table.
6. `IDirectSoundBuffer_Play` (37b6df) calls through to `c_hardware_buffer::play`. For a fresh buffer, `c_hardware_buffer::play_range`
   ([hardware_buffer_samples.cpp](hardware_buffer_samples.cpp)) sets the sample range and loop. `c_hardware_voice::start` puts
   the voices on one of three lists. The chip reads and mixes 32 samples per channel at a time.
7. The first signal processor runs effects such as reverb. `c_hardware::init_effects` ([hardware.cpp](hardware.cpp)) starts it.
   `c_encoder::share_input` ([encoder.cpp](encoder.cpp)) maps the second processor's input so the first can write there.
8. `c_encoder::set_analog_output` and `c_encoder::set_digital_output` assign two output rings to the second processor,
   one for plain samples and one for an encoded stream.
9. `c_hardware::init_output` sends plain samples to both outputs unless the digital output uses the encoded stream.
   After each block an interrupt calls `c_output_channel::next_block` ([output.cpp](output.cpp)) to advance the count.
10. At the end of the buffer, `c_processor::handle_interrupt` ([processor_events.cpp](processor_events.cpp)) handles the chip's
    report. The last processor voice triggers removal from the list. A deferred procedure calls `c_hardware_buffer::poll` to finish the stop.

**A stream.** The game calls `c_stream::add_packet` ([stream.cpp](stream.cpp)). This call fails if all packet slots are full.

1. `c_hardware_stream::add_packet` ([hardware_stream.cpp](hardware_stream.cpp)) locks the sample pages and queues the packet.
   Unless the game is holding packets back, `turn_parts` tries to fill both parts of the stream.
2. The chip alternates between two lists of up to 16 pieces each. `add_to_part` splits packets into physically contiguous pieces
   of whole sample blocks. A packet belongs to the part that holds its last piece. The first filled part starts playback.
3. On notification, `c_hardware_stream::poll` calls `turn_parts` to refill played parts. If both run dry, the stream pauses.
   It stops if the game marked the last packet or the requested release has ended.
4. Call `DirectSoundDoWork` (37b844) regularly to return finished packets and handle other pending events.
   With `k_voice_packets_at_once`, `turn_parts` returns finished packets itself.

**A sound in space.** `DirectSoundUseLightHRTF4Channel` selects the formulas in [flat_3d.cpp](flat_3d.cpp).
`IDirectSoundBuffer_SetPosition` (37c668) updates a playing or paused 3-D voice immediately. With `k_ds3d_deferred` the change
waits for an update such as `c_device::commit_deferred_settings`. A stopped voice keeps its own changes until it starts.
A commit clears the listener's change flags even while a voice is stopped. On restart the voice can still use the old listener position.

1. `c_hardware_voice::update_3d` ([hardware_voice_sound.cpp](hardware_voice_sound.cpp)) calls `sound_3d_locate` and
   `sound_3d_compute` ([sound_3d.cpp](sound_3d.cpp)). Distance and direction use the horizontal plane. The Doppler calculation
   uses velocity and can raise the pitch by at most one octave. Changing the position alone supplies no velocity.
2. `flat_3d_front_and_rear` divides power between front and rear if there are rear speakers. `flat_3d_head_filters` chooses
   a pair of ear filters at three-degree intervals. For a sound on the left, it swaps the pair and `update_head_filter`
   sends the delay with a minus sign. `c_hardware_voice::apply_3d` sends changes in volume, pitch and filters.

## The files

| File | What it does |
| --- | --- |
| **What the game calls** | |
| [public_entries.cpp](public_entries.cpp) | Public entry points. Most find the object and call its method. |
| [device.cpp](device.cpp) | Creates the device, buffers and streams. Updates the listener. |
| [voice.cpp](voice.cpp) | Sets volume, pitch, mix bins, filters and position. |
| [buffer.cpp](buffer.cpp) | Gives a buffer its samples and controls playback. |
| [stream.cpp](stream.cpp) | Accepts packets and handles end and flush requests. |
| [settings.cpp](settings.cpp) | Keeps the settings and converts sample formats to the internal description. |
| **The hardware side of a sound** | |
| [hardware_voice.cpp](hardware_voice.cpp) | Starts, pauses and stops the chip's voices. Decides in which list a voice plays. |
| [hardware_voice_sound.cpp](hardware_voice_sound.cpp) | Converts volume, pitch, filters, envelopes and 3-D settings to register values. |
| [hardware_voice_helpers.cpp](hardware_voice_helpers.cpp) | Checks notifications and converts between byte and sample counts. |
| [hardware_buffer.cpp](hardware_buffer.cpp) | Plays, pauses and stops buffers. Only internal calls can set events at playback positions. |
| [hardware_buffer_samples.cpp](hardware_buffer_samples.cpp) | Sets the sample range, loop and starting position. |
| [hardware_stream.cpp](hardware_stream.cpp) | Splits packets, feeds the chip and returns finished packets. |
| **The chip** | |
| [hardware.cpp](hardware.cpp) | Sets up the chip, its signal processors and the output. |
| [processor.cpp](processor.cpp) | Gives out the 256 voices. Starts the signal processors again after an error. |
| [processor_events.cpp](processor_events.cpp) | Handles chip interrupts, voice timers and events. |
| [output.cpp](output.cpp) | Sets up the output channels and handles block completion. |
| [encoder.cpp](encoder.cpp) | Loads the program of the second signal processor and tells it where to read and write. |
| [effects.cpp](effects.cpp) | Loads the effects image and updates effect states. |
| [effects_cipher.cpp](effects_cipher.cpp) | Decrypts the effects, which the game loads as an encrypted image. |
| [effect_parameters.cpp](effect_parameters.cpp) | Turns hertz and decibels into the numbers that an effect reads. |
| [signal_processor.cpp](signal_processor.cpp) | Maps memory for both signal processors. |
| **3-D sound** | |
| [sound_3d.cpp](sound_3d.cpp) | Finds a voice relative to the listener and updates volume, pitch and filters. |
| [flat_3d.cpp](flat_3d.cpp) | Calculates direction, distance, speaker levels and Doppler pitch. Selects the ear filters. |
| [vector_length.cpp](vector_length.cpp) | Calculates the length of a vector. |
| [reverb.cpp](reverb.cpp) | Calculates room parameters and the levels and filters for direct and reflected sound. |
| **Memory and helpers** | |
| [memory.cpp](memory.cpp) | Allocates memory from the shared heap or the kernel. |
| [shared_heap.cpp](shared_heap.cpp) | Uses spare space at the ends of shared memory blocks as a heap. |
| [page_pool.cpp](page_pool.cpp) | Maps buffer samples into the chip's page table. |
| [physical_memory.cpp](physical_memory.cpp) | Measures runs of physically contiguous memory. |
| [objects.cpp](objects.cpp) | Counts references and takes the library's lock. |
| [lists.cpp](lists.cpp) | Moves entries between linked lists. |
| [units.cpp](units.cpp) | Converts amplitude to decibels and playback rate to pitch. |
| **For other libraries** | |
| [audio_decoder.c](audio_decoder.c) | Chooses windows and reconstructs low-rate spectra for [wmadec](../wmadec/README.md). |
| [video_cable.cpp](video_cable.cpp) | The kind of video cable, for [libcmt](../libcmt/README.md) and [xapilib](../xapilib/README.md). |

## Good to know

- **Sample memory.** Keep borrowed samples valid until the buffer releases them or the stream returns the packet.
  A buffer can allocate its own memory if you supply a size and a null data pointer. `c_buffer::lock` returns one or two regions
  to write. Playback continues.
- **Volume and pitch.** Volume is in hundredths of a decibel. Zero means full volume before headroom. Pitch zero means
  48,000 samples per second. Adding 4,096 raises the pitch an octave.
- **Stopping.** `c_buffer::stop` requests an immediate stop and saves the position of a sample buffer. The chip can finish
  the stop later. `IDirectSoundBuffer_StopEx` (37b71b) can start the envelope's release with `k_stop_by_release`.
  Add `k_stop_leave_loop` to continue past the loop during release. Times are in 100 ns units. Positive times are system times,
  negative times count from now, and zero or a past time means now.
- **Locks.** At normal interrupt level `c_library_lock` keeps other threads out. At raised levels it skips the lock.
  `c_irql_lock` raises the level if needed to block deferred procedures. The device interrupt can still run.
- **Room sound.** `XAudioDownloadEffectsImage` ([public_entries.cpp](public_entries.cpp)) loads effects from a file or an
  executable section. For reverb, `XAudioSetEffectData` ([effect_parameters.cpp](effect_parameters.cpp)) reads the effect state
  and calls `c_reverb_converter::convert` ([reverb.cpp](reverb.cpp)). It uses the lengths of 14 delay lines and twelve I3DL2
  room settings in `s_reverb_values` ([dsound_parameters.h](../../include/dsound_parameters.h)). Decay time measures a 60 dB drop.
  The converter sets delays, levels and filters for early reflections and late reverb. `c_processor::update_reverb` can supply
  the listener's default room if a reverb effect is mapped at the first commit of the listener's settings.
- **Each sound's echo.** Route the sound to `_mixbin_reverb`. For a 3-D buffer, `IDirectSoundBuffer_SetI3DL2Source` sets
  obstruction and occlusion. `sound_3d_reverb` calculates separate volumes and low-pass filters for the direct and reverb paths.
  The direct path accounts for both obstruction and occlusion. Of the two, only occlusion affects the reverb path.
- **On a PC.** [NATIVE_SOUND.md](../../docs/NATIVE_SOUND.md) follows a buffer through the simulated chip.
  `compute_volumes` and `compute_pitch` ([hardware_voice_sound.cpp](hardware_voice_sound.cpp)) calculate the register values.
  [mixer.c](../../native/dsound/console/mixer.c) already unpacks compressed samples, filters voices and mixes stereo sound.
  The native chip omits the console's signal processor programs. Use `g_mixer_effects` to supply your own effects.
