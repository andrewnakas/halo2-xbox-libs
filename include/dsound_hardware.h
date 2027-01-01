// The sound hardware, and how it plays buffers and streams. Begin with c_processor: voices, interrupts and timers. The class
// under it, c_hardware, has the shared memory, the two signal processors and the output. Then c_hardware_voice, and
// c_hardware_buffer and c_hardware_stream, which are made from it. Included by dsound_lib.h.
#pragma once
#include "layout_checks.h"

// These two wait until the queue of the front end has room: the first for this many bytes, the second for this many writes of
// four bytes.
#define APU_WAIT(bytes) while ((APU(QUEUE_ROOM) & ~3) < (bytes)) {}
inline void wait_for_room(dword count) { while (APU(QUEUE_ROOM) >> 2 < count) {} }

struct s_shared_memory                         // a block of memory that the processor shares
{
	void *address;                // address for the CPU
	dword physical;               // physical address for the audio processor
	dword size;                   // bytes before rounding up to pages
	dword owned;                  // in g_shared_memory, 1 means the hardware frees the block and 0 leaves it to the shared heap
};
CHECK_SIZE(s_shared_memory, 0x10);

enum                                           // the numbers of the 16 blocks
{
	_shared_scratch,               // the first memory of the effects outside of their processor
	_shared_rings,                 // the output rings, which the encoder writes and the codec plays
	_shared_mark,                  // one dword, see c_processor::wait_for_marks
	_shared_voices,                // the registers of the 256 voices
	_shared_notifications,
	_shared_pages,                 // page table of the voices
	_shared_pieces,                // the pieces of the streams: 16 for each of the two parts of each voice
	_shared_7,                     // 7 and 8: as large as 128 pairs of head filters, but nothing shows what they are for
	_shared_8,
	_shared_scratch_pages,         // page tables of the first two blocks
	_shared_ring_pages,
	_shared_returns,               // what the effects return: 32 samples for each mix bin from _mixbin_returns on
	_shared_effects,               // the memory of the two signal processors, each with its page table
	_shared_effects_pages,
	_shared_encoder,
	_shared_encoder_pages,
	k_shared_count
};
extern s_shared_memory g_shared_memory[k_shared_count];

// sizes in bytes, if nothing else is said
#define SCRATCH_SIZE          0x2000            // _shared_scratch
#define k_effects_memory_size   0xc000          // _shared_effects
#define k_max_scratch_pages     0x200           // pages of c_signal_processor::scratch that the effects of the title can have
#define k_encoder_input_pages   3               // the last pages of _shared_encoder: the effects write there what the encoder reads

enum { _ring_samples, _ring_encoded, k_ring_count };   // the output rings: plain samples, and the encoded stream
#define k_sample_ring_size      0x2000          // their sizes, as in g_ring_sizes,
#define k_encoded_ring_size     0x4000
#define k_sample_ring_first     0x600           // and where in them the processor begins
#define k_encoded_ring_first    0x1800
extern dword g_ring_sizes[k_ring_count];

#define k_signal_processors_start_time 10000    // microseconds that they get before anything else goes on

struct s_page_entry { dword address; dword control; };   // physical page address and control word, always 0 for the latter
CHECK_SIZE(s_page_entry, 0x8);

// The memory of one of the two signal processors, which it sees through a page table.
class c_signal_processor                       // 0x28 bytes
{
public:
	dword end;                    // 0x0, number of entries in the page table
	dword reserved;               // 0x4, how many of them, at the end of the table, are kept free for map_blocks and allocate_scratch.
	                              // Those that allocate_scratch has filled still count
	long kind;                    // 0x8, _signal_processor_encoder or _signal_processor_effects
	s_shared_memory *page_table;  // 0xc
	s_shared_memory *memory;      // 0x10: block mapped at the start of the page table
	s_shared_memory scratch;      // 0x14, more memory for the effects of the title
	dword unknown_24;             // nothing uses it

	c_signal_processor(long kind);
	dword first_reserved() const { return end - reserved; }   // number of an entry in the page table
	OBJECT_MEMORY
	void free_scratch();
	void map_memory(dword reserved);
	void map_blocks(const struct s_block *blocks, dword count, dword *offset);
	void write(dword offset, const void *data, dword size);
	HRESULT allocate_scratch(dword size);
};
CHECK_SIZE(c_signal_processor, 0x28);

// @symbol ??0c_signal_processor@@QAE@J@Z 0x383c2c

// Frees a signal processor and its scratch memory.
__forceinline void destroy(c_signal_processor *processor)
{
	processor->free_scratch();
	sound_free(processor);
}

enum { _signal_processor_encoder, _signal_processor_effects };   // c_signal_processor::kind

struct s_block : s_shared_memory {};           // a page for c_signal_processor::map_blocks
CHECK_SIZE(s_block, 0x10);
void __stdcall encoder_get_part(dword index, const dword **data, dword *count);
dword __stdcall encoder_image_size();
dword __stdcall physical_run(void *address, dword size, dword *offset, dword *contiguous);
dword __stdcall physical_next_page(void **address, dword *size, dword *used);
HRESULT __stdcall shared_memory_allocate(s_shared_memory *memory, dword alignment, dword protection);
long __stdcall codec_wait();
long __stdcall codec_reset();
long __stdcall codec_write(dword number, word value);

#define k_cipher_key_size    8                  // bytes of the key of all effects images,
#define k_cipher_vector_size 8                  // and of a start vector

void __stdcall key_stream_next(qword seed, void *out, dword size);
void __stdcall make_image_key(void *key);
long __stdcall decrypt_image_part(void *vector, byte *in, dword size, byte *out, long vector_in_data);

// ---- the output: the bus master of the codec plays lists of blocks

struct s_sample_block             // as the bus master of an AC'97 codec reads it
{
	dword address;                // physical
	dword count : 16;             // 16-bit words across all channels, including encoded data
	dword reserved : 14;
	dword underrun_policy : 1;    // what is played when no block follows. This driver writes 1
	dword interrupts : 1;         // raises an interrupt when it has been played
};
CHECK_SIZE(s_sample_block, 0x8);

enum { k_blocks_per_channel = 32 };

// c_output_channel::flags
#define k_channel_queue         1               // a block is played once; without it all blocks form a ring that repeats. Nothing here sets this,
#define k_channel_filled_up     2               // or this: the last block is only there to fill up, and the next one replaces it

#define k_start_where_it_is     0xffffffff      // for c_output_channel::start

enum { _output_analog, _output_digital, k_output_channel_count };   // the two channels
#define k_output_channel_mask   3               // a bit for each of them

// the status bits of a digital output (IEC 60958), least significant first
#define k_digital_48000         0x2000000       // 48,000 samples a second
#define k_digital_no_samples    0x2             // the data is not plain samples but an encoded stream

class c_output_channel                         // 0x30 bytes
{
public:
	dword index;                  // 0x0: _output_analog or _output_digital
	dword position;               // 0x4: completed 16-bit words including any skipped prefix. clear(0) keeps the count
	class c_output *output;       // 0x8
	dword flags;                  // 0xc: k_channel_queue and k_channel_filled_up
	void (__stdcall *callback)(dword);   // 0x10: called after each block, 0 = none
	dword callback_value;         // 0x14: is handed to it
	s_sample_block *blocks;       // 0x18: list of up to k_blocks_per_channel descriptors
	dword blocks_physical;        // 0x1c: physical address written to k_channel_blocks
	void *buffer;                 // 0x20: allocated with k_channel_queue and freed on close. The contents are unused
	byte count;                   // 0x24, blocks in the list, with the one that is played
	byte first;                   // 0x25, the one that is played
	dword digital_format;         // 0x28: k_digital_ bits for the digital output
	dword field_2c;               // 0x2c: set to 0 with a new position; nothing reads it

	OBJECT_MEMORY
	c_output_channel(dword in_index, class c_output *in_output) : index(in_index), digital_format(k_digital_48000) { output = in_output; }

	void stop();
	void set_blocks(byte first, byte count, long set_first, long set_last);
	void set_digital_format(dword value);
	void seek(dword bytes);
	void add_block(dword address, dword size);
	void reset();
	void clear(long forget_position);
	void start(dword bytes);
	HRESULT open(dword flags, void (__stdcall *callback)(dword), dword callback_value);
	void close();
	void next_block();
};
CHECK_SIZE(c_output_channel, 0x30);

#define k_output_at_once        1               // the interrupt itself goes on to the next block, not a deferred procedure
#define k_output_ours           0x80000000      // c_output::handle_interrupt: the interrupt was the codec's

// The codec with its two channels, and the interrupt that tells when a block was played.
// @symbol ??0c_output@@QAE@XZ 0x384c17
// @symbol ??1c_output@@QAE@XZ 0x385372
class c_output                                 // 0x3c bytes
{
public:
	c_output_channel *channels[k_output_channel_count];   // 0x0
	dword flags;                  // 0x8: k_output_at_once
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0xc
	KDPC dpc;                     // 0x1c
	// 0x38: numbers of played blocks: those that the interrupt has seen, and those that wait for the deferred procedure
	struct { byte seen, pending; } interrupts[k_output_channel_count];

	c_output();
	~c_output();
	void take_interrupts();
	HRESULT power_up();
	HRESULT open_channel(dword index, c_output_channel **out);
	dword handle_interrupt();
	void finish_interrupts();
	void close_channel(dword index);
	void close();
	HRESULT open(dword flags);
};
CHECK_SIZE(c_output, 0x3c);

// The program of the second signal processor. It hands the finished mix to the analog output and, for a digital receiver, makes an
// encoded stream of it.
// @symbol ??0c_encoder@@QAE@XZ 0x385502
class c_encoder                                // 0xc bytes
{
public:
	c_signal_processor *processor;   // 0x0
	class c_effects *effects;     // 0x4
	dword *settings;              // 0x8, in the memory of the running program

	OBJECT_MEMORY
	c_encoder();
	dword *get_settings();
	void share_input(dword offset);
	void set_analog_output(dword ring, dword size);
	void set_digital_output(dword ring, dword size);
	void close();
	void open(class c_effects *effects);
};
CHECK_SIZE(c_encoder, 0xc);

enum e_front_end { _front_end_stop, _front_end_go, _front_end_switch_on, _front_end_switch_off };       // set_front_end
enum e_run { _run_stop, _run_normal, _run_second_bit_only, _run_both_bits, _run_set_low_bits, _run_clear_low_bits };      // set_run_mode

// What the voices need to be heard: the shared memory, the registers, the two signal processors and the output.
// @symbol ??_7c_hardware@@6B@ 0x4172c4
// @symbol ??_Gc_hardware@@UAEPAXI@Z 0x384b13
// @symbol ??0c_hardware@@QAE@PAVc_device_settings@@@Z 0x384721
// @symbol ??1c_hardware@@UAE@XZ 0x384744
class c_hardware                               // 0x50 bytes
{
public:
	c_device_settings *settings;  // 0x4
	class c_shared_heap *heap;    // 0x8
	class c_effects *effects;     // 0xc
	c_encoder *encoder;           // 0x10
	c_output output;              // 0x14

	c_hardware(c_device_settings *settings);
	virtual ~c_hardware();
	void operator delete(void *block) { sound_free(block); }
	HRESULT init_voices();
	HRESULT init_effects();
	HRESULT init_encoder();
	HRESULT init_output();
	void enable_interrupts(long on);
	void hold_marks(long on);
	void set_front_end(dword mode);
	void set_run_mode(dword mode);
	void init_ring_registers();
	HRESULT start_signal_processors();
	HRESULT init_registers();
	HRESULT allocate_shared_memory();
	long set_idle(long idle);
	void shut_down();
	HRESULT open();
};
CHECK_SIZE(c_hardware, 0x50);

struct s_pages                    // a range of entries in the page table of the voices
{
	s_list entry;                 // 0x0
	word first;                   // 0x8: index in the voice page table
	word count;                   // 0xa: consecutive pages, one entry each
	dword references;             // 0xc: 0 = free
	byte *base;                   // 0x10: page-aligned address for the CPU while in use
};
CHECK_SIZE(s_pages, 0x14);

#define k_frame_samples 32                      // samples of each channel in a frame
#define k_voice_count 256                       // voices of the processor
#define k_max_processor_voices 3                // that a buffer or a stream can have: one for each two of its channels
#define k_voice_3d_count 64                     // the first ones can be placed in space
#define k_notifications_per_voice 4             // see s_notification
#define k_first_voice_notification 2            // the ones before it belong to no voice
#define k_parts_per_voice 2                     // see c_hardware_stream
#define OTHER_PART(part) ((part) - 1 & 1)       // the number of the other one of the two
#define k_pieces_per_part 16
#define k_head_filters_per_voice 2              // places for them, see c_hardware_voice::update_head_filter
struct s_piece { dword address; dword format; };        // physical byte address and APU_PIECE_FORMAT, with samples per channel in the low half
CHECK_SIZE(s_piece, 0x8);

#define k_voice_page_count 0x7ff                // entries that the pool gives away
#define k_returns_page k_voice_page_count         // the one after them shows what the effects return

void __stdcall pages_show(dword first, byte *base, dword count);
void __stdcall pages_unlock(byte *base, dword count);

// The processor's voices read their samples through a page table. The pool knows which entries are free and what the others show.
// @symbol ??_7c_page_pool@@6B@ 0x417240
// @symbol ??_Gc_page_pool@@UAEPAXI@Z 0x3806a3
// @symbol ??0c_page_pool@@QAE@XZ 0x38025a
// @symbol ??1c_page_pool@@UAE@XZ 0x38027a
class c_page_pool                              // 0x20 bytes
{
public:
	s_list ranges;                // 0x4: all ranges, in the order of the table
	s_list unused;                // 0xc: records that stand for no range
	s_pages *entries;             // 0x14: one range record per page plus a spare
	s_pages *largest;             // 0x18, of the free ranges
	dword *free_count;            // 0x1c: counts free pages across all ranges for get_caps

	c_page_pool();
	virtual ~c_page_pool();
	OBJECT_MEMORY
	s_pages *add_range(s_pages *range, word first, word count, s_list *list);
	HRESULT open(word count);
	s_pages *take_range(byte *base, word count);
	s_pages *join(s_pages *range, s_pages *next);
	s_pages *map(void *data, dword size);
	void free_range(s_pages *range);
	void unmap(s_pages *range);
};
CHECK_SIZE(c_page_pool, 0x20);

struct s_heap_block                            // 0x10 bytes before the memory
{
	s_list entry;                 // 0x0
	dword size;                   // 0x8: bytes including this header
	dword mark;                   // 0xc: k_heap_block, 0 = free
};
CHECK_SIZE(s_heap_block, 0x10);

struct s_heap_region                           // 0xc bytes at the head of each rest
{
	s_list entry;                 // 0x0
	void *memory;                 // 0x8: the head of the whole piece
};
CHECK_SIZE(s_heap_region, 0xc);

// The memory that the processor shares comes in whole pages. The heap gives away what is left at the end of the last ones. Each
// block that is given away holds a reference to the heap.
// @symbol ??_7c_shared_heap@@6B@ 0x417244
// @symbol ??_Gc_shared_heap@@UAEPAXI@Z 0x3807a9
// @symbol ??0c_shared_heap@@QAE@XZ 0x38049d
// @symbol ??1c_shared_heap@@UAE@XZ 0x3804c2
class c_shared_heap : public c_object          // 0x1c bytes
{
public:
	s_list regions;               // 0x8
	s_list blocks;                // 0x10: free and allocated blocks in the regions
	s_heap_block *largest;        // 0x18, of the free blocks

	OBJECT_MEMORY
	c_shared_heap();
	virtual ~c_shared_heap();
	s_heap_block *add_block(void *memory, dword size, s_list *list);
	long add_region(void *memory, dword size, dword used);
	void *allocate(dword size);
	s_heap_block *join(s_heap_block *block, s_heap_block *next);
	void free(void *memory);
};
CHECK_SIZE(c_shared_heap, 0x1c);
extern c_shared_heap *g_shared_heap;

struct s_voice_registers                       // 0x80 bytes, a voice as the processor keeps it
{
	volatile dword mixbins;       // 0x0: these two as the registers APU_VOICE_MIXBINS and APU_VOICE_FORMAT
	volatile dword format;        // 0x4
	dword unknown_08[8];          // other registers of the voice
	volatile dword volumes[3];    // 0x28: eight 12-bit attenuations in units of 1/64 dB, packed by compute_volumes
	dword unknown_34[8];          // other registers
	volatile dword state;         // 0x54: k_voice_state_new
	volatile dword position;      // 0x58: samples per channel in the low 24 bits (k_voice_position_bits)
	dword unknown_5c[8];          // other registers
	volatile dword next_and_pitch;   // 0x7c: next voice in the low half, signed pitch in the high half, 4096 per octave
};
CHECK_SIZE(s_voice_registers, 0x80);

#define k_voice_state_new       0x100000        // the processor has not played the voice yet
#define k_voice_position_bits   0xffffff

// c_hardware_voice::format_bits and APU_VOICE_FORMAT
#define k_format_last_mixbins   0x3ff           // the seventh and the eighth mix bin
#define k_format_plays_memory   0xe000          // set unless the voice reads a mix bin
#define k_format_mixes          0x43f0000       // reads the mix bin into which other voices play
#define k_format_follows        0x400000        // the voice goes with the one before it: the third and later channels of a sound
#define k_format_stays          0x800000        // the voice stays in the list when it has no more samples
#define k_format_stream         0x1000000       // plays the parts of a stream
#define k_format_loops          0x2000000
#define k_mode_stream           0x800000        // in mode_bits

enum { k_samples_8 = 0, k_samples_16 = 5, k_samples_packed = 10, k_samples_24 = 14, k_samples_32 = 15 };   // c_hardware_voice::sample_size
enum e_piece { _piece_8, _piece_16, _piece_packed, _piece_32 };           // the samples of a stream's piece: numbers of its own, and none for 24 bits

// the registers of the 256 voices, by number
#define PROCESSOR_VOICES ((s_voice_registers *)g_shared_memory[_shared_voices].address)

struct s_voice_timer;
class c_hardware_voice;

// Takes the bits out: puts in 0 and returns what was there. cmpxchg writes the 0 only if the word is still what was read; if an interrupt
// has changed it in between, it is tried again.
inline dword take_bits(volatile dword *bits)
{
	__asm
	{
		mov edx, 0
		mov ecx, bits
		mov eax, [ecx]
	again:
		cmpxchg [ecx], edx
		jne again
	}
}

// The processor's three lists of voices. _list_mixing has the buffers that read a mix bin, each after the voices that play into it.
enum e_list { _list_plain, _list_3d, _list_mixing, k_voice_list_count, _list_none = 0xff };
#define k_processor_title_effects 1             // c_processor::flags: the title has loaded effects; nothing here reads this
#define k_group_extra_writes 3                  // of start_group, besides one for each processor voice
#define k_group_limit (k_queue_size / 4 - k_group_extra_writes)      // processor voices that can start together: all writes fit into the queue

// The audio processor: its voices, which are given to buffers and streams, its interrupt, and the timers.
// @symbol ??_7c_processor@@6Bc_object@@@ 0x417200
// @symbol ??_7c_processor@@6Bc_hardware@@@ 0x4171fc
// @symbol ??_Gc_processor@@UAEPAXI@Z 0x37f0b8
// @symbol ??_Ec_processor@@UAEPAXI@Z 0x37f0b8
// @symbol ??_Ec_processor@@W7AEPAXI@Z 0x3321cd
// @symbol ??1c_processor@@UAE@XZ 0x37ef65
// @symbol ??0c_processor@@QAE@PAVc_device_settings@@@Z 0x37e63c
class c_processor : public c_object, public c_hardware   // 0x540 bytes
{
public:
	dword *free_voice_count;      // 0x58, how many are free of the last 192, which cannot be placed in space,
	dword *free_3d_voice_count;   // 0x5c, and how many of the first 64, which can
	c_page_pool pages;            // 0x60
	dword flags;                  // 0x80: k_processor_title_effects
	volatile dword busy;          // 0x84: how many steps are under way that change the lists below or follow them; voice_ended ignores the
	                              // end of a voice meanwhile
	c_hardware_voice *voices[k_voice_count];   // 0x88: to whom each processor voice belongs, 0 = it is free
	s_list active[k_voice_list_count];   // 0x488, voices that run: a list for each kind in e_list
	s_list ended;                 // 0x4a0, voices that came to their end
	s_list timers;                // 0x4a8, in the order of their time
	s_list events;                // 0x4b0, timers without a time
	dword interrupts;             // 0x4b8: k_interrupt_ bits accumulated for the deferred procedure
	dword unknown_4bc;            // nothing uses it
	dword taken_interrupts;       // 0x4c0: bits taken from interrupts. k_interrupt_voices calls for a poll
	dword unknown_4c4;            // nothing uses it
	KDPC dpc;                     // 0x4c8
	KTIMER timer;                 // 0x4e8
	KDPC timer_dpc;               // 0x510
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x52c
	dword group_count;            // 0x53c: processor voices that will start together, as counted by join_group

	c_processor(c_device_settings *settings);
	virtual ~c_processor();
	using c_object::operator delete;         // both base classes have one
	HRESULT load_effects_image(void *image, dword size, void **description);
	void stop();
	HRESULT take_voices(c_hardware_voice *voice);
	void return_voices(c_hardware_voice *voice);
	void wait_for_marks();
	void poll_voices();
	void restart_encoder();
	void restart_signal_processors();
	void voice_ended(dword voice);
	long add_event(s_voice_timer *timer);
	void remove_timer(s_voice_timer *timer);
	void run_timers();
	void run_events();
	HRESULT set_headroom(dword headroom);
	HRESULT join_group(c_hardware_voice *voice);
	void leave_group(c_hardware_voice *voice);
	void finish_interrupts();
	void handle_trap(dword method, dword value);
	void handle_front_end();
	long add_timer(s_voice_timer *timer);
	dword handle_interrupt();
	HRESULT update_headroom(dword mixbin);
	HRESULT start_group();
	void update_reverb();
	void cancel_timer(struct s_voice_timer *timer);
	long start_timer(struct s_voice_timer *timer);
	HRESULT open();
};
CHECK_SIZE(c_processor, 0x540);

// ---- the effects

// Where an effect is. In the image the places are offsets; c_effects::start_image makes addresses of them. Of the sizes only that of
// the code is used here; the voice library looks at scratch_size too (_DSEFFECTMAP in xhv_lib.h, the same record).
struct s_effect_entry             // 0x20 bytes
{
	dword code;                   // 0x0: start_image adds the program base and built-in image size, less k_effect_code_offset
	dword code_size;              // 0x4: bytes
	SHORT_POINTER(dword) state;   // 0x8: relocated by start_image to the parameters in the first data memory
	dword state_size;             // 0xc: bytes
	dword second_data_address;    // 0x10: offset in the second data memory until start_image adds its base
	dword second_data_size;            // 0x14: bytes
	dword scratch;                // 0x18: relocated to the CPU address in the extra memory from allocate_scratch
	dword scratch_size;           // 0x1c: bytes
};
CHECK_SIZE(s_effect_entry, 0x20);

struct s_effects_layout
{
	dword count;
	dword scratch_size;           // bytes that the effects need outside of the processor
	s_effect_entry entries[1];    // `count` of them; after them the image has a start vector (k_cipher_vector_size) for each
};
CHECK_SIZE(s_effects_layout, 0x28);

struct s_effect_image
{
	void *data;
	dword size;                   // bytes

	s_effect_image() : data(0), size(0) {}
	OBJECT_MEMORY
};
CHECK_SIZE(s_effect_image, 0x8);

struct s_effect_header { dword words[6]; };     // the head of s_effect_program as it was when the image started
CHECK_SIZE(s_effect_header, 0x18);

// The effects, which run on the first signal processor. A small program of the library at the start of the processor's memory loads the
// effects and takes orders. An image has from 0x800 on what that program reads (s_effect_program), then the effects, and a table of them.
// @symbol ??0c_effects@@QAE@XZ 0x37e195
// @symbol ??1c_effects@@QAE@XZ 0x37e455
class c_effects                                // 0x3c bytes
{
public:
	dword encoder_input;          // byte offset of the encoder input in the effects processor's page table
	dword returns;                // byte offset of the page for the mix bins that the effects return
	c_signal_processor *processor;   // 0x8
	s_effect_image *image;        // 0xc
	dword field_10;               // set to 0; nothing reads it
	dword field_14;               // set to 0x1000; nothing reads it
	dword changed;                // 0x18: first byte in shared memory to copy at commit, k_effect_unchanged for none
	dword changed_size;           // 0x1c: bytes to copy including gaps. Overlaps count twice and commit drops a partial dword
	s_effects_layout *description;   // 0x20: where the effects are, for the title, too
	s_effect_header header;       // 0x24

	OBJECT_MEMORY
	c_effects();
	~c_effects();
	void load_default_image();
	HRESULT start_image(byte *unused);
	HRESULT find_effect(dword index, s_effect_entry **out);
	void map_encoder_input(const struct s_block *blocks, dword count);
	void map_returns(const struct s_block *blocks, dword count);
	void commit(dword start, dword size);
	HRESULT load_image(void *image, dword size, void **description);
	HRESULT set_data(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT get_data(dword effect, dword offset, void *data, dword size);
};
CHECK_SIZE(c_effects, 0x3c);

struct s_reverb_filter            // out = in * gain + (the last out) * pole
{
	dword field_0;                // set to 0; nothing here reads it
	dword pole;
	dword gain;
};
CHECK_SIZE(s_reverb_filter, 0xc);

// The reverb effect has 14 delay lines: pieces of memory in which the sound is written, and read again later. A tap is a place
// where a line is read. The lines 0 to 3 make echoes, 4 to 7 take the reflections, the others make the late reverb.
#define k_reverb_lines 14
#define k_reverb_line_reflections 4              // the first of the four that take the reflections,
#define k_reverb_line_late 8                     // the first of those for the late reverb,
#define k_reverb_line_late_tap 12                // and the one that late_tap reads
#define k_reverb_echo_lines 4
#define k_reverb_echo_taps (2 * k_reverb_echo_lines)     // two for each echo line
#define k_reverb_reflection_lines 4
#define k_reverb_reflection_taps (1 + k_reverb_reflection_lines)     // the first reflection, and the four after it
#define k_reverb_late_lines 4
#define k_reverb_mix_lines 4                     // that s_reverb_program::mix_factors is for: two factors for each
#define k_reverb_mix_factors (2 * k_reverb_mix_lines)
#define k_reverb_quarter_filters 3               // how many there are from _reverb_filters_quarter on,
#define k_reverb_last_filters 2                  // and from _reverb_filters_last on
enum                                           // s_reverb_program::filters
{
	_reverb_filter_input,          // in front of the reverb
	_reverb_filters_quarter,       // three for a delay of a quarter of late_tap
	_reverb_filters_late = 4,      // four, for the lines 8 to 11
	_reverb_filters_last = 8,      // two for the delay of late_tap
	k_reverb_filters = 10
};

// The state of the reverb effect in the memory of its processor. The effect calculates with fractions of 24 bits.
struct s_reverb_program           // 0x220 bytes
{
	byte unknown_00[0x10];        // nothing here uses it
	dword flags;                  // 0x10: k_reverb_changed asks the effect to read the parameters
	byte unknown_14[0xa8 - 0x14]; // nothing here uses it
	struct { dword start, end; } lines[k_reverb_lines];   // 0xa8: end comes in as bytes and leaves convert as the last sample index
	union
	{
		byte parameters[0x108];   // 0x118: byte view of the parameters passed to set_data
		struct
		{
			// where the lines are read: in samples while c_reverb_converter works, in bytes when it hands them over
			dword taps[k_reverb_reflection_taps];     // 0x118: the first reflection, and the four after it
			dword reverb_tap;     // 0x12c: the start of the late reverb
			struct { dword first, second; } echo_taps[k_reverb_echo_lines];   // 0x130: from zero for line 0, then from the prior line's second tap
			dword line_taps[k_reverb_reflection_lines];   // 0x150, of the lines 4 to 7
			dword late_tap;  // 0x160, of line 12

			// factors
			union
			{
				long mix_factors[k_reverb_mix_lines][2];   // 0x164: how much of one line goes into others
				long all_mix_factors[k_reverb_mix_factors];   // the same in one row
			};
			dword straight_factor;          // 0x184: how much of a line stays in it
			dword mixed_factor;             // 0x188: diffusion scaled by one fifth, as a 24-bit fraction
			dword reflections_volumes[k_reverb_reflection_lines];   // 0x18c
			dword reverb_volume;            // 0x19c
			dword reverb_volume_2;          // 0x1a0: always the same
			dword field_1a4;                // 0x1a4: set to 4; nothing here reads it
			s_reverb_filter filters[k_reverb_filters];    // 0x1a8
		};
	};
};
CHECK_SIZE(s_reverb_program, 0x220);

#define k_reverb_flags          0x10            // offsets in the state
#define k_reverb_parameters     0x118
#define k_reverb_changed        4               // in `flags`: the effect reads its parameters
#define k_effect_deferred       1               // set_data: the change waits for c_effects::commit
#define k_effect_unchanged      0x8000          // c_effects::changed: nothing waits for `commit`

void __stdcall reverb_convert(const s_reverb *reverb, s_reverb_program *program);

// Calculates the parameters of the reverb effect: begin with `convert`.
class c_reverb_converter
{
	s_reverb_program *program;
public:
	void set_echo_delays(float spacing);
	void set_reflections_volume(float factor);
	void set_reflections_delay(float seconds);
	void set_reverb_volume(float factor);
	void set_reverb_delay(float seconds);
	void set_diffusion(float diffusion);
	void prepare();
	void compute_low_pass(long volume, long high_volume, float frequency, float rate, float *pole, float *gain);
	void compute_decay_filter(s_reverb_filter *out, dword samples, float decay, float ratio, float frequency);
	void set_input_filter(long volume, float frequency);
	void set_decay_filters(float decay, float ratio, float frequency);
	void convert(const s_reverb *reverb, s_reverb_program *program);
};
CHECK_SIZE(c_reverb_converter, 0x4);

// What the processor writes about a voice into memory. The first two notifications belong to no voice (c_hardware::set_idle uses
// one of them), then come four for each voice. If the library takes a voice out itself, it writes _notification_end in the processor's place.
enum e_notification { _notification_part_0, _notification_part_1, _notification_end = 3 };       // a part of a stream was played; the voice has ended
enum { _notification_written = 1, _notification_pending = 0x80 };                // s_notification::state

struct s_notification             // 0x10 bytes
{
	qword time;                   // 0x0: nothing here reads this and the next two
	dword info_32;                // 0x8: this and the next as in NVIDIA's public notification record
	word info_16;
	byte envelope_runs;           // 0 once the release of the envelope has ended
	byte state;                   // 0xf: _notification_pending until written. Only _notification_written counts as done
};
CHECK_SIZE(s_notification, 0x10);

// The notifications of one voice.
class c_notifier
{
public:
	s_notification *entries;      // notifications of the first processor voice, indexed by e_notification
	dword count;

	c_notifier() : entries(0), count(0) {}
	long is_done(dword index);
	void clear() { entries = 0; count = 0; }
	void reset();
	void set(dword first, dword count);
	void set_voice(word voice);
};
CHECK_SIZE(c_notifier, 0x8);

// s_voice_timer::flags
#define k_timer_event           1               // has no time: run_events handles it
#define k_timer_waits           2               // is in a list
#define k_timer_repeats         4               // an event that stays in the list

// s_voice_timer::index: what a timer or event of a voice is for. k_check_stop is the same number for buffers and streams: a voice
// that was stopped should have ended by now. Nothing here starts _buffer_play, _buffer_pause and _stream_pause.
enum { k_check_stop };
enum e_buffer { _buffer_check_stop, _buffer_free, _buffer_check_positions, _buffer_play, _buffer_stop, _buffer_pause, k_buffer_timer_count };
enum e_stream { _stream_check_stop, _stream_free, _stream_return_packets, _stream_flush, _stream_stop, _stream_pause, k_stream_timer_count };

struct s_voice_timer              // 0x20 bytes
{
	s_list entry;                 // 0x0
	dword flags;                  // 0x8: k_timer_ bits
	class c_hardware_voice *voice;   // 0xc: whose `handle` is called with `index` and `value`
	dword index;                  // 0x10: e_buffer or e_stream according to the voice
	dword value;                  // 0x14: k_play_ or k_stop_ flags for a buffer, k_flush_ for a stream stop, e_pause for a pause
	qword time;                   // 0x18: system time in 100 ns units. Negative delays become absolute in the queue. Events ignore time
};
CHECK_SIZE(s_voice_timer, 0x20);

// These two change a voice's flags in one instruction, because the interrupt also changes them. They must stand in front of their callers
// in hardware_voice.cpp, because some of those keep a value in the register ecx over the call.
void __fastcall set_flags(volatile word *flags, word set);
void __fastcall keep_flags(volatile word *flags, word kept);

// c_hardware_voice::flags
#define k_state_has_voices          0x0001      // processor voices are taken
#define k_state_started             0x0002
#define k_state_plays               (k_state_has_voices | k_state_started)
#define k_state_still_stopping      (k_state_has_voices | k_state_stopping)     // see k_state_stopping below
#define k_state_paused              0x0004      // reasons for a pause: the title wants it,
#define k_state_paused_for_group    0x0040      // the voice waits for others with which it is to start,
#define k_state_starved             0x0400      // the stream has nothing left to play and waits for packets
#define k_state_any_pause           (k_state_paused | k_state_paused_for_group | k_state_starved)
#define k_state_released            0x0008      // the release of the envelopes has begun; nothing here reads this
#define k_state_stream              0x0010
#define k_state_holds_packets       0x0020      // a stream that takes packets, but does not start yet
#define k_state_mapped              0x0100      // the processor can read the samples of the buffer
#define k_state_loops               0x0200      // the buffer plays its loop
#define k_state_last_packets        0x0800      // the stream stops when its packets are played
#define k_state_ends_after_release  0x1000      // the stream stops when the release of its envelopes has ended,
#define k_state_release_ended       0x2000      // and now it has
#define k_state_stopping            0x8000      // the voice was stopped, but the processor still has it in its list
#define k_state_kept_by_stop        (k_state_has_voices | k_state_stream | k_state_mapped | k_state_ends_after_release | k_state_release_ended)

// The volumes that c_hardware_voice::compute_volumes gives: three registers for each processor voice. They are ordered by register:
// the first one of each processor voice, then the second ones, then the third ones. WRITE_VOLUMES writes those of the processor
// voice `i`.
#define k_volume_values (3 * k_max_processor_voices)
#define WRITE_VOLUMES(volumes, i) \
	APU(VOICE_VOLUMES_0) = volumes[i]; \
	APU(VOICE_VOLUMES_1) = volumes[i + k_max_processor_voices]; \
	APU(VOICE_VOLUMES_2) = volumes[i + 2 * k_max_processor_voices]

// The hardware side of a buffer or stream: up to three processor voices, one for each two channels, and the values of their
// registers.
// @symbol ??_7c_hardware_voice@@6B@ 0x417254
// @symbol ??_Gc_hardware_voice@@UAEPAXI@Z 0x3824cf
// @symbol ??0c_hardware_voice@@QAE@PAVc_processor@@PAVc_voice_settings@@@Z 0x381e93
// @symbol ??1c_hardware_voice@@UAE@XZ 0x3822cb
// @symbol ?set_format@c_hardware_voice@@UAEJXZ 0x38094b
class c_hardware_voice : public c_object       // 0x80 bytes
{
public:
	c_processor *processor;       // 0x8
	word voices[k_max_processor_voices];   // 0xc: processor voice numbers, k_voice_number_none for an unused slot
	volatile word flags;          // 0x12, k_state_ bits
	union
	{
		dword format_bits;           // 0x14: register copies through 0x40. k_format_ bits include the last two mix bins
		struct { dword : 16; dword channels_minus_one : 5; dword : 4; dword loops : 1; dword : 1; dword stereo : 1; dword sample_size : 4; };
	};
	union
	{
		dword mode_bits;            // k_mode_stream, envelope release, oscillator restarts and filter settings
		struct { dword envelope_release : 12; dword : 2; dword lfo_restarts : 1; dword lfo_2_restarts : 1;
			dword filter_mode : 2; dword filter_quality : 3; dword : 11; };
	};
	union
	{
		dword envelope_2_attack_bits; // envelope 1 times share this word with the pitch amount of envelope 0
		struct { dword envelope_2_attack : 12; dword envelope_2_delay : 12; dword envelope_pitch : 8; };
	};
	union
	{
		dword envelope_2_decay_bits;
		struct { dword envelope_2_decay : 12; dword envelope_2_hold : 12; dword envelope_2_sustain : 8; };
	};
	union
	{
		dword envelope_attack_bits;
		struct { dword envelope_attack : 12; dword envelope_delay : 12; dword envelope_filter : 8; };
	};
	union
	{
		dword envelope_decay_bits;
		struct { dword envelope_decay : 12; dword envelope_hold : 12; dword envelope_sustain : 8; };
	};
	union
	{
		dword lfo_delay_bits;
		struct { dword lfo_delay : 15; dword : 1; dword lfo_2_delay : 15; dword : 1; };
	};
	union
	{
		dword lfo_delta_bits;       // envelope 1 release and both oscillator speeds
		struct { dword envelope_2_release : 12; dword lfo_delta : 10; dword lfo_2_delta : 10; };
	};
	union
	{
		dword lfo_amount_bits;
		struct { byte lfo_volume, lfo_pitch, lfo_filter, lfo_2_pitch; };
	};
	union
	{
		dword filter_bits;
		struct { dword filter_0 : 16; dword filter_1 : 16; };
	};
	union
	{
		dword filter_bits_2;
		struct { dword filter_2 : 16; dword filter_3 : 16; };
	};
	union
	{
		dword start_bits;           // both envelope modes. start adds the processor voice number
		struct { dword : 24; dword envelope_mode : 4; dword envelope_2_mode : 4; };
	};
	s_list inputs;                // 0x44: the voices that play into this one
	s_list active_entry;          // 0x4c: in the processor's list of the voices that run
	s_list ended_entry;           // 0x54: in the list of those that came to their end
	s_list input_entry;           // 0x5c: among the inputs of another voice
	byte voice_count;             // 0x64: processor voices needed, even before they are taken
	byte list_index;              // 0x65: e_list, or _list_none while off the active lists
	byte filter_set;              // 0x66, which of the voice's two places for head filters is used next
	c_notifier notifier;          // 0x68
	c_voice_settings *settings;   // 0x70
	LARGE_INTEGER stop_time;      // 0x78: when the voice was stopped, a system time in units of 100 ns

	c_hardware_voice(c_processor *processor, c_voice_settings *settings);
	virtual ~c_hardware_voice();
	virtual HRESULT open(dword stream);
	virtual HRESULT set_format();
	virtual dword poll() = 0;
	virtual long start_timer(dword index, qword time, dword value) = 0;
	virtual void stop_timer(dword index) = 0;
	virtual void handle(dword index, dword value) = 0;

	// the value of APU_VOICE_FORMAT for the voice's processor voice `i`
	dword voice_format(dword i)
	{
		dword value = format_bits;
		if (i)
			value |= k_format_follows;
		return value;
	}
	dword bytes_to_samples(dword bytes);
	dword samples_to_bytes(dword samples);
	void return_voices();
	void compute_mixbins(dword *bins, dword *more_bins);
	void compute_volumes(dword *volumes);
	void compute_pitch(dword *pitch);
	void find_place(byte *list, c_hardware_voice **after);
	void note_stop_or_end(long report);
	void unlink(long report);
	void end_now();
	void update_head_filter(const s_voice_3d *voice, const s_voice_3d_result *result);
	void apply_3d();
	void release_note();
	void check_stop();
	HRESULT set_pause(dword reasons);
	dword play_position_bytes();
	HRESULT take_voices();
	void wait_for_stop();
	void stop_voice(dword wait);
	void start();
	HRESULT set_oscillator(const s_oscillator *values);
	HRESULT set_envelope(const s_envelope *values);
	HRESULT set_filter(const s_filter *in);
	HRESULT get_levels(s_voice_levels *levels);
	HRESULT update_mixbins();
	HRESULT update_volumes();
	HRESULT update_pitch();
	void update_3d();
	void write_output_registers();
	HRESULT connect_output();
	HRESULT disconnect_output();
};
CHECK_SIZE(c_hardware_voice, 0x80);

// The hardware side of a buffer: plays a range of samples in memory, once or again and again. Its poll returns whether the buffer has ended.
// @symbol ??_7c_hardware_buffer@@6B@ 0x41727c
// @symbol ??_Gc_hardware_buffer@@UAEPAXI@Z 0x38314c
// @symbol ??1c_hardware_buffer@@UAE@XZ 0x38308f
// @symbol ??0c_hardware_buffer@@QAE@PAVc_processor@@PAVc_buffer_settings@@@Z 0x382b22
// @symbol ?set_format@c_hardware_buffer@@UAEJXZ 0x382fe3
// @symbol ?poll@c_hardware_buffer@@UAEKXZ 0x3829f7
// @symbol ?start_timer@c_hardware_buffer@@UAEJK_KK@Z 0x382ad9
// @symbol ?stop_timer@c_hardware_buffer@@UAEXK@Z 0x382b08
// @symbol ?handle@c_hardware_buffer@@UAEXKK@Z 0x3830fd
class c_hardware_buffer : public c_hardware_voice   // 0x158 bytes
{
public:
	c_buffer_settings *settings;  // 0x80: the same object as c_hardware_voice::settings
	struct s_pages *pages;        // 0x84
	s_voice_timer timers[k_buffer_timer_count];   // 0x88
	dword position;               // 0x148: resume point in bytes from play_start
	dword last_position;          // 0x14c, at the last look for the title's positions, in bytes
	dword next_event;             // 0x150: index of the next position to check, position_event_count when none remain
	dword address;                // 0x154: byte address of the play start in the voice page table. Effect returns use k_returns_page

	c_hardware_buffer(c_processor *processor, c_buffer_settings *settings);
	HRESULT pause(dword mode);
	HRESULT get_status(dword *status);
	HRESULT get_position(dword *play, dword *write);
	HRESULT play(dword play_flags);
	HRESULT stop(dword stop_flags);
	HRESULT set_position(dword position);
	HRESULT open();
	HRESULT data_changed();
	HRESULT stop_at(qword time, dword stop_flags);
	HRESULT release_data(long has_new_data);
	virtual ~c_hardware_buffer();
	virtual HRESULT set_format();
	virtual dword poll();
	virtual long start_timer(dword index, qword time, dword value);
	virtual void stop_timer(dword index);
	virtual void handle(dword index, dword value);
	void pass_events(dword position, dword signal);
	void signal_stop_events();
	HRESULT map_data();
	void use_returns();
	void check_positions();
	HRESULT prepare();
	void free_resources();
	void free_if_stopped();
	void set_address(dword offset);
	void unmap_data();
	void play_range(dword play_flags);
	void play_from(dword position, dword play_flags);
};
CHECK_SIZE(c_hardware_buffer, 0x158);

void __stdcall sound_packet_begin(const s_media_packet *packet);
void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, packet_function callback, void *context, dword status);

struct s_stream_packet            // 0x30 bytes
{
	s_list entry;                 // 0x0
	s_media_packet packet;        // 0x8
	dword position;               // 0x20: where the next part goes on, in bytes from the start. Only counts while the packet waits
	dword completion_status;      // 0x24: E_PENDING while waiting, then 0 for played or E_ABORT for flushed
	dword unknown_28[2];          // nothing uses them
};
CHECK_SIZE(s_stream_packet, 0x30);
// a list of `count` pieces with `bytes` bytes, and the packets that end in them
struct s_stream_part { s_list packets; dword count; dword bytes; };
CHECK_SIZE(s_stream_part, 0x10);
enum { _part_played = 1, _part_filled = 2 };                              // c_hardware_stream::turn_parts

// The hardware side of a stream. The title's packets are cut into pieces, each without a gap between its physical pages. The
// processor plays two lists of pieces, the parts, in turn: while one plays the other is filled. Its poll always returns 1.
// @symbol ??_7c_hardware_stream@@6B@ 0x417210
// @symbol ??_Gc_hardware_stream@@UAEPAXI@Z 0x38014d
// @symbol ??1c_hardware_stream@@UAE@XZ 0x37fe5a
// @symbol ??0c_hardware_stream@@QAE@PAVc_processor@@PAVc_stream_settings@@@Z 0x37f925
// @symbol ?set_format@c_hardware_stream@@UAEJXZ 0x37feb7
// @symbol ?poll@c_hardware_stream@@UAEKXZ 0x37fdd2
// @symbol ?start_timer@c_hardware_stream@@UAEJK_KK@Z 0x37f8dc
// @symbol ?stop_timer@c_hardware_stream@@UAEXK@Z 0x37f90b
// @symbol ?handle@c_hardware_stream@@UAEXKK@Z 0x380102
class c_hardware_stream : public c_hardware_voice   // 0x198 bytes
{
public:
	c_stream_settings *settings;  // 0x80: the same object as c_hardware_voice::settings
	union
	{
		dword piece_bits;            // 0x84: write_piece puts samples per channel in the low half. piece_size is an e_piece code
		struct { dword piece_samples : 16; dword piece_size : 2; dword piece_channels_minus_one : 5; dword piece_stereo : 1; dword : 8; };
	};
	s_stream_part parts[k_parts_per_voice];   // 0x88, played in turn
	s_list waiting;               // 0xa8: packets that are not in a part yet, or not completely
	s_list free;                  // 0xb0: records without a packet
	s_list finished;              // 0xb8: packets that the title has not got back yet
	s_stream_packet *packets;     // 0xc0: all records
	dword unknown_c4[2];          // nothing uses them
	s_voice_timer timers[k_stream_timer_count];   // 0xd0
	dword part;                   // 0x190: index 0 or 1 of the part to check first, even when both are empty
	dword parts_filled;           // 0x194: 0 to 2

	c_hardware_stream(c_processor *processor, c_stream_settings *settings);
	dword lookahead();
	HRESULT open();
	HRESULT get_status(dword *status);
	HRESULT stop_at(qword time, dword flush_flags);
	HRESULT end_after_packets();
	void flush(dword keep_release_flags);
	HRESULT add_packet(const s_media_packet *packet);
	HRESULT pause(dword mode);
	virtual ~c_hardware_stream();
	long has_packets();
	HRESULT stop(dword flush_flags);
	void end();
	dword add_to_part(dword part, s_stream_packet *packet);
	void play_part(dword part);
	void return_packet(s_stream_packet *packet, dword status);
	void free_resources();
	long fill_part(dword part);
	void finish_packets(s_list *list, dword status);
	void return_finished();
	void empty_part(dword part, dword status);
	void flush_if_stopped();
	dword turn_parts();
	virtual HRESULT set_format();
	virtual dword poll();
	virtual long start_timer(dword index, qword time, dword value);
	virtual void stop_timer(dword index);
	virtual void handle(dword index, dword value);
};
CHECK_SIZE(c_hardware_stream, 0x198);

// Return the voice to which an entry of these lists belongs.
inline c_hardware_voice *active_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, active_entry); }
inline c_hardware_voice *ended_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, ended_entry); }
inline c_hardware_voice *input_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, input_entry); }
