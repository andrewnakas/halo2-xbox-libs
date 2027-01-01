// A made-up sound chip for src/dsound: its registers and its memory are plain arrays, and it logs writes in order until the log fills, then counts them. Begin with the
// functions at the end. The library writes and reads through chip_write and chip_read; whoever has the clock says with chip_go_to what time it
// is, and asks chip_interrupts afterward whether the chip wants to be heard.
//
// The chip carries out at once what is written to it: it has no queue that could be full. What it does by itself happens once in each frame of 32
// samples: voices go on, come to their end, and are reported. Only with `mixes` it also makes sound of them (mixer.c).
//
// The numbers of the registers are those of include/dsound_registers.h. What the real chip makes of them follows from its comments, from what somebody has
// measured on a console, and from guesses: docs/NATIVE_SOUND.md has a table of each.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef k_chip_memory_size                    // a console with more chips says how large these two are (title in native/build.py)
#define k_chip_memory_size 0x1000000          // bytes: the memory of the console, which chip and library share
#define k_chip_pool        0x400000           // in it: from here on lies the kernel's pool (native/console/memory.cpp),
#endif
#define k_chip_window_size 0x80000            // the registers and the memories of the two signal processors, from APU_BASE on
#define k_chip_codec_size  0x1000             // the registers of the codec, from k_codec_base on
#define k_chip_log_size    0x20000            // writes that the log holds; what comes after them is only counted
#define k_chip_voices      256
#define k_chip_frame       32                 // samples of each channel in a frame
#define k_chip_lists       3
#define k_chip_sound       64                 // frames of sound that are kept, as many as in the library's own ring for plain samples

// The physical address of a place in the memory, and the other way round. What lies side by side in the pool is not always side by side for the
// chip, as on the console: pieces of 16 KB have changed places in pairs.
#define CHIP_PHYSICAL(place) ((place) < k_chip_pool || (place) >= k_chip_memory_size ? (place) : (place) ^ 0x4000)

// With 32 bits the chip also reads the memory of the program around the console, such as the samples of a game that is a program of the PC: a physical address
// says how far a place lies behind the beginning of `memory`, and any place of such a program has one. There nothing has changed places: the library cannot play
// compressed samples if one block of them lies in two places (c_hardware_stream::add_to_part), so a game keeps its samples in memory without such gaps.

// When frame `n` is due, in units of 100 ns: a frame lasts 20000 / 3 of them.
#define CHIP_FRAME_TIME(n) ((uint64_t)(n) * 6666u + ((n) * 2u + 2) / 3)

#define k_envelope_full 0x10000               // the largest level of an envelope

// The program of the effects, on the first signal processor: places in its memory. An image of effects lies there as it is: a head
// (s_effect_program in src/dsound/effects.cpp), the code of the effects, their states, and a table of both.
#define k_program_to          0x800
#define k_program_code_count  0x804
#define k_program_from        0x808
#define k_program_data_count  0x80c
#define k_program_command     0x810
#define k_program_code        0x818
#define k_effects_states      (APU_EFFECTS_DATA + 0x200)         // in the window: the states; what lies before them is the program's own

// The program of the encoder, on the second one, and the dword in it that c_processor::run_events looks at. The code of that one lies at this address in xemu,
// too, a public emulator of the console, where it is called NV_PAPU_EPPMEM.
#define APU_ENCODER_CODE      0x5a000
#define k_encoder_guard       (APU_ENCODER_CODE + 0x18)

enum e_envelope_phase { _envelope_delay, _envelope_attack, _envelope_hold, _envelope_decay, _envelope_sustain, _envelope_release, _envelope_ended };

// What the chip knows of a voice besides the registers in memory (s_voice_registers): how far it is.
typedef struct s_chip_voice
{
	uint32_t runs;                // it was started and has not ended
	uint32_t paused;
	uint32_t stops;               // the library has stopped it: it ends with the next frame
	uint32_t envelope_mode;       // of the envelope for the volume, the second one: 0 = it has none
	uint32_t fraction;            // of the position, in 1/65536 of a sample
	uint32_t step;                // by how much the position has grown with the last sample, see chip_step; 0 = it has not played yet
	uint32_t moved;               // samples by which it has moved on since the mixer has heard it
	uint32_t part, piece;         // of a stream: the part that plays, and the piece in it
	uint32_t part_waits[2];       // the library has filled the part, and it was not played yet
	uint32_t phase, phase_frames; // of the envelope, and for how many frames it has been there
	uint32_t level, level_before; // of the envelope: now, and when the phase began
	uint32_t waits[2], turns[2];  // of the two oscillators: frames until each begins, and how far it is, in 1/65536 of a turn
} s_chip_voice;

typedef struct s_chip
{
	uint8_t memory[k_chip_memory_size];
	uint32_t window[k_chip_window_size / 4];
	uint8_t codec[k_chip_codec_size];
	uint32_t log[k_chip_log_size][3];         // of each write into a register: the address, the size in bytes, and the value
	uint32_t log_count;                       // of all writes, also those that found no room; who has read the log sets it to 0
	uint64_t time;                            // since chip_reset, in units of 100 ns
	uint32_t frames;                          // those that the chip has done since then; CHIP_FRAME_TIME is right for two weeks
	uint32_t mixes;                           // makes sound, see mixer.h
	uint32_t codec_is_dead;                   // for a test: the codec never gets ready
	uint32_t ignores_stops;                   // for a test: a voice goes on that is stopped, or whose release has ended
	uint32_t ended[k_chip_voices];            // voices whose end is still to be reported, the oldest first
	uint32_t ended_count;
	uint32_t blocks_left[2];                  // bytes that the codec still plays of the block at which each of its channels is
	s_chip_voice voices[k_chip_voices];
	uint32_t head_filters[2 * k_chip_voices][16];
	int16_t sound[k_chip_sound][k_chip_frame][2];         // with `mixes`: left and right at 48,000 samples a second; frame n lies at n % k_chip_sound
} s_chip;

#if !defined(k_chip_has_a_place) || __SIZEOF_POINTER__ == 4
extern s_chip g_chip;
#else                                          // so far from the program that no variable can lie there: the console has to put memory at this address
#define g_chip (*(s_chip *)k_chip_has_a_place)
#endif

void chip_reset(void);                                                // as after the console was switched on
uint32_t chip_read(uint32_t address, uint32_t size);                  // size: 1, 2 or 4 bytes
void chip_write(uint32_t address, uint32_t value, uint32_t size);
void chip_go_to(uint64_t time);                                       // does the frames that are due until then
void chip_wait(void);                                                 // goes on to the next frame: for a loop that waits for the chip
uint32_t chip_interrupts(void);                                       // a bit for each line on which it interrupts, see k_processor_interrupt

uint32_t chip_sum(uint32_t physical, uint32_t size);                  // a checksum of a piece of the memory, for a test

// For chip.c and mixer.c. Returns the memory at a physical address. It is inline because it is asked for each sample.
static inline uint8_t *chip_at(uint32_t physical)
{
#if __SIZEOF_POINTER__ == 4
	return (uint8_t *)((uint32_t)g_chip.memory + CHIP_PHYSICAL(physical));
#else
	return &g_chip.memory[CHIP_PHYSICAL(physical) & (k_chip_memory_size - 1)];
#endif
}

#define k_oscillator_full 0x4000              // the highest place of an oscillator, and with a minus the lowest one

// The mixer reads the oscillators and voice registers through these two functions.
int32_t chip_oscillator(uint32_t voice, uint32_t which);              // where the first (0) or the second oscillator of a voice is in this frame
uint32_t *chip_voice_registers(uint32_t voice);                       // where the registers of a voice lie in the memory, see k_voice_ below

// The chip uses this step for playback and envelope release. At pitch zero it advances one source sample (65536 units) per output sample.
uint32_t chip_step(int32_t pitch);

// A place in the samples of a voice: `position` counts them from the start of a buffer, or from that of a piece of a stream.
typedef struct s_chip_place
{
	uint32_t position;
	uint32_t part, piece;                     // of a stream, as in s_chip_voice
} s_chip_place;

// Returns whether the voice has a sample at a place now. A place behind the end of a loop or of a piece is moved to where the voice goes on.
int chip_find_sample(uint32_t voice, s_chip_place *place);
uint32_t chip_piece(uint32_t voice, const s_chip_place *place);       // where the registers of the piece at a place lie in the memory, or 0 for a buffer

// The places of a voice's registers in its 0x80 bytes of memory, in dwords. The library reads the five that are marked with * from there itself,
// so they lie as in s_voice_registers. The places of all others are made up.
enum
{
	k_voice_mixbins, k_voice_format, /* * */
	k_voice_envelope_2_attack, k_voice_envelope_2_decay, k_voice_envelope_attack, k_voice_envelope_decay, k_voice_modes, k_voice_head_filter,
	k_voice_part_0, k_voice_part_1,
	k_voice_volumes, /* * three of them */
	k_voice_lfo_delay = 13, k_voice_lfo_delta, k_voice_lfo_amount, k_voice_filter_0, k_voice_filter_1, k_voice_samples, k_voice_loop_start,
	k_voice_last_sample,
	k_voice_state, /* * */
	k_voice_position, /* * */
	k_voice_next_and_pitch = 31 /* * */
};

#ifdef __cplusplus
}
#endif
