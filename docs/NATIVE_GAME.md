# What the game asks of its libraries

These tables show which library calls Halo 2 makes, how often it makes them, which arguments it supplies and what a port
can get wrong. For individual calls, see [system](NATIVE_SYSTEM.md), [graphics](NATIVE_GRAPHICS.md), [sound](NATIVE_SOUND.md),
[network](NATIVE_NETWORK.md) and [online service](NATIVE_ONLINE.md).

- [How it was measured](#how-it-was-measured)
- [What a player notices first](#what-a-player-notices-first)
- [Sound](#sound), [music](#music), [films](#films), [voices](#voices)
- [Gamepads](#gamepads), [the base library](#the-base-library), [the C library](#the-c-library)
- [The network](#the-network) and [an evening of System Link](#an-evening-of-system-link)
- [Graphics](#graphics): the [states](#states) and the [other calls](#other-calls)
- [What the game did not ask](#what-the-game-did-not-ask)
- [The libraries in the game](#the-libraries-in-the-game): how to put them in the place of a port's own layer, and
  [graphics beside a port](#graphics-beside-a-port)

## How it was measured

[halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled) has a port of the game to Linux, which has functions of its own in place of these
libraries. A copy of it was built with a small function in front of each of theirs, which counts the call, notes its values and passes it on. It ran without a
window in three situations: the start with its menus, some minutes of play by a program that moves the player, and a match of two copies on one PC. So the
calls are those of the game itself, compiled from its source.

- **What a library makes of a call** was found by giving the noted calls to the original in the emulator and to the library built from `src/`, as the
  [tests](NATIVE.md#what-is-where-in-native) do. The two were equal each time: 91,630 calls for sound, 1,200 for gamepads, 211,000 for graphics. Where the notes
  were no help, made-up input took their place: texts and numbers for printing, music, films, speech, packets that get lost.
- **What goes wrong** is what the port made of the same values before anybody compared. An entry with a star was not seen there: it only follows from the
  values.
- **A minute** is the number of calls in a minute of play. An *m* stands behind it if it was counted in a match, an *s* for the start and its menus, *once*
  for calls that are only made when something is set up.

The regular suite includes `shadows`, `own_commands`, `streams_in_space`, `to_the_end`, `nearby`, `match`, `search`,
`nobody_answers`, `back_again`, `soft_speech`, `signatures_at_once`, `printing` and `control_words`. The examples omit game text, sound, pictures and filenames.
They also omit the ear filter responses, early echo times and network defaults stored in executable tables.

## What a player notices first

1. A sound from the side is silent in the other headphone, and one from behind sounds like one from ahead: [places](#sound).
2. Raising [spatial sounds](#the-two-ears) to their unfiltered level makes them too loud beside music and speech.
3. An [equalizer](#sound) cuts too much from radio speech. Voices sound thin and quiet.
4. [Music](#music) starts a twentieth of a second early or late.
5. A [disguised voice](#voices) sounds too low, too loud and too clear.
6. When one player speaks, [other voices](#voices) stay at full volume in that player's headset.
7. A [movie](#films) loses the end of its sound and its last picture disappears at once.
8. Shadows lose their stripes and marks on the ground shift at shallow angles. See [graphics states](#states).

## Sound

The game keeps a number of buffers in space, and plays nearly every sound as a stream into one of them. The buffer has the place, the walls and a filter, the
stream has the sound, its volume and its pitch. Such a buffer needs no call of `IDirectSoundBuffer_Play`. A *mix bin* is one of the 32 sums in which the chip
adds all sounds up.

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `DirectSoundUseLightHRTF4Channel` | once | | Only horizontal position determines direction. The library selects ear filters in 3-degree steps. | Dividing by the full distance places a sound equally far up and right only halfway to the right. One position in 13 was more than 20 degrees above or below the listener. |
| `IDirectSoundBuffer_SetPosition` | 4,016 | relative to the player at frame end | Both speakers get full volume through [separate ear filters](#the-two-ears). The far ear hears the sound later. | Panning can silence the far ear and lose the difference between front and back. A quarter of positions were near 90 degrees. Normalizing the filters or using equal gains without filters makes the sound too loud. |
| the same with rear speakers | | | all of it to the front up to 45 degrees from ahead, all to the rear from 135 on, in between a straight line for the power. That ends with a jump half a meter from the listener, measured on the ground: nearer than that no pair gets more than 5/8 of the power, and a sound above or below the listener is half in front and half in the rear. Left and right as with two speakers, and both pairs get the filters of the same angle; a sound behind has those of its mirror image ahead | a smooth curve over the whole circle: at 45 degrees something is in the rear already. The distance with the height in it, so that a sound at the listener's own feet comes from one pair only |
| `IDirectSound_SetPosition`, `IDirectSound_SetOrientation` | once | | the listener never moves; the game turns the places | |
| `.._SetMinDistance`, `.._SetMaxDistance`, `.._SetRolloffFactor`, `.._SetDopplerFactor` | once | the largest float for both distances, 0 for both factors | distance and speed change nothing: the game calculates both itself, and sends them as volume and pitch | \* a distance that makes a sound softer a second time |
| `IDirectSoundBuffer_SetI3DL2Source` | 1,508 | walls between the player and the sound | less volume, and less of the high tones, by the share that the game gives | above 5 kHz too dull: 2.5 dB at 12 kHz behind a wall of 9 dB |
| `IDirectSoundStream_SetMixBins` | 5,838 | the mix bin that the buffers in space play (`_mixbin_mixing`), and those of the effects | each has a volume of its own besides that of the stream | \* a stream that goes to one place only: no echo |
| `.._SetVolume` | 6,919 | hundredths of a decibel, 0 or below | cut to 1/64 of a decibel | |
| `IDirectSoundStream_SetPitch` | 1,861 | 4,096 per octave. Zero means 48,000 samples/s. At 22,050 the pitch is −4,597 and at 44,100 it is −501. | The chip [interpolates through eight samples](NATIVE_SOUND.md#what-was-measured-on-a-console). | Linear interpolation loses 2 dB from 4 to 12 kHz at 22,050 samples/s and above 12 kHz at 44,100. Both rates add hiss above the original tones. |
| `IDirectSoundStream_SetEG` | 621 | full level, 0.1 s release | Release lasts about nine units of 512 samples at 48,000 samples/s. The [level](NATIVE_SOUND.md#what-was-measured-on-a-console) drops 20 dB in 0.03 s and reaches silence at 0.09 s. | Halfway through a linear fade the drop is only 6 dB. The console drops 34 dB. |
| `IDirectSoundStream_SetLFO` | 1,241 | 43.69 speed units per hertz. The game writes 16 per volume unit. | The chip keeps 15 delay bits, at most 21.8 s. Volume depth 128 becomes −128. [Depth 16 gives 2 dB](NATIVE_SOUND.md#what-was-measured-on-a-console). | Using 1 dB or a sine wave in place of a triangle |
| `.._SetFilter` | 2,129 | Usually off or low-pass. Radio speech uses a 1,200 Hz low-pass filter and an equalizer that cuts 150 Hz completely. | [Bandwidth stays constant](NATIVE_SOUND.md#what-was-measured-on-a-console) as the cut deepens. Speech loses 0.4 dB at 300 Hz. For amplitude ratio g the game writes (g − 1) × 8,192 for a boost and −(1 + g) × 8,192 for a cut. | A textbook peaking filter widens the cut. Speech loses 22 dB at 300 Hz and 16 dB at 500 Hz. It sounds thin and 4 to 6 dB too quiet. |
| `c_stream::add_packet`, `c_stream::get_status` | 1,087; 26,525 | fewer than two packets per sound, frequent polling | the game normally gets finished packets back in `DirectSoundDoWork`. With `k_voice_packets_at_once` the stream can return them during polling. Before the first packet the stream never reports *paused*, even after `IDirectSoundStream_Pause`. If it runs dry before the end, it reports *paused* until the next packet | |
| `IDirectSoundStream_FlushEx` | 120 | time 0, both flags | the sound fades by its release, and its packets come back after that. Those that were given up have the status 0x80004004 | \* the sound stops with a click |
| `IDirectSoundStream_Pause`, `IDirectSound_SynchPlayback` | 622; 2 | 0, 1, and 2 for sounds that belong together | with 2 they wait, and all start in the same frame of the chip | \* the parts of one sound drift |
| `.._SetHeadroom` | once | 0 | the library subtracts headroom from the volume in hundredths of a decibel. **The default is 600.** It is 0 for voices that read a mix bin or request one of the first 64 hardware voices. That includes all 3D voices | each unit taken for a halving |
| `XAudioSetEffectData` | 166 | rooms and speech by radio, in hertz, decibels and seconds | the echo runs at 24,000 samples a second, so nothing above 12 kHz comes back. The first echoes come at four fixed parts of the way to the late one. A filter is sinh(1 / (2 x quality)) wide | the textbook's 1 / (2 x quality): at a quality of 0.5 a filter lets up to 2.6 dB too much through |
| `IDirectSound_CommitDeferredSettings`, `DirectSoundDoWork` | 1,749 | once a picture | only now do the places count, all at once | |

### The two ears

A spatial sound changes tone and reaches the far ear later. The game supplies the ear filters declared as
`g_head_filters` in [flat_3d.cpp](../src/dsound/flat_3d.cpp). The response table stays in your executable.

To measure the difference, play noise through the [mixer](NATIVE_SOUND.md#the-mixer) with and without a position.
Keep the filters' original gain. Music and speech sent straight to the speakers keep their own level.

For a third measurement, send the same signal both ways, as the game does with speech in a scene. The waves add together.
Matching loudness alone can change the tone. The mixer adds both paths in the same frame. The
[console timing is uncertain](NATIVE_SOUND.md#what-is-still-a-guess).

The library approximates the arctangent with a straight line in each eighth of a circle. It is exact at multiples of 45 degrees
and can miss by 4 degrees. At 15 degrees it selects the filters for 12, and at 60 it selects those for 63.

Even a sound straight ahead passes through filters. A sound to one side loses some high frequencies in the nearer ear. Blending filters spaced 30 degrees apart gives a poor match halfway between them.
A shorter filter must also fit frequencies above 12,000 Hz. Ignoring them let too much through and caused clicks.

## Music

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `WmaCreateInMemoryDecoderEx` | once per piece | callback that supplies file data in chunks | The decoder runs on demand. It skips the initial fade-in, 2,048 samples per channel for fixed blocks of that size or 1,024 plus half the first block for variable blocks. **It skips two frames (4,096 samples here)** if the first block has its own weights and all channels encode only zeros. Every piece compared began this way. | A fixed skip starts the music 0.046 s early or late and shifts what follows. |

## Films

The names are those of the game's source; [src/bink](../src/bink/README.md) has the functions as `movie_open` and so on.

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `bink_open_movie` | once | 0; or 0x8002000 while the game copies from the disc: the whole file at once, and no helper thread that reads ahead | the sound buffer of a film holds 600 ms | |
| `bink_is_frame_pending` | 408,000; 7,276,040 s | asked without a break | after the first decode, 1 until the picture is due. If sound runs dry during a track, `movie_next_frame` stops it, tries to refill the ring, resets the clock and restarts sound | |
| `bink_decode_current_frame`, `bink_copy_decoded_frame`, `bink_advance_movie_frame` | once a picture | 32 bits for a pixel, the whole picture | the fourth byte of each pixel is 0 | |
| the end | | | the last picture stays as long as each other one, and its sound plays meanwhile: 90 pictures at 30 a second take 3.0 s | the wait after it is over at once, and the last 33 ms of sound are cut |
| `bink_track_set_mix_bins`, `bink_track_set_bin_volumes` | once | two speakers, or four with rear ones: 0x8000 for the front, 0x5472 for the rear | a volume v gives 33.3 x log10(v / 32,767) dB, so the rear is 6.0 dB softer | the usual 20 x log10 gives 3.6 dB |

## Voices

The game says who is there, how loud each is, and who wants to be disguised. All else is decided in the engine, [src/xvoice](../src/xvoice/README.md).

| What | Values of the game | What the library does | What goes wrong |
| --- | --- | --- | --- |
| `XHVEngineCreate` | 15 players elsewhere, 4 here, `max_out_of_range` 32 | of the players here two at most are packed in the same 20 ms | |
| `XHVEngine_SetVoiceMask` | off, or one disguise with resonances, pitch and whisper, without a robot | each value goes from 0 to 1, and below 0 it is off. A pitch p multiplies the frequency by 0.5 + 3p, resonances v are read at 0.65 + 0.85v times the frequency. *Whisper* is the share of the voice that is **left**, 0 a pure whisper, and while it is on the pitch stays | pitch taken for the factor, whisper for the share of breath: a voice of 120 Hz comes out at 60, twice as loud |
| what is sent | | The built-in detector marks a 20 ms block loud if a sample's magnitude exceeds 600, or 800 after a loud block. It sends quiet blocks for 200 ms at startup and after loud blocks. This keeps speech between the thresholds intact. | A noise threshold can send extra audio. Keeping the higher threshold after the first loud block cuts off soft speech. |
| `XHVEngine_IsTalking` | 1,425 a minute m | true for a remote player if the engine sent the next 20 ms to the decoder, even on a decoding error | true until some time after the last packet: the sign beside the name stays on in pauses |
| while a player speaks | | the others get softer in this player's headphone, by 12 dB after 340 ms, and come back as slowly. What the engine sets for the effect that plays them is 1/8 as long as the player is silent, and at last 1/32 | nothing of that. \* The 1/8 taken for a volume: all voices are 18 dB softer |
| `XHVEngine_SetMixBinMapping`, `XHVEngine_SetPlaybackPriority` | three speakers by direction and distance, then the priority; at a distance the priority that mutes | a new voice is silent until it has a priority. The first one after a silence sets the full volume, so a voice that comes near is loud until the volumes are set again | all hear a new player at once |
| packets that are late | | kept for 240 ms at first, 80 to 500 later, changed by the losses and only between two pieces of speech. In a match of two copies on one PC a word took 0.37 to 0.52 s from the microphone to the other headphone | a smaller store: speech comes 0.3 s sooner than on the console |
| packets that are lost | | for one the last one is played again, then silence | the voice goes on and fades |
| packets with a wrong number | 32 | The engine drops packets more than 500 ms from the expected time. It resynchronizes on the 33rd consecutive outlier and uses that packet. | Restarting on a gap of 32 causes a jump. |

## Gamepads

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `XInitDevices`, `XInputOpen` | once | 4 gamepads, 4 microphones, 4 headphones | a gamepad that is put in later is told of after 0.1 to 0.3 s | |
| `XInputGetState` | 1,748 | each gamepad in each picture | never waits. After removal each read on the open handle gives 1167 and the last report | \* a pressed button that stays, or a report of zeros where the game expects the old one |
| `XInputSetState` | 1,748 | the speeds of both motors, 0 while the game pauses | the record is busy until its first field is no longer 997. Only then does the game send the next order | \* a field that is never set back: the motors run on |

## The base library

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `GetTickCount` | 617,932 | asked in loops | grows by 1 in each millisecond | \* steps of 10 to 16 as in Windows, or a call that is slow |
| `SwitchToThread` | 7,158; 64,331 s | in loops that wait | 0 if no other thread was ready | |
| `WaitForSingleObject`, `ReleaseMutex`, `ReleaseSemaphore` | 10,765; 9,079; 1,687 | no limit of time | as in Windows | |
| `ReadFile`, `WriteFile`, `SetFilePointer` | 1,436 / 250 / 1,684 | | On success `SetFilePointer` preserves the last error unless it returns 0xffffffff. Then it clears the error. | Always clearing it hides an earlier error. |
| `XCreateSaveGame` | once for a file | `OPEN_EXISTING` to look for one, `CREATE_NEW` to make it | none there is error 3, a path that does not exist | 2, a file that does not exist |
| `XCalculateSignatureBegin`, `.._Update`, `.._End` | 21 s | kind 1 for what belongs to this console, 0 for what may leave it; the head first, then pieces of the file. Some are given up | several can go on at once; `.._End` without a place for the result only gives the memory back | a signature without the console's key: neither side takes a file of the other |
| `FileTimeToLocalFileTime` | not in these runs | the time of a file | takes the difference that holds today, not the one at that time | in the other half of the year the hour is another one than on the console |

## The C library

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `_vsnprintf` | 31,684 | The game reserves the last byte and writes its own zero. | At exactly the limit the call returns the length without a final zero. Longer output gives a negative result. | \* Modern `vsnprintf` terminates the text when space permits and returns the full length required. |
| `_vsnwprintf` | 6,371; 29,457 m | the same with 16 bits for a character | the same. `%s` is a wide text here | \* with 32 bits for a character, or `%s` for bytes |
| both | | 26 forms of format in the game's source | -0.0 has no sign: `%.2f` gives `0.00`. `%.0f` of 0.5 is 1. An exponent has three digits | `-0.00` on the screen. \* 0 for one half |
| `iswalnum`, `iswspace` | not in these runs | each character of a name that the player types | letters and digits up to 255 only, among them ¹, ² and ³. 160 is a space | letters from 256 on count as well: a name of these alone is taken |
| `_control87`, `_clearfp` | 5,563; 1,939 | 0x9001f: 53 bits, to the nearest, no exceptions. Before and after the physics | | \* other bits in the last place, and two consoles that calculate the same match drift apart |

## The network

The game starts it with 12 pages of memory, 24 sockets with 8 KB each way, 40 channels, and a few more limits of that kind. All times and numbers of tries
are 0: the defaults of the library.

| Call | A minute | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| `sendto`, `recvfrom` | 1,599 m; 8,859 m | one datagram in most pictures; it takes until there are no more | the last call fails with 10035 (`WSAEWOULDBLOCK`), which the game asks for each time | |
| `XNetGetConnectStatus` | 3,590 m | before the match, too | 0 before anything was sent, 1 while the other is asked, 2 when it has answered, 3 as soon as it has closed the channel or nothing has come for a long time. If it never answers, 3 comes much sooner: after the last of several questions | always 2: the game never learns that the other is gone |
| `XNetGetEthernetLinkStatus` | 1,748 | in each picture | whether a cable is there | |
| `XNetQosListen` | once | at first without data, then with, then with a rate; stopped at the end | who asks before there are data is told so, and that ends its question | |
| `XNetQosLookup` | once for a list | 8 pairs with 16,384 or 65,536 bits a second, or data only with 4,096; many targets at once | who does not answer is given up after several tries. A target asked for its data only has 65,535 for both times | 2 s in all: an answer that comes later is lost |
| the rates in its answer | | the game shows them | measured by the time between the two packets of a pair; at most the rate of the own line, 10,000,000 | the rate that the game has asked with |

## An evening of System Link

System Link is the game's word for a match between consoles on one local network. Two to twelve copies of the game played whole evenings on one PC: the search, a
lobby, a match, the lobby again, a second match. A program between them was their switch: it pulled out cables, lost packets, held them up or sent them twice.
Each evening ran twice, once with this library under every copy and once with a port's own network, and every machine wrote down once a second what its player saw.
As long as nothing went wrong nobody could tell the two apart: a session was found at the first question, and all saw the same players with the same points at the
same places, 0.34 of the game's units apart at most.

What makes an evening good or bad is how soon the others learn that somebody is gone. There are three ways:

- **The machine says so.** The library closes its channels with a last message, and in the next picture `XNetGetConnectStatus` gives 3 on the other machines. It
  does so when a player leaves, and also when the console is switched off by its button: the kernel tells the library (`HalRegisterShutdownNotification`).
- **It begins anew.** A console that lost its power and is on again asks for a channel, and the other one closes the old channel at that moment: the run
  [`back_again`](NATIVE_NETWORK.md#the-secure-session).
- **It says nothing.** Then the game decides by a clock of its own, long before the library gives the channel up. After 10 s of silence it closes the connection
  and tries to open it again, and after 22 s the player is gone. If it was the host, the world stands still for the others from the tenth second on, and one of them
  takes over after 40 s.

| What happens | With the library | What goes wrong |
| --- | --- | --- |
| a player leaves by the menu | the others know in 0.1 s. If it was the host, another one leads after 0.1 s in the lobby and 0.5 s in a match | |
| a console is switched off | a guest is gone after 0.1 s. Without the host the world stands still at once, and another one leads after 28.5 s | a program that is ended by the system says nothing: its player stands there for 22 s, and a new host leads after 41 s |
| its power goes, or the program falls over | gone after 22 s; a match that is just loading waits as long | |
| it is on again before that | the others let the old player go when it asks for a channel. Its first tries to join fail with a dialog, one to four of them, then it is in | nobody closes the old channel: the first join waits in vain, and only the second one holds |
| its cable is out, if only for 2 s | `XNetGetEthernetLinkStatus` gives 0, and the game stops the library at once. In a match a dialog says that the game is lost; in the lobby the player is alone in one after a while. The others see the old player for 22 s | nothing, and that is better: a port that looks at its network cards once in a while does not notice, and the match goes on. It should give up later than the others do, who wait for 22 s |
| nothing comes through, but the cable is in: a switch without power, a bad wireless link | up to 20 s the player only stands still for the others, then all goes on | |

A poor wire, on the other hand, goes almost unnoticed. With 40 of 100 packets lost, or with 250 ms on the way, everybody stayed in the match. Only the way into a
lobby took longer, and a try to join failed now and then. The voices of four machines came through whole, 0.2 to 0.5 s late in the lobby and 0.25 s in a match.
In the run without a router, the game could host once it had an [address](NATIVE_NETWORK.md#the-address).

## Graphics

112 million calls and 9.4 million draws in eleven minutes. Two thirds of the calls set a state. The numbers of the states are those of `_rs_` and `_ts_` in
[d3d8_lib.h](../include/d3d8_lib.h). Values such as 203 and 8001 are the numbers of OpenGL, in hexadecimal. *As it is*: the value goes to the chip unchanged.
[NATIVE_GRAPHICS.md](NATIVE_GRAPHICS.md#the-states) says what each state tells the chip.

### States

| State | Sets | Values of the game | What the library makes of them | What goes wrong |
| --- | ---: | --- | --- | --- |
| 57, 64 depth function and write | 1.5 M | 202, 203, 204, 207; 0, 1 | as it is | |
| 58, 60, 61 alpha test | 1.3 M | 201, 204, 205; 0, 1; four references | as it is | |
| 59, 62, 63, 74, 75 blending | 3.4 M | 0, 1, 300 to 307, 8001, 8003, 8004; the sum, the larger one | as it is, the constant color too | \* red and blue exchanged |
| 67 color write | 1.1 M | none, colors, alpha, all | as it is | |
| 68 to 73, 144, 145 stencil | 1.9 M | keep, replace, always; masks ff | off in the chip while there is no depth buffer | |
| 77, 78, 81 offset | 1.2 M | 550 with a slope of 2, -200 with 0 | as it is, into the same places of the chip as 149 | |
| 149 bias | 927,000 | 0, 1 | a bias n is an offset of -n with a slope of -n / 4, and 0 turns every offset off. **The last call counts:** the game sets 77 to 81 for its map of shadows and then a bias of 0 | the two kept apart: 3 % of the draws into that map keep an offset that the console has lost. The bias taken for the whole slope: a mark shines through what stands before it |
| 82 depth clip | 187,000 | 0, 1, 10 | 0 and 1 leave out what is too near or too far, 10 holds it at the limit | |
| 83 stipple | 415,000 | 0, 1 | as it is | |
| 92 fog, 138 its color | 1; 19,000 | on; three colors | the fog of the vertex goes through unchanged; in the color red and blue change places | |
| 139 fill, 141 two-sided | 39,000; 2,700 | areas; 0, 1 | the backs get the same fill mode | |
| 143 depth test | 920,000 | 0, by z, by w | off in the chip while there is no depth buffer. By w also changes the range that is cut | \* z compared where the game wants w |
| 146, 147 front, cull | 1.7 M | 900, 901; 0, 900, 901 | the game names a direction, the chip a side: 146 decides whether a direction in 147 means front or back. Zero in 147 turns culling off | \* the wrong side after 146 has changed |
| 116 to 123 points | | weather only: a texture on each point, a size by distance with the factors 0, 0 and 1.0 | eight numbers from the factors, the limits and the height of the viewport | nothing: the program for the vertices gives each point its size |
| 150, 158, 159 | 765,000 | 0; 158 also 110 | off. 159 is noise for packed colors. 158 lets alpha choose the samples of a pixel, and without the switch for several samples nothing comes of it | |
| 154 samples | 45,000 | 0, 2 (four) | only for the back buffer itself. The game sets it while its map of shadows is the target, so the library saves the mode for later | \* four samples where the console has one |
| 156 shadow function | 48,000 | 200, 204 | the value - 200 | |
| 157 line width | | weather only | after scaling, the nearest eighth of a pixel, 63.875 at most, and 0 below a sixteenth | the width as it is |
| 10 to 25, 43, 44 constants of the pixel program | 4.9 M | colors | as they are | |
| stage 0 to 2 | 7.6 M | repeat, last pixel, border | as it is | |
| stage 3, 4, 5, 8 filters | 10.5 M | point, linear; anisotropic with 4 | if one of 3 and 4 is anisotropic both use linear filtering with that anisotropy, or point for 0. A convolution filter takes precedence | only one of the two |
| stage 6, 7, 9, 30 | 4.3 M | 0 | 6 gets a bias from the scale of the target and is held between -16 and 15 + 255/256 | |
| stage 10 signs, 11 alpha kill | 7.0 M | none, all three colors; 0, 4 | as it is except for bump maps, which use signed green and blue | |
| stage 22 to 25 bump matrix | 2,100 | once a picture | to this stage with a pixel program, else to the next one. Only saved for stage 0 with a program or stage 3 without | |
| stage 29 border color | 1.9 M | four colors | as it is | |

### Other calls

| Call | Values of the game | What the library does besides | What goes wrong |
| --- | --- | --- | --- |
| `D3DDevice_Clear` | the whole viewport; depth 1.0, stencil 0 | leaves depth and stencil out while there is no depth buffer. A depth is cut off, not rounded | |
| `D3DDevice_SetRenderTarget` | 7 pairs of size and form, nearly all in rows with 32 bits | **the viewport becomes the whole target** or the chosen part of the back buffer | the old one stays |
| `D3DDevice_SetRenderTargetFast` | the same size and form as before | sends the addresses and both tests, which are off without a depth buffer. A pending stall follows for the back buffer | |
| `D3DDevice_SetDepthClipPlanes` | near and far, by w | for a program or transformed vertices, bit 0 keeps the range. Otherwise the library calculates it again | \* it goes with the next viewport |
| `D3DDevice_SetTexture` | 18 formats; flat, cubes, volumes | the kind can change the stage program unless a pixel shader supplies it without asking the library to fit it to the texture | |
| `D3DDevice_BeginPush`, `D3DDevice_EndPush` | the game writes some commands itself: quads with their vertices, and the start of the count of visible pixels | sends all states that wait, then gives room | \* commands for the chip that nobody carries out: these draws are missing |
| visibility test | asked for two pictures later | says "not yet" until the chip has counted | an answer that is there at once; the game takes both |

## What the game did not ask

In the runs that were counted nobody had a headset, no gamepad was pulled out, and zlib was not called. The game called three functions of the online library.
`grep -c 'XOnline.*(' native/xonline/include/online_functions.h` counts the public entries. [NATIVE_ONLINE.md](NATIVE_ONLINE.md) shows runs against made-up servers.

## The libraries in the game

The libraries have also played in the game itself: in a copy of the port they took the place of its own layer, first one at a time. Then the game went through
its menus, ten minutes of its campaign, seven more for two players in split screen and a match in split screen with sound, music and films from here, and through
a match of two copies on one PC with voices and the network as well. Gamepads and files had runs of their own. Then came every level of the campaign and every
map for matches, with sound and music from here. The game never stopped or waited because of a library.

| Library | takes the place of these files of the port | stands on |
| --- | --- | --- |
| `dsound`, sound | all of `port/sound` that has to do with a device, buffers, streams, places, walls, filters and mixing. What opens the sound card stays, and so do the rooms and the radio (reverb.c, distortion.c), as effects | the made-up console: [native/console](../native/console), [chip.c and mixer.c](NATIVE_SOUND.md#the-parts) |
| `wmadec`, music | music.c and music_linux.c there | memory |
| `bink`, films | port/library/movie.c | files, threads, mutexes and events of the PC, and a buffer of the sound library |
| `voice` and `xvoice`, voices | voice_engine.cpp, voice_codec.c and voice_headset.c in `port/online` | the sound library, two functions for headsets, and one effect |
| `xnet`, the network | online_sockets.cpp, online_machines.cpp and online_probes.cpp there | the made-up console, and [cable_driver.cpp](../native/xnet/console/cable_driver.cpp) with a pair of UDP ports as its cable |
| `xpp`, gamepads | the seven functions for gamepads in port/runtime/input.c | the console of [native/gamepads](../native/gamepads/console/usb_console.h) with a [USB chip in C](../native/xpp/chip/usb_chip.h) |
| `xapilib`, files and saved games | files.c, file_search.c, save_folders.c, save_search.c and save_signatures.c there, but for the disc, drive `D:` | the kernel of [native/pc](NATIVE_PC.md) |

The pictures stayed the port's, because there is no chip here that draws. The graphics library ran [beside the port](#graphics-beside-a-port) instead. This is
what one has to write oneself:

1. **One object for each library.** A port has functions with the same names as the libraries, and each made-up console has a kernel with the same names as
   the next. So all objects of a library and its console become one, in which only the names that the game calls can be seen:

   ```
   ld -m elf_i386 -r -d -o all.o *.o                                              # one object of all
   objcopy --redefine-sym=DirectSoundCreate=library_DirectSoundCreate all.o       # for each name that both have
   objcopy -w '--keep-global-symbol=library_*' all.o sound.o                      # the rest is seen by nobody else
   ```

2. **The way in which arguments are passed.** A game that is compiled with `__stdcall` takes them off the stack in the function that was called.
   [port.h](../native/port.h) leaves the word out on Linux, so in a library the caller does that, and also when the library calls a function of the game. The
   port declares the library's functions as plain ones and hands over a plain function of its own for each callback. With the word on one side only, the stack
   is off by the arguments of every call, and the game falls over much later. And a game that is compiled as for the console keeps its stack at a multiple of
   4, where a compiler of today counts on 16: the libraries are built with `--option=-mstackrealign`. The voice engine falls over at once without it.
3. **Objects with methods.** Streams, music, headsets and what the voice engine tells the game are called through a table of methods, with the convention of
   the side that calls. The game gets an object of the port's own with the seven methods of `c_media_object` ([media_objects.h](../include/media_objects.h)),
   each of which calls the one of the library.
4. **A lock and a clock.** One thread at a time is in a library, and its console's clock follows that of the PC: at the beginning of each call of the game,
   and in the thread that feeds the sound card. [in_a_program.cpp](../native/dsound/in_a_program.cpp) has both. The network needs a third place, a thread that
   lets the clock go on every millisecond, because it answers others while the game does something else.
5. **Memory for samples.** With 32 bits the chip can read any memory of the game, so its samples stay where they are. A packet of compressed ones must look
   to the chip like one piece without gaps, see [what a port has to give](NATIVE_SOUND.md#what-a-port-has-to-give): otherwise the sound breaks off in the
   middle, and only long ones do.
6. **The effects.** The game loads an image with the programs of its effects, which only the console's chip can run. The library gets a made-up image with as
   many effects, and `g_mixer_effects` leads to functions of the port: the rooms take mix bin 10 and give their echo to the bins from 15 on, the radio works
   on bin 13. What `XAudioSetEffectData` sets goes to these functions. Bins 23 to 25 are for speech and special sounds, and three buffers of the game play
   them on; without [write_returns](../native/dsound/console/mixer.c) in the mixer they would be silent.
7. **Films.** The game does not call `DirectSoundDoWork` during a film. The library's player does not mind, but one of the port's own that plays through a
   stream of the sound library gets no packet back until it makes that stream with `k_voice_packets_at_once`.
8. **Voices.** The engine and the sound library belong into the same object, because the engine hands its packets to streams and is called from their
   interrupt. The game knows the four modes of the engine only by a table that is empty when it is built from source: `g_inactive_mode`, `g_loopback_mode`,
   `g_chat_mode` and `g_mail_mode` in this order. `input_get_devices` says who has a headset, `headset_open` gives a microphone or a headphone, which hands a
   packet back every 20 ms. The effect writes what is in a headphone's mix bin into a ring of 16,000 samples a second, as loud as `s_effect_state::gain` says.
   The engine sets that to 1/8 as long as the player is silent. That this is meant to be the full volume is a guess; the program of the effect is not here.
9. **The network.** Without a DHCP answer the library can use a saved lease. To have it [choose an address](NATIVE_NETWORK.md#the-address)
   if there is no lease, set `k_parameters_choose_without_dhcp`. The game passes zero for the flags.
10. **Gamepads.** [program.cpp](../native/gamepads/program.cpp) shows the whole of it. In a port the state that it has read from a gamepad of the PC goes to
    `gamepad_press` at each `XInputGetState`, and `gamepad_plug` tells the chip when one comes or goes. The library fetches a report a few milliseconds later,
    so the game gets it with the next picture; a thread that hands the state over more often saves that. On Linux the library reaches its chip through a
    signal for memory that is not there ([registers_on_linux.cpp](../native/console/registers_on_linux.cpp)). A port with a handler of its own for `SIGSEGV`
    or `SIGTRAP` calls that one for each address that is no register.
11. **Files.** The kernel of `native/pc` only lets threads of its own in, and a game reads files from several. So one thread of the console waits for work: a
    thread of the game leaves the function and its arguments, waits, and gets the result and the last error, which the port then sets for it. Drive `Z:` has
    to be connected with `XMountUtilityDrive` before the first call: for the game its executable does that, by a flag in its head. A search for files ends
    with `CloseHandle`, one for saved games with `XFindClose`.

What came of it beside the port's own layer, with the same calls or the same script:

| What | Result |
| --- | --- |
| Sound without a place | Levels matched within 0.1 dB and starts within 0.5 ms. Linear interpolation in the port reduced frequencies above 12 kHz by 2 dB across the game. At pitch −501 the rate is 44,098 samples/s instead of 44,100. |
| Sounds with a place | The port's [ear filters](#the-two-ears) made spatial sounds too loud. The full mix was 2 to 12 dB too loud and clipped 283 samples per second on each side. |
| Every level and map, stereo | With matching ear filters and equalization, levels differed by at most 1.0 dB in each of 41 runs. Only four of 11,424 half-second intervals differed by more than 4 dB. All four were nearly silent. The library's mix reached full scale on 20 samples. |
| Music | samples equal but for one step, once both leave out the same beginning |
| A film | Both showed 556 frames in 18.5 s. Linear interpolation left an audio difference 44 dB below the signal, or 30 dB in passages with the most treble. Pictures differed by at most 3 steps out of 255. |
| Speech in a match | the same loudness, if the 1/8 is the full volume; the word comes 0.3 s later than in the port |
| The network | the second player is there 0.7 s later, and the match is the same |
| Gamepads | the same states and speeds of the motors, but that the library makes 0 of a button or trigger pressed by less than 32 of 255. A gamepad that is put in is there 0.3 s later than in the port, one that is pulled out is gone in the same picture. The game closes it at once, so it never reads the 1167 and the old report |
| Files | the same calls, and the same saved files with the same sizes. Different are the names of the folders and of the file with the name of a save, the time in a profile, the signatures, which need the key of the console, and three errors: no such saved game is 3 and not 2, a search that finds nothing ends with 18 and not 2, and a file that `OPEN_ALWAYS` finds leaves 183 and not 0 |
| A full disk | both send the player to the page of the console where room is made, with the same number of blocks. If there is a profile, but no room for its campaign, the original says so before the level begins: its file is written from far behind its end, and a disk of the console has no holes |

Each of six speakers matched within 0.2 dB in seven runs. Mixing all six into stereo matters for radio speech.
The simulated mixer gives 3.4 times the level of one speaker and the port gives 2.6 times.
The [console's mix is uncertain](NATIVE_SOUND.md#what-is-still-a-guess).

And what no recording of calls had shown, because it depends on what the chip plays:

| | campaign, 10 min | match in split screen, 4 min |
| --- | ---: | ---: |
| places that the game set | 53,751 | 27,651 |
| nearer than half a meter, on the ground | 120 | 92 |
| voices of the chip at once, at most and on average | 133, 47 | 91, 41 |
| changes of a room, of the radio | 18, 539 | 7, 0 |

A console has 256 voices. The oscillators were always set to nothing in these runs, and six times a sound had two filters at once: that is speech by radio,
through the low-pass filter and the equalizer (filter mode 3 of the chip). In some levels and maps an oscillator does work: one moves the pitch, another the
volume. A few sounds there go through the equalizer alone (mode 2).

### Graphics beside a port

Whether a port draws with the states that the console would have cannot be seen from its own tables. So the library ran in a second program, with the [made-up
chip](NATIVE_GRAPHICS.md) that notes what it is told. The port sent it each call of the game through a ring in shared memory, and with each draw a record of what
its own renderer took for it. The second program gave the call to the library, let the chip read the commands, and compared: the states for blending, depth,
stencil, fog, offsets, scissors and colors, the target, the four textures with format, size, levels and filters, the program for the vertices with all constants
that it reads and all of its inputs, the program for the pixels, and the sum of the indices. For this one has to know:

- at `FLIP_STALL` the chip waits for a retrace (`gpu_retrace`) if the picture to draw into is still on the screen.
- a program can reach its constants through an address. Such a program counts as one that may read all of them;
- the library clears buffers and sets states of its own when the device is made. These come before the first call of the game;
- what the game writes into the push buffer itself has to go over the ring as well, word by word.

| | menus, 65 s | campaign, 10 min | match for two in split screen, 110 s | for three, 100 s | every level and every map, 100 min |
| --- | ---: | ---: | ---: | ---: | ---: |
| pictures | 907 | 10,757 | 3,526 | 2,082 | 123,442 |
| draws | 421,510 | 5,256,599 | 1,393,763 | 968,096 | 42,586,552 |

Each draw of the one side had its partner on the other, and all that was compared was equal but for this:

| State | Console | Port | Draws |
| --- | --- | --- | --- |
| offset of the map of shadows | 0, because a later bias of 0 has turned it off | 550 with a slope of 2, on purpose: without it the shadows have stripes | one in a picture with such a map, 92 in the campaign |
| the most reads for a texture at a flat angle (state 8 with 4) | 3 in the two bits of the chip. By public descriptions of its sisters that stands for 8 reads; the library's own number for it is 4 | 4 | 2,274,210 of the 14,621,263 textures in the campaign: the ground and the walls |
| the last step of a program for pixels that has none | the library gives the chip its own, which mixes the fog in | zeros | only the squares with which the visible pixels are counted, which write nothing |
| samples chosen by alpha (state 158) | 110, in four levels and one map | not looked at | 15,137, and nothing comes of it, because the switch for several samples is off |
| constants -36 to -34 of the programs for vertices | set by the library at the start, from a table of the executable | 0 | no program names them |

Some things came up in a few levels and maps only, and were equal, too: weather, drawn as points, as lines 3 pixels wide, and as strips of quads; water, where
the waves in the texture of stage 0 move the coordinates of the three others, with a stencil that is written where its test fails; and blending by the alpha
that the target has already (states 62 and 63 with 305 and 304). A port that was only tried in one level may lack all three.

One thing cannot be compared here. For the marks on the ground the program for the vertices reads its input 2, for which there is no stream any more. What a real
chip keeps of the last stream the made-up one does not know, and the port keeps something else than the library has set. It does not matter: one instruction reads
that input, for the coordinates of texture 1, and only stage 0 has a texture then.

**Waits.** The game can run at most two frames ahead. At each swap the library waits for the fence two swaps back, if one exists.
In 110 seconds of a match the game asked 268,000 times whether a texture or some vertices are still in use, and 113,000 of these had been drawn with in this picture or the last
one. A port that finishes its work first and always says no changes nothing for the game, because its caches keep what is less than two pictures old anyway. The
game asks for the visible pixels two pictures after the count at the earliest, so the console has them by then, too.
