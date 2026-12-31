// A made-up graphics chip: registers as a plain array, and the memory of the console, which it shares. It reads the push buffer as the chip of the console
// does, tells whoever listens what it is told, answers what the library waits for, and draws nothing.
//
// What it does with the commands: it follows jumps, looks up the objects that the driver has made for it in its instance memory, writes the number of a
// fence and the result of a visibility test to memory, stops for a software command until the driver has dealt with it, and waits at FLIP_STALL until a
// picture has left the display. Everything else is only told. It knows nothing of the library's records; what it finds it has from registers and from the
// instance memory.
//
// The chip works at its own pace: with a pace of 0 it has read everything as soon as it hears of it, else it reads so many dwords then, and as many more each
// time that the library looks how far it is. So the library waits in the same places, and just as long, on every computer.
//
// The same machine code serves the tests of the graphics library, which load it into Python (native/d3d8/tests/chip.py), and the made-up title, which has it
// in its own program (native/title). The names and numbers of registers and commands are those of the public documents that include/d3d8_miniport.h and
// include/d3d8_lib.h name.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// What the chip tells, each with up to three numbers.
enum e_gpu_news
{
	k_gpu_register,              // the library has written a register: its place, the value, its size in bytes
	k_gpu_command,               // the head of a command: the kind of the object that it is for, the method, and twice the number of values that follow,
	                             // plus 1 if all go to that one method
	k_gpu_value,                 // one value of the last command
	k_gpu_jump,                  // the chip reads on at another place
	k_gpu_retrace,               // the display goes back to the top
};

#define k_gpu_register_space 0x810000          // bytes: where registers can lie, from 0xfd000000 on
#define k_gpu_subchannels 8

typedef struct s_gpu
{
	// Whoever makes a chip fills these in, and calls gpu_start.
	uint8_t *memory;             // the 64 MB of the console
	uint8_t *instance;           // the instance memory of the chip, 1 MB
	void (*tell)(uint32_t news, uint32_t a, uint32_t b, uint32_t c);
	void (*interrupt)(void);     // interrupts the processor
	void (*wait)(void);          // the library waits, and the chip has nothing to do before the display goes on: lets time pass, in which gpu_retrace is
	                             // called when that is due. With 0 the chip has a clock of its own, and at every second look a retrace comes
	uint32_t pace;
	uint32_t reports_errors;     // what the chip cannot carry out it reports to the driver, as the real one does; without this it counts as `trouble`

	// These are for whoever wants to know.
	uint32_t retraces;
	uint32_t flips;              // pictures that have left the display for another one
	uint64_t time;               // nanoseconds
	const char *trouble;         // the library has done something that the chip cannot make sense of: what, else 0. From then on it does nothing

	// The rest is the chip's own.
	uint32_t get, put;           // physical addresses in the push buffer
	uint32_t left, method, subchannel, repeated;                   // of the present command: how many values are to come, and where they go
	uint32_t objects[k_gpu_subchannels];                           // the kind of the object that is bound to each
	uint32_t fence_memory, report_memory, fence_place;             // the objects for the memory of fences and of reports, and the place in the first one
	uint32_t read_picture, write_picture, pictures;
	uint32_t stalled;            // at FLIP_STALL
	uint32_t stopped;            // for a software command or because of an error, until the driver has dealt with it
	uint32_t running, looks, vertices;
	uint8_t display[256];        // registers of the display that lie behind an index, one byte each
	uint32_t registers[k_gpu_register_space / 4];
} s_gpu;

// Sets the chip up as it is after the power was switched on.
void gpu_start(s_gpu *gpu);

// The library reads or writes `size` bytes at a place, which counts from 0xfd000000.
uint32_t gpu_read(s_gpu *gpu, uint32_t place, uint32_t size);
void gpu_write(s_gpu *gpu, uint32_t place, uint32_t size, uint32_t value);

void gpu_pass_time(s_gpu *gpu);                // somebody waits: the chip goes on
void gpu_finish(s_gpu *gpu);                   // does everything that can be done without a retrace
void gpu_retrace(s_gpu *gpu);                  // the display goes back to the top
void gpu_go_on(s_gpu *gpu, uint32_t nanoseconds);                  // so much time has passed on the clock of the chip
uint32_t gpu_interrupts(s_gpu *gpu);           // whether it wants to be heard by the processor
void gpu_raise(s_gpu *gpu, uint32_t place, uint32_t bits);         // something has happened in a unit of the chip: sets bits in its register for interrupts
uint32_t gpu_kind_of(s_gpu *gpu, uint32_t handle);                 // of an object in the instance memory
uint32_t gpu_size(void);                       // bytes of an s_gpu

#ifdef __cplusplus
}
#endif
