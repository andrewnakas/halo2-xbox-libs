// The sound hardware, and how it plays buffers and streams. Begin with c_processor: voices, interrupts and timers. The class
// under it, c_hardware, has the shared memory, the two signal processors and the output. Then c_hardware_voice, and
// c_hardware_buffer and c_hardware_stream, which are made from it. Included by dsound_lib.h.
#pragma once

// These two wait until the queue of the front end has room: the first for this many bytes, the second for this many writes of
// four bytes.
#define APU_WAIT(bytes) while ((APU(QUEUE_ROOM) & ~3) < (bytes)) {}
inline void wait_for_room(dword count) { while (APU(QUEUE_ROOM) >> 2 < count) {} }

struct s_shared_memory                         // a block of memory that the processor shares
{
	void *address;
	dword physical;
	dword size;
	dword owned;                  // the block is freed with the hardware; 0 = the shared heap frees it
};

enum                                           // the numbers of the 16 blocks
{
	SHARED_SCRATCH,               // the first memory of the effects outside of their processor
	SHARED_RINGS,                 // the output rings, which the encoder writes and the codec plays
	SHARED_MARK,                  // one dword, see c_processor::wait_for_marks
	SHARED_VOICES,                // the registers of the 256 voices
	SHARED_NOTIFICATIONS,
	SHARED_PAGES,                 // page table of the voices
	SHARED_PIECES,                // the pieces of the streams: 16 for each of the two parts of each voice
	SHARED_7,                     // 7 and 8: as large as 128 head filters, but nothing shows what they are for
	SHARED_8,
	SHARED_SCRATCH_PAGES,         // page tables of the first two blocks
	SHARED_RING_PAGES,
	SHARED_RETURNS,               // what the effects return: 32 samples for each mix bin from MIXBIN_RETURNS on
	SHARED_EFFECTS,               // the memory of the two signal processors, each with its page table
	SHARED_EFFECTS_PAGES,
	SHARED_ENCODER,
	SHARED_ENCODER_PAGES,
	SHARED_COUNT
};
extern s_shared_memory g_shared_memory[SHARED_COUNT];

// sizes in bytes, if nothing else is said
#define SCRATCH_SIZE          0x2000          // SHARED_SCRATCH
#define EFFECTS_MEMORY_SIZE   0xc000          // SHARED_EFFECTS
#define MAX_SCRATCH_PAGES     0x200           // pages of c_signal_processor::scratch that the effects of the title can have
#define ENCODER_INPUT_PAGES   3               // the last pages of SHARED_ENCODER: the effects write there what the encoder reads

enum { RING_SAMPLES, RING_ENCODED, RING_COUNT };   // the output rings: plain samples, and the encoded stream
#define SAMPLE_RING_SIZE      0x2000          // their sizes, as in g_ring_sizes,
#define ENCODED_RING_SIZE     0x4000
#define SAMPLE_RING_FIRST     0x600           // and where in them the processor begins
#define ENCODED_RING_FIRST    0x1800
extern dword g_ring_sizes[RING_COUNT];

#define SIGNAL_PROCESSORS_START_TIME 10000    // microseconds that they get before anything else goes on

struct s_page_entry { dword address; dword control; };   // an entry of these page tables; `control` is always 0 here

// The memory of one of the two signal processors, which it sees through a page table.
class c_signal_processor                       // 0x28 bytes
{
public:
	dword end;                    // 0x0, number of entries in the page table
	dword reserved;               // 0x4, how many of them, at the end of the table, still show nothing
	long kind;                    // 0x8, SIGNAL_PROCESSOR_ENCODER or SIGNAL_PROCESSOR_EFFECTS
	s_shared_memory *page_table;  // 0xc
	s_shared_memory *memory;      // 0x10
	s_shared_memory scratch;      // 0x14, more memory for the effects of the title
	dword field_24;

	c_signal_processor(long kind);
	dword first_reserved() const { return end - reserved; }   // number of an entry in the page table
	OBJECT_NEW
	void free_scratch();
	void map_memory(dword reserved);
	void map_blocks(const struct s_block *blocks, dword count, dword *offset);
	void write(dword offset, const void *data, dword size);
	HRESULT allocate_scratch(dword size);
};

// Frees a signal processor and its scratch memory.
__forceinline void destroy(c_signal_processor *processor)
{
	processor->free_scratch();
	sound_free(processor);
}

enum { SIGNAL_PROCESSOR_ENCODER, SIGNAL_PROCESSOR_EFFECTS };   // c_signal_processor::kind

struct s_block : s_shared_memory {};           // a page for c_signal_processor::map_blocks
void __stdcall encoder_get_part(dword index, const dword **data, dword *count);
dword __stdcall encoder_image_size();
dword __stdcall physical_run(void *address, dword size, dword *offset, dword *contiguous);
dword __stdcall physical_next_page(void **address, dword *size, dword *used);
HRESULT __stdcall shared_memory_allocate(s_shared_memory *memory, dword alignment, dword protection);
long __stdcall codec_wait();
long __stdcall codec_reset();
long __stdcall codec_write(dword number, word value);

void __stdcall key_stream_next(qword seed, void *out, dword size);
void __stdcall make_image_key(void *key);
long __stdcall decrypt_image_part(void *vector, byte *in, dword size, byte *out, long own_vector);

// ---- the output: the bus master of the codec plays lists of blocks

struct s_sample_block             // as the bus master of an AC'97 codec reads it
{
	dword address;                // physical
	dword count : 16;             // samples of all channels
	dword reserved : 14;
	dword underrun_policy : 1;    // what is played when no block follows
	dword interrupts : 1;         // raises an interrupt when it has been played
};

enum { BLOCKS_PER_CHANNEL = 32 };

// c_output_channel::flags
#define CHANNEL_QUEUE         1               // a block is played once; without it all blocks form a ring that repeats. Nothing here sets this,
#define CHANNEL_FILLED_UP     2               // or this: the last block is only there to fill up, and the next one replaces it

#define START_WHERE_IT_IS     0xffffffff      // for c_output_channel::start

enum { OUTPUT_ANALOG, OUTPUT_DIGITAL, OUTPUT_CHANNEL_COUNT };   // the two channels
#define OUTPUT_CHANNEL_MASK   3               // a bit for each of them

// the status bits of a digital output (IEC 60958), least significant first
#define DIGITAL_48000         0x2000000       // 48,000 samples a second
#define DIGITAL_NO_SAMPLES    0x2             // the data are no plain samples but an encoded stream

class c_output_channel                         // 0x30 bytes
{
public:
	dword index;                  // 0x0: OUTPUT_ANALOG or OUTPUT_DIGITAL
	dword position;               // 0x4: how much was played: the counts of all blocks that are through
	class c_output *output;       // 0x8
	dword flags;                  // 0xc
	void (__stdcall *callback)(dword);   // 0x10: called after each block, 0 = none
	dword callback_value;         // 0x14: is handed to it
	s_sample_block *blocks;       // 0x18
	dword blocks_physical;        // 0x1c
	void *buffer;                 // 0x20: allocated with CHANNEL_QUEUE, but nothing here reads or writes it
	byte count;                   // 0x24, blocks in the list, with the one that is played
	byte first;                   // 0x25, the one that is played
	dword digital_format;         // 0x28, a DIGITAL_ number
	dword field_2c;               // 0x2c

	OBJECT_NEW
	c_output_channel(dword in_index, class c_output *in_output) : index(in_index), digital_format(DIGITAL_48000) { output = in_output; }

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
	void block_done();
};

#define OUTPUT_AT_ONCE        1               // the interrupt itself goes on to the next block, not a deferred procedure
#define OUTPUT_OURS           0x80000000      // c_output::handle_interrupt: the interrupt was the codec's

class c_output                                 // 0x3c bytes
{
public:
	c_output_channel *channels[OUTPUT_CHANNEL_COUNT];   // 0x0
	dword flags;                  // 0x8: OUTPUT_AT_ONCE
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0xc
	KDPC dpc;                     // 0x1c
	// 0x38: numbers of played blocks: those that the interrupt has seen, and those that wait for the deferred procedure
	struct { byte seen, pending; } interrupts[OUTPUT_CHANNEL_COUNT];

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

// The program of the second signal processor. It hands the finished mix to the analog output and, for a digital receiver, makes an
// encoded stream of it.
class c_encoder                                // 0xc bytes
{
public:
	c_signal_processor *processor;   // 0x0
	class c_effects *effects;     // 0x4
	dword *settings;              // 0x8, in the memory of the running program

	OBJECT_NEW
	c_encoder();
	dword *get_settings();
	void share_input(dword offset);
	void set_analog_output(dword ring, dword size);
	void set_digital_output(dword ring, dword size);
	void close();
	void open(class c_effects *effects);
};

// @symbol ??_7c_hardware@@6B@ 0x4172c4
// @symbol ??_Gc_hardware@@UAEPAXI@Z 0x384b13
// @symbol ??0c_hardware@@QAE@PAVc_device_settings@@@Z 0x384721
// @symbol ??1c_hardware@@UAE@XZ 0x384744
// @symbol ??0c_output@@QAE@XZ 0x384c17
// @symbol ??1c_output@@QAE@XZ 0x385372
// @symbol ??0c_encoder@@QAE@XZ 0x385502
// @symbol ??0c_signal_processor@@QAE@J@Z 0x383c2c

enum { FRONT_END_STOP, FRONT_END_GO, FRONT_END_SWITCH_ON, FRONT_END_SWITCH_OFF };       // set_front_end
enum { RUN_STOP, RUN_NORMAL, RUN_SECOND_BIT_ONLY, RUN_BOTH_BITS, RUN_SET_LOW_BITS, RUN_CLEAR_LOW_BITS };      // set_run_mode

// What the voices need to be heard: the shared memory, the registers, the two signal processors and the output.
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

struct s_pages                    // a range of entries in the page table of the voices
{
	s_list entry;                 // 0x0
	word first;                   // 0x8
	word count;                   // 0xa
	dword references;             // 0xc: 0 = free
	dword base;                   // 0x10: the memory that they show
};

#define FRAME_SAMPLES 32                      // samples of each channel in a frame
#define VOICE_COUNT 256                       // voices of the processor
#define MAX_PROCESSOR_VOICES 3                // that a buffer or a stream can have: one for each two of its channels
#define VOICE_3D_COUNT 64                     // the first ones can be placed in space
#define NOTIFICATIONS_PER_VOICE 4             // see s_notification
#define FIRST_VOICE_NOTIFICATION 2            // the ones before it belong to no voice
#define PARTS_PER_VOICE 2                     // see c_hardware_stream
#define OTHER_PART(part) ((part) - 1 & 1)     // the number of the other one of the two
#define PIECES_PER_PART 16
struct s_piece { dword address; dword format; };        // a piece in SHARED_PIECES, as APU_PIECE_ADDRESS and APU_PIECE_FORMAT

#define VOICE_PAGE_COUNT 0x7ff                // entries that the pool gives away
#define RETURNS_PAGE VOICE_PAGE_COUNT         // the one behind them shows what the effects return

void __stdcall pages_show(dword first, dword base, dword count);
void __stdcall pages_unlock(dword base, dword count);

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
	s_pages *entries;             // 0x14
	s_pages *largest;             // 0x18, of the free ranges
	dword *free_count;            // 0x1c

	c_page_pool();
	virtual ~c_page_pool();
	s_pages *add_range(s_pages *range, word first, word count, s_list *list);
	HRESULT open(word count);
	s_pages *take_range(dword base, word count);
	s_pages *join(s_pages *range, s_pages *next);
	s_pages *map(void *data, dword size);
	void free_range(s_pages *range);
	void unmap(s_pages *range);
};

struct s_heap_block                            // 0x10 bytes before the memory
{
	s_list entry;                 // 0x0
	dword size;                   // 0x8, with this header
	dword mark;                   // 0xc: heap_block, 0 = free
};

struct s_heap_region                           // 0xc bytes at the head of each rest
{
	s_list entry;                 // 0x0
	void *memory;                 // 0x8: the head of the whole piece
};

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
	s_list blocks;                // 0x10
	s_heap_block *largest;        // 0x18, of the free blocks

	OBJECT_NEW
	c_shared_heap();
	virtual ~c_shared_heap();
	s_heap_block *add_block(void *memory, dword size, s_list *list);
	long add_region(void *memory, dword size, dword used);
	void *allocate(dword size);
	s_heap_block *join(s_heap_block *block, s_heap_block *next);
	void free(void *memory);
};
extern c_shared_heap *g_shared_heap;

struct s_voice_registers                       // 0x80 bytes, a voice as the processor keeps it
{
	volatile dword mixbins;       // 0x0: these two as the registers APU_VOICE_MIXBINS and APU_VOICE_FORMAT
	volatile dword format;        // 0x4
	dword unknown_08[8];
	volatile dword volumes[3];    // 0x28: the volumes at the moment, as in APU_VOICE_VOLUMES_0
	dword unknown_34[8];
	volatile dword state;         // 0x54: VOICE_STATE_NEW
	volatile dword position;      // 0x58: in samples, VOICE_POSITION_BITS
	dword unknown_5c[8];
	volatile dword next_and_pitch;   // 0x7c: the voice after this one, and the pitch in the high half
};

#define VOICE_STATE_NEW       0x100000        // the processor has not played the voice yet
#define VOICE_POSITION_BITS   0xffffff

// c_hardware_voice::format_bits and APU_VOICE_FORMAT
#define FORMAT_LAST_MIXBINS   0x3ff           // the seventh and the eighth mix bin
#define FORMAT_PLAYS_MEMORY   0xe000          // set unless the voice reads a mix bin
#define FORMAT_MIXES          0x43f0000       // reads the mix bin into which other voices play
#define FORMAT_FOLLOWS        0x400000        // the voice goes with the one before it: the third and later channels of a sound
#define FORMAT_STAYS          0x800000        // the voice stays in the list when it has no more samples
#define FORMAT_STREAM         0x1000000       // plays the parts of a stream
#define FORMAT_LOOPS          0x2000000
#define MODE_STREAM           0x800000        // in mode_bits

enum { SAMPLES_8 = 0, SAMPLES_16 = 5, SAMPLES_PACKED = 10, SAMPLES_24 = 14, SAMPLES_32 = 15 };   // c_hardware_voice::sample_size
enum { PIECE_8, PIECE_16, PIECE_PACKED, PIECE_32 };           // the same for the pieces of a stream

extern s_voice_registers *g_processor_voices;

struct s_voice_timer;
class c_hardware_voice;

// takes the bits out: puts in 0 and returns what was there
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

// The processor's three lists of voices. LIST_MIXING has the buffers that read a mix bin, each behind the voices that play into it.
enum { LIST_PLAIN, LIST_3D, LIST_MIXING, VOICE_LIST_COUNT, LIST_NONE = 0xff };
#define PROCESSOR_TITLE_EFFECTS 1             // c_processor::flags: the title has loaded effects; nothing here reads this
#define GROUP_LIMIT 29                        // processor voices that can start together: so many that all writes fit into the queue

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
	dword flags;                  // 0x80
	volatile dword busy;          // 0x84, the lists below are being changed
	c_hardware_voice *voices[VOICE_COUNT];   // 0x88: to whom each processor voice belongs, 0 = it is free
	s_list active[VOICE_LIST_COUNT];   // 0x488, voices that run: a list for each LIST_ number
	s_list ended;                 // 0x4a0, voices that came to their end
	s_list timers;                // 0x4a8, in the order of their time
	s_list events;                // 0x4b0, timers without a time
	dword interrupts;             // 0x4b8, not yet seen by the deferred procedure
	dword unknown_4bc;
	dword taken_interrupts;       // 0x4c0: the same, for the deferred procedure
	dword unknown_4c4;
	KDPC dpc;                     // 0x4c8
	KTIMER timer;                 // 0x4e8
	KDPC timer_dpc;               // 0x510
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x52c
	dword group_count;            // 0x53c: processor voices that will start together

	c_processor(c_device_settings *settings);
	virtual ~c_processor();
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

// ---- the effects

// Where an effect stands. In the image these are offsets; c_effects::start_image makes addresses of them. The numbers behind data,
// data_2 and scratch are not used here, probably they are the sizes.
struct s_effect_entry             // 0x20 bytes
{
	dword code;                   // 0x0: in the processor's own program memory
	dword code_size;              // 0x4: bytes
	dword *data;                  // 0x8: in the first of its own data memories: the state, with the parameters
	dword field_c;
	dword data_2;                 // 0x10: in the second of the processor's own data memories
	dword field_14;
	dword scratch;                // 0x18: in the memory of allocate_scratch
	dword field_1c;
};

struct s_effects_layout
{
	dword count;
	dword scratch_size;           // bytes that the effects need outside of the processor
	s_effect_entry entries[1];    // `count` of them; behind them the image has a start vector of 8 bytes for each
};

struct s_effect_image
{
	void *data;
	dword size;

	s_effect_image() : data(0), size(0) {}
	OBJECT_NEW
};

struct s_effect_header { dword words[6]; };     // the head of s_effect_program as it was when the image started

// The effects, which run on the first signal processor. An image has a small program at its head that loads the effects and takes
// orders (s_effect_program); behind it come the effects, and a table of them.
// @symbol ??0c_effects@@QAE@XZ 0x37e195
// @symbol ??1c_effects@@QAE@XZ 0x37e455
class c_effects                                // 0x3c bytes
{
public:
	dword encoder_input;          // where the effects processor sees the encoder's input
	dword returns;                // and the memory from which voices play what the effects return
	c_signal_processor *processor;   // 0x8
	s_effect_image *image;        // 0xc
	dword field_10;
	dword field_14;
	dword changed;                // 0x18, start of the parameters that `commit` hands over, EFFECT_UNCHANGED = none
	dword changed_size;           // 0x1c
	s_effects_layout *description;   // 0x20: where the effects are, for the title, too
	s_effect_header header;       // 0x24

	OBJECT_NEW
	c_effects();
	~c_effects();
	void load_default_image();
	HRESULT start_image(byte *image);
	HRESULT find_effect(dword index, s_effect_entry **out);
	void map_encoder_input(const struct s_block *blocks, dword count);
	void map_returns(const struct s_block *blocks, dword count);
	void commit(dword start, dword size);
	HRESULT load_image(void *image, dword size, void **description);
	HRESULT set_data(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT get_data(dword effect, dword offset, void *data, dword size);
};

struct s_reverb_filter            // out = in * gain + (the last out) * pole
{
	dword field_0;
	dword pole;
	dword gain;
};

// The reverb effect has 14 delay lines: pieces of memory in which the sound is written, and read again later. A tap is a place
// where a line is read. The lines 0 to 3 make echoes, 4 to 7 take the reflections, the others make the late reverb.
#define REVERB_LINES 14
#define REVERB_LINE_REFLECTIONS 4              // the first of the four that take the reflections,
#define REVERB_LINE_LATE 8                     // the first of those for the late reverb,
#define REVERB_LINE_LAST_TAP 12                // and the one that last_line_tap reads
enum                                           // s_reverb_program::filters
{
	REVERB_FILTER_INPUT,          // in front of the reverb
	REVERB_FILTERS_QUARTER,       // three for a delay of a quarter of last_line_tap
	REVERB_FILTERS_LATE = 4,      // four, for the lines 8 to 11
	REVERB_FILTERS_LAST = 8,      // two for the delay of last_line_tap
	REVERB_FILTERS = 10
};

// The state of the reverb effect in the memory of its processor. The effect calculates with fractions of 24 bits.
struct s_reverb_program           // 0x220 bytes
{
	byte unknown_00[0x10];
	dword flags;                  // 0x10
	byte unknown_14[0xa8 - 0x14];
	struct { dword start, end; } lines[REVERB_LINES];   // 0xa8
	union
	{
		byte parameters[0x108];   // 0x118: all that follows
		struct
		{
			// where the lines are read: in samples while c_reverb_converter works, in bytes when it hands them over
			dword taps[5];        // 0x118: the first reflection, and the four behind it
			dword reverb_tap;     // 0x12c: the start of the late reverb
			struct { dword first, second; } echo_taps[4];   // 0x130, of the lines 0 to 3
			dword line_taps[4];   // 0x150, of the lines 4 to 7
			dword last_line_tap;  // 0x160, of line 12

			// factors
			long mix_factors[4][2];         // 0x164: how much of one line goes into others,
			dword straight_factor;          // 0x184: and how much stays
			dword mixed_factor;             // 0x188
			dword reflections_volumes[4];   // 0x18c
			dword reverb_volume;            // 0x19c
			dword reverb_volume_2;          // 0x1a0: always the same
			dword field_1a4;
			s_reverb_filter filters[REVERB_FILTERS];    // 0x1a8
		};
	};
};

#define REVERB_FLAGS          0x10            // offsets in the state
#define REVERB_PARAMETERS     0x118
#define REVERB_CHANGED        4               // in `flags`: the effect takes over its parameters
#define EFFECT_DEFERRED       1               // set_data: the change waits for c_effects::commit
#define EFFECT_UNCHANGED      0x8000

void __stdcall reverb_convert(const s_reverb *reverb, s_reverb_program *program);

// Calculates the parameters of the reverb effect: begin with `convert`.
class c_reverb_converter
{
	s_reverb_program *program;
public:
	void round_times();
	void fit_echoes();
	void turn_into_bytes();
	void set_echo_delays(float time);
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

// What the processor writes about a voice into memory. The first two notifications belong to no voice (c_hardware::set_idle uses
// one of them), then come four for each voice.
enum { NOTIFICATION_PART_0, NOTIFICATION_PART_1, NOTIFICATION_END = 3 };       // a part of a stream was played; the voice has ended
enum { NOTIFICATION_WRITTEN = 1, NOTIFICATION_PENDING = 0x80 };                // s_notification::state

struct s_notification             // 0x10 bytes
{
	qword time;                   // 0x0: nothing here reads this and the next two
	dword field_8;
	word field_c;
	byte envelope_runs;           // 0 once the release of the envelope is over
	byte state;                   // 0xf
};

// The notifications of one voice.
class c_notifier
{
public:
	s_notification *entries;
	dword count;

	c_notifier() : entries(0), count(0) {}
	long is_done(dword index);
	void clear() { entries = 0; count = 0; }
	void reset();
	void set(dword first, dword count);
	void set_voice(word voice);
};

// s_voice_timer::flags
#define TIMER_EVENT           1               // has no time: run_events handles it
#define TIMER_WAITS           2               // stands in a list
#define TIMER_REPEATS         4               // an event that stays in the list

// s_voice_timer::index: what a timer or event of a voice is for. CHECK_STOP is the same number for buffers and streams: a voice
// that was stopped should have ended by now. Nothing here starts BUFFER_PLAY, BUFFER_PAUSE and STREAM_PAUSE.
enum { CHECK_STOP };
enum { BUFFER_CHECK_STOP, BUFFER_FREE, BUFFER_CHECK_POSITIONS, BUFFER_PLAY, BUFFER_STOP, BUFFER_PAUSE, BUFFER_TIMER_COUNT };
enum { STREAM_CHECK_STOP, STREAM_FREE, STREAM_RETURN_PACKETS, STREAM_FLUSH, STREAM_STOP, STREAM_PAUSE, STREAM_TIMER_COUNT };

struct s_voice_timer              // 0x20 bytes
{
	s_list entry;                 // 0x0
	dword flags;                  // 0x8
	class c_hardware_voice *voice;   // 0xc: whose `handle` is called with `index` and `value`
	dword index;                  // 0x10
	dword value;                  // 0x14
	qword time;                   // 0x18: system time in units of 100 ns; a timer without a time is an event
};

// These two change a voice's flags in one instruction, because the interrupt also changes them. Worded for the compiler: they
// stand in front of their callers in hardware_voice.cpp, some of which keep a value in ecx over the call.
void __fastcall set_flags(volatile word *flags, word set);
void __fastcall keep_flags(volatile word *flags, word kept);

// @symbol ??_7c_hardware_voice@@6B@ 0x417254
// @symbol ??_Gc_hardware_voice@@UAEPAXI@Z 0x3824cf
// @symbol ??0c_hardware_voice@@QAE@PAVc_processor@@PAVc_voice_settings@@@Z 0x381e93
// @symbol ??1c_hardware_voice@@UAE@XZ 0x3822cb
// @symbol ?set_format@c_hardware_voice@@UAEJXZ 0x38094b
// @symbol ?set_format@c_hardware_buffer@@UAEJXZ 0x382fe3
// @symbol ?set_format@c_hardware_stream@@UAEJXZ 0x37feb7
// @symbol ?poll@c_hardware_buffer@@UAEKXZ 0x3829f7
// @symbol ?poll@c_hardware_stream@@UAEKXZ 0x37fdd2
// @symbol ?start_timer@c_hardware_buffer@@UAEJK_KK@Z 0x382ad9
// @symbol ?start_timer@c_hardware_stream@@UAEJK_KK@Z 0x37f8dc
// @symbol ?stop_timer@c_hardware_buffer@@UAEXK@Z 0x382b08
// @symbol ?stop_timer@c_hardware_stream@@UAEXK@Z 0x37f90b
// @symbol ?handle@c_hardware_buffer@@UAEXKK@Z 0x3830fd
// @symbol ?handle@c_hardware_stream@@UAEXKK@Z 0x380102

// c_hardware_voice::flags
#define STATE_HAS_VOICES          0x0001      // processor voices are taken
#define STATE_STARTED             0x0002
#define STATE_PLAYS               0x0003      // both of them
#define STATE_PAUSED              0x0004      // reasons for a pause: the title wants it,
#define STATE_PAUSED_FOR_GROUP    0x0040      // the voice waits for others with which it is to start,
#define STATE_STARVED             0x0400      // the stream has no more packets
#define STATE_ANY_PAUSE           0x0444
#define STATE_RELEASED            0x0008      // the release of the envelopes has begun; nothing here reads this
#define STATE_STREAM              0x0010
#define STATE_HOLDS_PACKETS       0x0020      // a stream that takes packets, but does not start yet
#define STATE_MAPPED              0x0100      // the processor can read the samples of the buffer
#define STATE_LOOPS               0x0200      // the buffer plays its loop
#define STATE_LAST_PACKETS        0x0800      // the stream stops when its packets are played
#define STATE_ENDS_AFTER_RELEASE  0x1000      // the stream stops when the release of its envelopes is over,
#define STATE_RELEASE_ENDED       0x2000      // and now it is
#define STATE_STOPPING            0x8000      // the voice was stopped, but the processor still has it in its list
#define STATE_KEPT_BY_STOP        (STATE_HAS_VOICES | STATE_STREAM | STATE_MAPPED | STATE_ENDS_AFTER_RELEASE | STATE_RELEASE_ENDED)

// The volumes that c_hardware_voice::compute_volumes gives: three registers for each processor voice. They stand by registers:
// the first one of each processor voice, then the second ones, then the third ones. WRITE_VOLUMES writes those of the processor
// voice `i`.
#define VOLUME_VALUES (3 * MAX_PROCESSOR_VOICES)
#define WRITE_VOLUMES(volumes, i) \
	APU(VOICE_VOLUMES_0) = volumes[i]; \
	APU(VOICE_VOLUMES_1) = volumes[i + MAX_PROCESSOR_VOICES]; \
	APU(VOICE_VOLUMES_2) = volumes[i + 2 * MAX_PROCESSOR_VOICES]

// The hardware side of a buffer or stream: up to three processor voices, one for each two channels, and the values of their
// registers.
class c_hardware_voice : public c_object       // 0x80 bytes
{
public:
	c_processor *processor;       // 0x8
	word voices[MAX_PROCESSOR_VOICES];   // 0xc, numbers of the processor voices
	volatile word flags;          // 0x12, STATE_ bits
	union
	{
		dword format_bits;           // 0x14: from here to 0x40: values of voice registers
		struct { dword : 16; dword channels_minus_one : 5; dword : 4; dword loops : 1; dword : 1; dword stereo : 1; dword sample_size : 4; };
	};
	union
	{
		dword mode_bits;
		struct { dword envelope_release : 12; dword : 2; dword lfo_restarts : 1; dword lfo_2_restarts : 1; dword filter_mode : 2; dword filter_kind : 3; dword : 11; };
	};
	union
	{
		dword envelope_2_attack_bits;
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
		dword lfo_delta_bits;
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
		dword start_bits;
		struct { dword : 24; dword envelope_mode : 4; dword envelope_2_mode : 4; };
	};
	s_list inputs;                // 0x44: the voices that play into this one
	s_list active_entry;          // 0x4c: in the processor's list of the voices that run
	s_list ended_entry;           // 0x54: in the list of those that came to their end
	s_list input_entry;           // 0x5c: among the inputs of another voice
	byte voice_count;             // 0x64
	byte list_index;              // 0x65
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
			value |= FORMAT_FOLLOWS;
		return value;
	}
	dword bytes_to_samples(dword bytes);
	dword samples_to_bytes(dword samples);
	void return_voices();
	void compute_mixbins(dword *bins, dword *more_bins);
	void compute_volumes(dword *volumes);
	void compute_pitch(dword *pitch);
	void find_place(byte *list, c_hardware_voice **after);
	void unlink(long report);
	void end_now();
	void update_head_filter(const s_voice_3d *voice, const s_voice_3d_result *result);
	void apply_3d();
	void release_note();
	void check_stop();
	HRESULT set_pause(dword how);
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

// The hardware side of a buffer.
// @symbol ??_7c_hardware_buffer@@6B@ 0x41727c
// @symbol ??_Gc_hardware_buffer@@UAEPAXI@Z 0x38314c
// @symbol ??1c_hardware_buffer@@UAE@XZ 0x38308f
// @symbol ??0c_hardware_buffer@@QAE@PAVc_processor@@PAVc_buffer_settings@@@Z 0x382b22
class c_hardware_buffer : public c_hardware_voice   // 0x158 bytes
{
public:
	c_buffer_settings *settings;  // 0x80: the same object as c_hardware_voice::settings
	struct s_pages *pages;        // 0x84
	s_voice_timer timers[BUFFER_TIMER_COUNT];   // 0x88
	dword position;               // 0x148: where a stopped buffer goes on, in bytes
	dword last_position;          // 0x14c, at the last look for the title's positions, in bytes
	dword next_event;             // 0x150: the first of the title's positions that has not been passed
	dword address;                // 0x154, of the samples, as the processor sees them

	c_hardware_buffer(c_processor *processor, c_buffer_settings *settings);
	HRESULT pause(dword mode);
	HRESULT get_status(dword *status);
	HRESULT get_position(dword *play, dword *write);
	HRESULT play(dword flags);
	HRESULT stop(dword flags);
	HRESULT set_position(dword position);
	HRESULT open();
	HRESULT data_changed();
	HRESULT stop_at(qword time, dword flags);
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
	void play_range(dword flags);
	void play_from(dword position, dword flags);
};

struct s_packet                   // 0x18 bytes, as the title hands it over
{
	void *data;
	dword size;                   // bytes
	dword *done;                  // 0x8: gets 0, and the number of bytes when the packet is finished; may be null
	dword *status;                // 0xc: gets E_PENDING, and the result when the packet is finished; may be null
	void *context;                // 0x10: is handed to the title's function; without such a function it is an event, or 0
	qword *time;                  // 0x14: nothing here uses it
};
typedef void (__stdcall *packet_function)(void *context, void *packet_context, dword status);

void __stdcall sound_packet_begin(const s_packet *packet);
void __stdcall sound_packet_finish(const s_packet *packet, dword done, packet_function callback, void *context, dword status);

struct s_stream_packet            // 0x30 bytes
{
	s_list entry;                 // 0x0
	s_packet packet;              // 0x8
	dword position;               // 0x20: how many bytes have been cut into pieces already
	dword status;                 // 0x24: E_PENDING until the packet is finished
	dword unknown_28[2];
};
// a list of `count` pieces with `bytes` bytes, and the packets that end in them
struct s_stream_part { s_list packets; dword count; dword bytes; };
enum { PART_PLAYED = 1, PART_FILLED = 2 };                              // c_hardware_stream::turn_parts

// The hardware side of a stream. The title's packets are cut into pieces, each without a gap between its physical pages. The
// processor plays two lists of pieces, the parts, in turn: while one plays the other is filled.
// @symbol ??_7c_hardware_stream@@6B@ 0x417210
// @symbol ??_Gc_hardware_stream@@UAEPAXI@Z 0x38014d
// @symbol ??1c_hardware_stream@@UAE@XZ 0x37fe5a
// @symbol ??0c_hardware_stream@@QAE@PAVc_processor@@PAVc_stream_settings@@@Z 0x37f925
class c_hardware_stream : public c_hardware_voice   // 0x198 bytes
{
public:
	c_stream_settings *settings;  // 0x80: the same object as c_hardware_voice::settings
	union
	{
		dword piece_bits;            // 0x84: how the processor reads the pieces of a part
		struct { dword piece_samples : 16; dword piece_size : 2; dword piece_channels_minus_one : 5; dword piece_stereo : 1; dword : 8; };
	};
	s_stream_part parts[PARTS_PER_VOICE];   // 0x88, played in turn
	s_list waiting;               // 0xa8: packets that are not in a part yet, or not completely
	s_list free;                  // 0xb0: records without a packet
	s_list finished;              // 0xb8: packets that the title has not got back yet
	s_stream_packet *packets;     // 0xc0: all records
	dword unknown_c4[2];
	s_voice_timer timers[STREAM_TIMER_COUNT];   // 0xd0
	dword part;                   // 0x190, the one that plays
	dword parts_filled;           // 0x194: 0 to 2

	c_hardware_stream(c_processor *processor, c_stream_settings *settings);
	dword lookahead();
	HRESULT open();
	HRESULT get_status(dword *status);
	HRESULT stop_at(qword time, dword flags);
	HRESULT end_after_packets();
	void flush(dword keep);
	HRESULT add_packet(const void *packet);
	HRESULT pause(dword mode);
	virtual ~c_hardware_stream();
	long has_packets();
	HRESULT stop(dword flags);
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

// the voice to which an entry of these lists belongs
inline c_hardware_voice *active_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, active_entry); }
inline c_hardware_voice *ended_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, ended_entry); }
inline c_hardware_voice *input_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_hardware_voice, input_entry); }
