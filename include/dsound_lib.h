// The sound library: reference counted objects, device, buffers and streams, their settings, locks and the 3-D parameters.
#pragma once
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

// ---- memory

enum { object_tag = 0x626f5344, data_tag = 0x61645344 };
void *__stdcall function_37d952(dword tag, dword size, long zero);
void __stdcall function_37d9ba(void *block);

// @symbol ??2@YAPAXI@Z 0x379c7f
void *__cdecl operator new(unsigned int size);
inline void __cdecl operator delete(void *block) { function_37d9ba(block); }

#define OBJECT_NEW void *operator new(unsigned int size) { return function_37d952(object_tag, size, 1); }   // in a class whose `new` is inline
#define HRESULT_FROM_POINTER(p) ((p) ? 0 : 0x8007000e)

// An object whose constructor comes to nothing in this build. The references to the library's statistics that follow it are
// therefore set by start-up code and not by the linker.
inline long debugging() { return 0; }
struct s_debug_setup
{
	s_debug_setup() { if (debugging()) DbgPrint("sound library\n"); }
};

// ---- lists

struct s_list
{
	s_list *next;
	s_list *prev;
};

inline void list_insert_before(s_list *list, s_list *entry)
{
	entry->next = list;
	entry->prev = list->prev;
	entry->prev->next = entry;
	entry->next->prev = entry;
}

inline void list_insert_tail(s_list *list, s_list *entry)
{
	entry->next = list;
	entry->prev = list->prev;
	list->prev = entry;
	entry->prev->next = entry;
}

inline void list_insert_head(s_list *list, s_list *entry)
{
	entry->next = list->next;
	entry->prev = list;
	entry->next->prev = entry;
	entry->prev->next = entry;
}

#define LIST_INIT(entry) ((entry).next = (entry).prev = &(entry))
void __stdcall function_379c60(s_list *entry);
s_list *__stdcall list_remove_379c60(s_list *entry);   // the same function; its callers use that the entry stays in eax

// ---- locks

extern RTL_CRITICAL_SECTION data_386b18;     // the library's lock
extern dword data_386b0c;                    // set once the audio processor is lost: every call fails
extern dword data_386b04;                    // speaker configuration, high bits: encoder flags
extern dword data_386b08;                    // speaker configuration forced by the title, -1 = none

long function_379e9e();                      // takes the lock unless called at raised irql

class c_library_lock
{
	dword locked;
public:
	c_library_lock() { locked = (byte)function_379e9e(); }
	~c_library_lock() { if (locked) RtlLeaveCriticalSection(&data_386b18); }
};

inline byte current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
inline dword current_dpc() { __asm mov eax, fs:[0x58] }

// The two classes below have their bodies here because the compiler looks into them: their callers rely on which
// registers they leave alone and on whether they use `this`.

// raises to dispatch level and back
class c_irql_level
{
protected:
	byte old_irql;
	dword raised;
public:
	c_irql_level() : raised(0) {}

	__declspec(noinline) void function_379c90()
	{
		raised = current_irql() < 2;
		if (raised)
			old_irql = KfRaiseIrql(2);
	}
	__declspec(noinline) void function_379cb2()
	{
		if (raised)
		{
			KfLowerIrql(old_irql);
			raised = 0;
		}
	}
};

// at dispatch level while it lives
class c_irql_lock : public c_irql_level
{
public:
	c_irql_lock() { function_379c90(); }
	~c_irql_lock() { function_379cb2(); }
};

extern long data_386b34;          // how many times the state is saved
extern FLOATING_SAVE_AREA data_3871a0;

// saves the floating point state while it lives when the caller is a deferred procedure
class c_fpu_state
{
public:
	c_fpu_state() { function_379cc9(); }
	~c_fpu_state() { function_379cee(); }

	__declspec(noinline) void function_379cc9()
	{
		if (current_dpc() && data_386b34++ == 0)
			KeSaveFloatingPointState((PKFLOATING_SAVE)&data_3871a0);
	}
	__declspec(noinline) void function_379cee()
	{
		if (current_dpc() && --data_386b34 == 0)
			KeRestoreFloatingPointState((PKFLOATING_SAVE)&data_3871a0);
	}
};

// ---- reference counted objects

// @symbol ??_7c_object@@6B@ 0x4170e4
// @symbol ??_Gc_object@@UAEPAXI@Z 0x37ccf9
// @symbol ?add_reference@c_object@@UAGKXZ 0x379d0c
// @symbol ?release@c_object@@UAGKXZ 0x379d2a
// @symbol ?destroy@c_object@@UAGXXZ 0x379d19
class c_object
{
public:
	dword references;             // 0x4

	c_object(dword count = 1) : references(count) {}
	virtual ~c_object() {}
	virtual dword __stdcall add_reference() { return ++references; }
	virtual dword __stdcall release();
	virtual void __stdcall destroy();
};

#define FREE(p) if (p) { function_37d9ba(p); (p) = 0; }
#define RELEASE(p) if (p) { (p)->release(); (p) = 0; }

c_object *__stdcall function_37b16f(c_object *object);   // adds a reference; null stays null
#define SHARE(type, p) ((type *)function_37b16f(p))

// ---- parameters

struct s_vector { float x, y, z; };

struct s_listener_values          // 0x48 bytes
{
	s_vector position;            // 0x0
	s_vector velocity;            // 0xc
	s_vector front;               // 0x18
	s_vector top;                 // 0x24
	float distance_factor;        // 0x30
	float rolloff_factor;         // 0x34
	float doppler_factor;         // 0x38
};

struct s_listener                 // 0x50 bytes
{
	dword dirty;
	dword dirty_4;
	s_listener_values values;     // 0x8
	s_vector right;               // 0x44
};

struct s_reverb_values            // 0x30 bytes, the public listener reverb
{
	long field_0;
	long field_4;
	float field_8;
	float field_c;
	float field_10;
	long field_14;
	float field_18;
	long field_1c;
	float field_20;
	float field_24;
	float field_28;
	float field_2c;
};

struct s_reverb { dword dirty; s_reverb_values values; };

struct s_voice_reverb_values      // 0x24 bytes, the public buffer reverb
{
	long field_0;
	long field_4;
	long field_8;
	float field_c;
	float field_10;
	long field_14;
	float field_18;
	float field_1c;
	float field_20;
};

struct s_voice_reverb { dword dirty; s_voice_reverb_values values; };

struct s_voice_3d_values          // 0x48 bytes
{
	s_vector position;            // 0x0
	s_vector velocity;            // 0xc
	dword inside_cone;            // 0x18
	dword outside_cone;           // 0x1c
	s_vector cone_orientation;    // 0x20
	long cone_outside_volume;     // 0x2c
	float min_distance;           // 0x30
	float max_distance;           // 0x34
	dword mode;                   // 0x38, 2 = off
	float distance_factor;        // 0x3c
	float rolloff_factor;         // 0x40
	float doppler_factor;         // 0x44
};

struct s_voice_3d                 // 0x7c bytes
{
	dword dirty;
	dword dirty_4;
	s_voice_3d_values values;     // 0x8
	float *rolloff_points;        // 0x50
	dword rolloff_count;          // 0x54
	dword flags;                  // 0x58
	s_vector offset;              // 0x5c, from the listener
	float distance;               // 0x68
	float field_6c;
	float cone_angle;             // 0x70
	float azimuth;                // 0x74
	float elevation;              // 0x78
};

struct s_voice_space : s_voice_3d // 0xa4 bytes: all that a voice in space needs
{
	s_voice_reverb reverb;        // 0x7c
};

struct s_voice_3d_result          // 0x38 bytes: what the parameters come to in the units of the processor
{
	dword dirty;
	long distance_volume;         // 0x4
	long cone_volume;             // 0x8
	long front_volume;            // 0xc
	long rear_volume;             // 0x10
	long field_14;
	long field_18;
	long field_1c;
	long field_20;
	long doppler_pitch;           // 0x24
	float azimuth;                // 0x28
	float elevation;              // 0x2c
	long field_30;
	long field_34;
};

struct s_mixbin_volume { dword mixbin; long volume; };
struct s_mixbins { dword count; s_mixbin_volume *entries; };

struct s_effect_map { dword field_0, field_4; };

struct s_wave_format              // the public wave format header
{
	word tag;
	word channels;
	dword rate;
	dword bytes_per_second;
	word block_size;
	word bits;
	word extra_size;
	word samples_per_block;
	dword channel_mask;
};

struct s_voice_format             // 0xc bytes
{
	word tag;
	byte channels;
	byte bits;
	dword rate;
	dword field_8;
};

struct s_segment { dword position; dword value; };

// ---- settings

class c_buffer;

// @symbol ??_7c_device_settings@@6B@ 0x4170e4
// @symbol ??_Gc_device_settings@@UAEPAXI@Z 0x37ccf9
// @symbol ??0c_device_settings@@QAE@XZ 0x37cc6a
class c_device_settings : public c_object      // 0xb4 bytes
{
public:
	s_effect_map effect_map;      // 0x8
	byte headroom[32];            // 0x10, one per mix bin
	s_listener listener;          // 0x30
	s_reverb reverb;              // 0x80

	c_device_settings();
	void function_37a110(const s_effect_map *map);
};

// @symbol ??_7c_voice_settings@@6B@ 0x417130
// @symbol ??_Gc_voice_settings@@UAEPAXI@Z 0x37cdaf
// @symbol ??1c_voice_settings@@UAE@XZ 0x37c7d8
class c_voice_settings : public c_object       // 0xbc bytes
{
public:
	dword flags;                  // 0x8
	s_voice_format format;        // 0xc
	long pitch;                   // 0x18
	long volume;                  // 0x1c
	long headroom;                // 0x20
	dword mixbin_count;           // 0x24
	byte mixbins[8];              // 0x28
	long volumes[32];             // 0x30, one per mix bin
	c_buffer *output;             // 0xb0
	s_voice_space *voice_3d;      // 0xb4
	union
	{
		dword *envelopes;         // 0xb8, 0x38 bytes
		s_voice_3d_result *result_3d;   // the same
	};

	virtual ~c_voice_settings();
	dword block_size() const { return (dword)format.bits * format.channels / 8; }
	void function_37a4db(const s_mixbins *volumes);
	void function_37a500(dword mixbin);
	void function_37bc89(const s_mixbins *mixbins);
	void function_37bd54(c_buffer *output);
	HRESULT function_37cdca(dword flags, const s_wave_format *format, const s_mixbins *mixbins);
	long function_37c825(const s_wave_format *format, long set_mixbins);
};

struct s_buffer_description { dword size; dword flags; dword bytes; const s_wave_format *format; const s_mixbins *mixbins; dword input_mixbin; };   // 0x18 bytes

// @symbol ??_7c_buffer_settings@@6B@ 0x41718c
// @symbol ??_Gc_buffer_settings@@UAEPAXI@Z 0x37d4a3
// @symbol ??1c_buffer_settings@@UAE@XZ 0x37cecc
class c_buffer_settings : public c_voice_settings   // 0xe0 bytes
{
public:
	void *data;                   // 0xbc
	dword size;                   // 0xc0
	dword play_start;             // 0xc4
	dword play_length;            // 0xc8
	dword loop_start;             // 0xcc
	dword loop_length;            // 0xd0
	dword input_mixbin;           // 0xd4
	s_segment *segments;          // 0xd8
	dword segment_count;          // 0xdc

	c_buffer_settings() {}
	virtual ~c_buffer_settings();
	HRESULT function_37a68d(dword count, const s_segment *segments);
	void function_37c1b3(dword start, dword length);
	HRESULT function_37c8ab(void *data, dword size);
	HRESULT function_37cef1(const s_buffer_description *description);
};

struct s_stream_description { dword flags; dword packet_count; const s_wave_format *format; dword field_c; dword field_10; const s_mixbins *mixbins; };   // 0x18 bytes

// @symbol ??_7c_stream_settings@@6B@ 0x41719c
// @symbol ??_Gc_stream_settings@@UAEPAXI@Z 0x37d03d
class c_stream_settings : public c_voice_settings   // 0xc8 bytes
{
public:
	dword packet_count;           // 0xbc
	dword field_c0;
	dword field_c4;

	c_stream_settings() {}
	virtual ~c_stream_settings() {}
	HRESULT function_37d05e(const s_stream_description *description);
};

// ---- the hardware side

// Registers of the audio processor (0xfe8...) and of the codec's bus master (0xfec...).
#define APU(offset) (*(volatile dword *)(0xfe800000 + (offset)))
#define CODEC(offset) (*(dword *)(0xfec00000 + (offset)))
#define CODEC_WORD(offset) (*(word *)(0xfec00000 + (offset)))
#define CODEC_BYTE(offset) (*(byte *)(0xfec00000 + (offset)))
#define APU_WAIT(bytes) while ((APU(0x20010) & ~3) < (bytes)) {}   // until the queue of the front end has room

// memory shared with the processor: 0 and 1 the two signal processors' scratch, 3 the voices, 4 the notifications
struct s_shared_memory { void *address; dword physical; dword size; dword owned; };   // owned: not given to the shared heap
extern s_shared_memory data_387280[16];

struct s_page_entry { dword address; dword control; };   // what the processor reads of a page

void *__stdcall function_37d88c(dword tag, dword size, long zero);
void __stdcall function_37d8d3(void *block);
void *__stdcall function_37d8eb(dword size, dword alignment, dword protection, long zero);   // contiguous
void __stdcall function_37d93a(void *block);

// the memory of one of the two signal processors
class c_signal_processor                       // 0x28 bytes
{
public:
	dword end;                    // 0x0, scratch pages: all
	dword reserved;               // 0x4, and those at the end that are still free
	long kind;                    // 0x8, 1 = the effects, 0 = the encoder
	s_shared_memory *page_table;  // 0xc
	s_shared_memory *memory;      // 0x10
	s_shared_memory scratch;      // 0x14, more memory for the effects
	dword field_24;

	c_signal_processor(long kind);
	dword first() const { return end - reserved; }
	void *operator new(unsigned int size) { return function_37d952(object_tag, size, 1); }
	void function_383c46();
	void function_383c74(dword reserved);
	void function_383d27(const struct s_block *blocks, dword count, dword *offset);
	void function_383d79(dword offset, const void *data, dword size);
	HRESULT function_383da1(dword size);
};

struct s_block : s_shared_memory {};
void __stdcall function_385464(dword index, const dword **data, dword *count);
dword __stdcall function_38545e();
dword __stdcall function_384588(void *address, dword size, dword *offset, dword *contiguous);
dword __stdcall function_3845ff(void **address, dword *size, dword *used);
HRESULT __stdcall function_38463c(s_shared_memory *memory, dword alignment, dword protection);
long __stdcall function_384c1f();
long __stdcall function_384c4c();
long __stdcall function_384cb0(dword number, word value);

void __stdcall function_383e79(qword seed, void *out, dword size);
void __stdcall function_383ef2(void *key);
long __stdcall function_383f1f(void *vector, byte *in, dword size, byte *out, long own_vector);

// one direction of the codec's bus master
struct s_sample_block { dword address; dword count : 16; dword reserved : 14; dword field_4_30 : 1; dword field_4_31 : 1; };
class c_output_channel                         // 0x30 bytes
{
public:
	dword index;                  // 0x0
	dword position;               // 0x4
	class c_output *output;       // 0x8
	dword flags;                  // 0xc
	void (__stdcall *callback)(dword);   // 0x10
	dword callback_value;         // 0x14
	s_sample_block *blocks;       // 0x18
	dword blocks_physical;        // 0x1c
	void *buffer;                 // 0x20
	byte count;                   // 0x24
	byte first;                   // 0x25
	dword control;                // 0x28, of the digital output
	dword field_2c;               // 0x2c

	OBJECT_NEW
	c_output_channel(dword in_index, class c_output *in_output) : index(in_index), control(0x2000000) { output = in_output; }

	void function_384ce5();
	void function_384d14(byte first, byte count, long set_first, long set_last);
	void function_384da4(dword value);
	void function_384dd5(dword bytes);
	void function_384e79(dword address, dword size);
	void function_384f0a();
	void function_384f7c(long reset);
	void function_384fca(dword bytes);
	HRESULT function_385024(dword flags, void (__stdcall *callback)(dword), dword callback_value);
	void function_3850c6();
	void function_385114();
};

class c_output                                 // 0x3c bytes
{
public:
	c_output_channel *channels[2];   // 0x0, the analog and the digital output
	dword flags;                  // 0x8
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0xc
	KDPC dpc;                     // 0x1c
	struct { byte seen, done; } interrupts[2];   // 0x38

	c_output();
	~c_output();
	void function_384c9c();
	HRESULT function_384ccd();
	HRESULT function_384e11(dword index, c_output_channel **out);
	dword function_38516b();
	void function_38523f();
	void function_3852b5(dword index);
	void function_3852f4();
	HRESULT function_38537f(dword flags);
};

// turns the output into the encoded stream for a digital receiver
class c_encoder                                // 0xc bytes
{
public:
	c_signal_processor *processor;   // 0x0
	class c_effects *effects;     // 0x4
	dword *settings;              // 0x8

	OBJECT_NEW
	c_encoder();
	dword *function_38550f();
	void function_385513(dword offset);
	void function_38558a(dword address, dword size);
	void function_3855b2(dword address, dword size);
	void function_3855f7();
	void function_385614(class c_effects *effects);
};

// @symbol ??_7c_hardware@@6B@ 0x4172c4
// @symbol ??_Gc_hardware@@UAEPAXI@Z 0x384b13
// @symbol ??0c_hardware@@QAE@PAVc_device_settings@@@Z 0x384721
// @symbol ??1c_hardware@@UAE@XZ 0x384744
// @symbol ??0c_output@@QAE@XZ 0x384c17
// @symbol ??1c_output@@QAE@XZ 0x385372
// @symbol ??0c_encoder@@QAE@XZ 0x385502
// @symbol ??0c_signal_processor@@QAE@J@Z 0x383c2c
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
	HRESULT function_383fee();
	HRESULT function_3840c1();
	HRESULT function_384200();
	HRESULT function_3843a4();
	void function_38445d(long on);
	void function_384494(long on);
	void function_3844cb(dword mode);
	void function_384526(dword mode);
	void function_38467b();
	HRESULT function_3846f5();
	HRESULT function_3847e9();
	HRESULT function_3848b6();
	long function_384a36(long wait);
	void function_384b2e();
	HRESULT function_384bab();
};

struct s_pages                    // memory the processor may read
{
	s_list entry;                 // 0x0
	word first;                   // 0x8
	word count;                   // 0xa
	dword references;             // 0xc
	dword base;                   // 0x10
};

// the page table of the voices: which entries are free and what the others show
// @symbol ??_7c_page_pool@@6B@ 0x417240
// @symbol ??_Gc_page_pool@@UAEPAXI@Z 0x3806a3
// @symbol ??0c_page_pool@@QAE@XZ 0x38025a
// @symbol ??1c_page_pool@@UAE@XZ 0x38027a
class c_page_pool                              // 0x20 bytes
{
public:
	s_list ranges;                // 0x4
	s_list unused;                // 0xc
	s_pages *entries;             // 0x14
	s_pages *largest;             // 0x18, of the free ranges
	dword *free_count;            // 0x1c

	c_page_pool();
	virtual ~c_page_pool();
	s_pages *function_3801fd(s_pages *range, word first, word count, s_list *list);
	HRESULT function_38029c(word count);
	s_pages *function_380327(dword base, word count);
	s_pages *function_3803f8(s_pages *range, s_pages *next);
	s_pages *function_3806be(void *data, dword size);
	void function_38074d(s_pages *range);
	void function_38085d(s_pages *range);
};

struct s_heap_block                            // 0x10 bytes before the memory
{
	s_list entry;                 // 0x0
	dword size;                   // 0x8, with this header
	dword tag;                    // 0xc, 0 = free
};

struct s_heap_region                           // 0xc bytes at the end of what the processor left
{
	s_list entry;                 // 0x0
	void *memory;                 // 0x8
};

// small blocks from what is left in the pages shared with the processor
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
	s_heap_block *function_380233(void *memory, dword size, s_list *list);
	long function_380523(void *memory, dword size, dword used);
	void *function_3805a7(dword size);
	s_heap_block *function_380688(s_heap_block *block, s_heap_block *next);
	void function_3807c4(void *memory);
};
extern c_shared_heap *data_38710c;

struct s_voice_registers                       // 0x80 bytes, a voice as the processor keeps it
{
	union
	{
		volatile dword field_00[32];
		struct { dword unknown_00[31]; volatile dword next_number : 16; volatile dword : 16; };   // 0x7c, the voice after this one
	};
};
extern s_voice_registers *data_3872b0;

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
	dword *field_58;              // 0x58, how many voices are free
	dword *field_5c;              // 0x5c, how many of those that are placed in space
	c_page_pool pages;            // 0x60
	dword flags;                  // 0x80
	volatile dword busy;          // 0x84, the lists below are being changed
	c_hardware_voice *voices[256];   // 0x88
	s_list active[3];             // 0x488, voices that run
	s_list ended;                 // 0x4a0, voices that came to their end
	s_list timers;                // 0x4a8, in the order of their time
	s_list events;                // 0x4b0, timers without a time
	dword interrupts;             // 0x4b8, not yet seen by the deferred procedure
	dword unknown_4bc;
	dword pending;                // 0x4c0
	dword unknown_4c4;
	KDPC dpc;                     // 0x4c8
	KTIMER timer;                 // 0x4e8
	KDPC timer_dpc;               // 0x510
	HAL_SHUTDOWN_REGISTRATION shutdown;   // 0x52c
	dword paused_count;           // 0x53c

	c_processor(c_device_settings *settings);
	virtual ~c_processor();
	HRESULT function_379ebc(void *image, dword size, void **description);
	void function_37e6d4();
	HRESULT function_37e737(c_hardware_voice *voice);
	void function_37e7c8(c_hardware_voice *voice);
	void function_37e835();
	void function_37e898();
	void function_37e93d();
	void function_37e9ab();
	void function_37ea92(dword voice);
	long function_37eae2(s_voice_timer *timer);
	void function_37eb07(s_voice_timer *timer);
	void function_37eb69();
	void function_37ebeb();
	HRESULT function_37ec93(dword headroom);
	HRESULT function_37ed0f(c_hardware_voice *voice);
	void function_37ed36(c_hardware_voice *voice);
	void function_37f010();
	void function_37f052(dword method, dword value);
	void function_37f0d3();
	long function_37f11a(s_voice_timer *timer);
	dword function_37f1f0();
	HRESULT function_37ecca(dword mixbin);
	HRESULT function_37ed47();
	void function_37ee86();
	void function_37f068(struct s_voice_timer *timer);
	long function_37f245(struct s_voice_timer *timer);
	HRESULT function_37f298();
};

struct s_effect_entry             // 0x20 bytes
{
	dword field_0;
	dword field_4;
	dword data;                   // 0x8
	dword size;                   // 0xc
	dword field_10;
	dword field_14;
	dword field_18;
	dword field_1c;
};
struct s_effects_layout { dword count; dword size; s_effect_entry entries[1]; };
struct s_effect_image { void *data; dword size; s_effect_image() : data(0), size(0) {} void *operator new(unsigned int size) { return function_37d952(object_tag, size, 1); } };
struct s_effect_header { dword field_0, field_4, field_8, field_c, field_10, field_14; };

// the program of the effects processor
// @symbol ??0c_effects@@QAE@XZ 0x37e195
// @symbol ??1c_effects@@QAE@XZ 0x37e455
class c_effects                                // 0x3c bytes
{
public:
	dword field_0;
	dword field_4;
	c_signal_processor *processor;   // 0x8
	s_effect_image *image;        // 0xc
	dword field_10;
	dword field_14;
	dword changed;                // 0x18, start of the parameters to take over
	dword changed_size;           // 0x1c
	s_effects_layout *description;   // 0x20
	s_effect_header header;       // 0x24

	OBJECT_NEW
	c_effects();
	~c_effects();
	void function_37e1b4();
	HRESULT function_37e229(byte *image);
	HRESULT function_37e39e(dword index, s_effect_entry **out);
	void function_37e42a(const struct s_block *blocks, dword count);
	void function_37e43e(const struct s_block *blocks, dword count);
	void function_37e3c5(dword start, dword size);
	HRESULT function_37e496(void *image, dword size, void **description);
	HRESULT function_37e52f(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT function_37e5d8(dword effect, dword offset, void *data, dword size);
};

struct s_reverb_filter { dword field_0, field_4, field_8; };
struct s_reverb_program          // 0x220 bytes, the state of the reverb effect
{
	byte unknown_00[0x10];
	dword flags;                  // 0x10
	byte unknown_14[0xa8 - 0x14];
	struct { dword start, end; } lines[14];   // 0xa8, the delay lines
	union
	{
		byte parameters[0x108];   // 0x118
		struct
		{
			dword taps[5];        // 0x118, in samples, as all up to 0x164
			dword tap;            // 0x12c
			struct { dword first, second; } pairs[4];   // 0x130
			dword field_150[4];
			dword field_160;
			long signs[4][2];     // 0x164, from here on 24-bit fractions
			dword field_184;
			dword field_188;
			dword field_18c[4];
			dword field_19c;
			dword field_1a0;
			dword field_1a4;
			s_reverb_filter filters[10];   // 0x1a8
		};
	};
};

class c_reverb_converter
{
	s_reverb_program *program;
public:
	void function_3831b5(float time);
	void function_383243(float volume);
	void function_38327c(float seconds);
	void function_38329a(float volume);
	void function_3832d2(float seconds);
	void function_38336c(float diffusion);
	void function_3833e9();
	void function_383436(long volume, long high_volume, float frequency, float rate, float *a, float *b);
	void function_3835e0(s_reverb_filter *out, dword samples, float decay, float ratio, float frequency);
	void function_38357f(long volume, float frequency);
	void function_3837ba(float decay, float ratio, float frequency);
	void function_3838a4(const s_reverb *reverb, s_reverb_program *program);
};

// what the processor writes about a voice into memory
struct s_notification             // 0x10 bytes
{
	qword time;                   // 0x0
	dword field_8;
	word field_c;
	byte field_e;
	byte state;                   // 0xf, 0x80 = nothing new, 1 = done
};

class c_notifier
{
public:
	s_notification *entries;
	dword count;

	c_notifier() : entries(0), count(0) {}
	long function_37f407(dword index);
	void clear() { entries = 0; count = 0; }
	void function_3808e4();
	void function_381a74(dword first, dword count);
	void function_381a92(word voice);
};

struct s_voice_timer              // 0x20 bytes, see c_hardware_buffer
{
	s_list entry;                 // 0x0
	dword flags;                  // 0x8
	class c_hardware_voice *voice;   // 0xc
	dword index;                  // 0x10
	dword value;                  // 0x14
	qword time;                   // 0x18
};

// Changes to a voice's flags in one instruction, because the interrupt changes them too. Callers that count on ecx surviving
// need a plain definition in front of them in the same file.
void __fastcall function_3808be(volatile word *flags, word set);
void __fastcall function_3824ea(volatile word *flags, word kept);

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
class c_hardware_voice : public c_object       // 0x80 bytes
{
public:
	c_processor *processor;       // 0x8
	word voices[3];               // 0xc, numbers of the hardware voices, one for each two channels
	volatile word flags;          // 0x12, 1 = has voices, 2 = runs, 0x444 = paused, 0x8000 = stops
	union
	{
		dword field_14;           // 0x14, from here on values of voice registers
		struct { dword : 16; dword channels : 5; dword : 4; dword loops : 1; dword : 1; dword stereo : 1; dword sample_size : 4; };
	};
	union
	{
		dword field_18;
		struct { dword envelope_release : 12; dword : 2; dword lfo_restarts : 1; dword lfo_2_restarts : 1; dword filter_mode : 2; dword filter_kind : 3; dword : 11; };
	};
	union
	{
		dword field_1c;
		struct { dword envelope_2_delay : 12; dword envelope_2_attack : 12; dword envelope_pitch : 8; };
	};
	union
	{
		dword field_20;
		struct { dword envelope_2_hold : 12; dword envelope_2_decay : 12; dword envelope_2_sustain : 8; };
	};
	union
	{
		dword field_24;
		struct { dword envelope_delay : 12; dword envelope_attack : 12; dword envelope_filter : 8; };
	};
	union
	{
		dword field_28;
		struct { dword envelope_hold : 12; dword envelope_decay : 12; dword envelope_sustain : 8; };
	};
	union
	{
		dword field_2c;
		struct { dword lfo_delay : 15; dword : 1; dword lfo_2_delay : 15; dword : 1; };
	};
	union
	{
		dword field_30;
		struct { dword envelope_2_release : 12; dword lfo_delta : 10; dword lfo_2_delta : 10; };
	};
	union
	{
		dword field_34;
		struct { byte lfo_pitch, lfo_filter, lfo_volume, lfo_2_pitch; };
	};
	union
	{
		dword field_38;
		struct { dword filter_0 : 16; dword filter_1 : 16; };
	};
	union
	{
		dword field_3c;
		struct { dword filter_2 : 16; dword filter_3 : 16; };
	};
	union
	{
		dword field_40;
		struct { dword : 24; dword envelope_mode : 4; dword envelope_2_mode : 4; };
	};
	s_list list_44;               // 0x44
	s_list list_4c;               // 0x4c
	s_list list_54;               // 0x54
	s_list list_5c;               // 0x5c
	byte voice_count;             // 0x64
	byte list_index;              // 0x65
	byte filter_set;              // 0x66, which of the voice's two places for head filters is used next
	c_notifier notifier;          // 0x68
	c_voice_settings *settings;   // 0x70
	LARGE_INTEGER stop_time;      // 0x78

	c_hardware_voice(c_processor *processor, c_voice_settings *settings);
	virtual ~c_hardware_voice();
	virtual HRESULT function_380900(dword);
	virtual HRESULT set_format();
	virtual dword poll() = 0;
	virtual long start_timer(dword index, qword time, dword value) = 0;
	virtual void stop_timer(dword index) = 0;
	virtual void handle(dword message, dword value) = 0;

	void function_37db87();
	dword function_37f425(dword bytes);
	dword function_37f43e(dword samples);
	void function_380a5e();
	void function_380ae6(dword *bins, dword *more_bins);
	void function_380b97(dword *volumes);
	void function_380deb(dword *pitch);
	void function_380e6d(byte *list, c_hardware_voice **after);
	void function_380ee1(long report);
	void function_3810bd();
	void function_3812e0(const s_voice_3d *voice, const s_voice_3d_result *result);
	void function_381e2a();
	void function_381122();
	void function_3811a6();
	HRESULT function_3811fa(dword flags);
	dword function_38185a();
	HRESULT function_381aa9();
	void function_381e0e();
	void function_381ef8(dword);
	void function_382303();
	HRESULT function_38144f(dword);
	HRESULT function_38157e(dword);
	HRESULT function_381710(dword);
	HRESULT function_3818e5(dword);
	HRESULT function_381c23();
	HRESULT function_381ce4();
	HRESULT function_381d7c();
	void function_382032();
	HRESULT function_3820b7();
	HRESULT function_3821c4();
};

// @symbol ??_7c_hardware_buffer@@6B@ 0x41727c
// @symbol ??_Gc_hardware_buffer@@UAEPAXI@Z 0x38314c
// @symbol ??1c_hardware_buffer@@UAE@XZ 0x38308f
// @symbol ??0c_hardware_buffer@@QAE@PAVc_processor@@PAVc_buffer_settings@@@Z 0x382b22
class c_hardware_buffer : public c_hardware_voice   // 0x158 bytes
{
public:
	c_buffer_settings *settings;  // 0x80
	struct s_pages *pages;        // 0x84
	s_voice_timer timers[6];      // 0x88
	dword position;               // 0x148, while the voice stands
	dword last_position;          // 0x14c, of the last look at the segments
	dword segment;                // 0x150, the next one that has not been passed
	dword address;                // 0x154, of the samples, as the processor sees them

	c_hardware_buffer(c_processor *processor, c_buffer_settings *settings);
	HRESULT function_382863(dword *);
	HRESULT function_3828d6(dword *status);
	HRESULT function_382918(dword *play, dword *write);
	HRESULT function_382d22(dword flags);
	HRESULT function_382dd2(dword);
	HRESULT function_382e62(dword position);
	HRESULT function_382f58();
	HRESULT function_382f7c();
	HRESULT function_38303b(dword, dword, dword);
	HRESULT function_38303b(qword time, dword flags);
	HRESULT function_3830cc(long);
	virtual ~c_hardware_buffer();
	virtual HRESULT set_format();
	virtual dword poll();
	virtual long start_timer(dword index, qword time, dword value);
	virtual void stop_timer(dword index);
	virtual void handle(dword message, dword value);
	void function_382a3e(dword position, dword signal);
	void function_382a9f();
	HRESULT function_382b7e();
	void function_382be3();
	void function_382c35();
	HRESULT function_382cd4();
	void function_382f96();
	void function_383074();
	void function_3824ee(dword offset);
	void function_382560();
	void function_3825a3(dword flags);
	void function_3826e4(dword position, dword flags);
};

struct s_packet                   // 0x18 bytes, the public one
{
	void *data;
	dword size;
	dword *done;                  // 0x8
	dword *status;                // 0xc
	void *context;                // 0x10, or an event
	qword *time;                  // 0x14
};
struct s_stream_packet            // 0x30 bytes
{
	s_list entry;                 // 0x0
	s_packet packet;              // 0x8
	dword position;               // 0x20
	dword status;                 // 0x24
	dword unknown_28[2];
};
struct s_stream_part { s_list packets; dword count; dword bytes; };

// @symbol ??_7c_hardware_stream@@6B@ 0x417210
// @symbol ??_Gc_hardware_stream@@UAEPAXI@Z 0x38014d
// @symbol ??1c_hardware_stream@@UAE@XZ 0x37fe5a
// @symbol ??0c_hardware_stream@@QAE@PAVc_processor@@PAVc_stream_settings@@@Z 0x37f925
class c_hardware_stream : public c_hardware_voice   // 0x198 bytes
{
public:
	c_stream_settings *settings;  // 0x80
	union
	{
		dword field_84;           // 0x84, value of a register: how the pieces of a part are read
		struct { dword piece_samples : 16; dword piece_size : 2; dword piece_channels : 5; dword piece_stereo : 1; dword : 8; };
	};
	s_stream_part parts[2];       // 0x88, played in turn
	s_list waiting;               // 0xa8
	s_list free;                  // 0xb0
	s_list finished;              // 0xb8
	s_stream_packet *packets;     // 0xc0
	dword unknown_c4[2];
	s_voice_timer timers[6];      // 0xd0
	dword part;                   // 0x190, the one that plays
	dword parts_filled;           // 0x194

	c_hardware_stream(c_processor *processor, c_stream_settings *settings);
	dword function_379eeb();
	HRESULT function_37f478();
	HRESULT function_37f591(dword *status);
	HRESULT function_37f9d0(qword time, dword flags);
	HRESULT function_37fb0e();
	void function_37fbfe(dword);
	HRESULT function_37ffa6(const void *packet);
	HRESULT function_380074(dword);
	virtual ~c_hardware_stream();
	long function_37f460();
	HRESULT function_37f51f(dword flags);
	void function_37f5eb();
	dword function_37f618(dword part, s_stream_packet *packet);
	void function_37f77b(dword part);
	void function_37f850(s_stream_packet *packet, dword status);
	void function_37f89c();
	long function_37fa09(dword part);
	void function_37fa70(s_list *list, dword status);
	void function_37fae6();
	void function_37fb3b(dword part, dword status);
	void function_37fcde();
	dword function_37fcee();
	virtual HRESULT set_format();
	virtual dword poll();
	virtual long start_timer(dword index, qword time, dword value);
	virtual void stop_timer(dword index);
	virtual void handle(dword message, dword value);
};

// ---- the public objects

class c_device;

// @symbol ??_7c_voice@@6B@ 0x417140
// @symbol ??_Gc_voice@@UAEPAXI@Z 0x37be51
// @symbol ??0c_voice@@QAE@PAVc_device@@@Z 0x37be27
// @symbol ??1c_voice@@UAE@XZ 0x37a56e
class c_voice : public c_object                // 0x1c bytes
{
public:
	class c_device *device;       // 0x8
	c_hardware_voice *voice;      // 0xc
	c_voice_settings *settings;   // 0x10
	s_list entry;                 // 0x14, among the voices of the device that are placed in space

	c_voice(class c_device *device);
	virtual ~c_voice();
	void __stdcall function_37be6c(c_hardware_voice *voice, c_voice_settings *settings);
	HRESULT __stdcall function_37a5bb(long pitch);
	HRESULT __stdcall function_37a5d4(long volume);
	HRESULT __stdcall function_37a5f0(dword);
	HRESULT __stdcall function_37a603(dword);
	HRESULT __stdcall function_37a616(dword);
	HRESULT __stdcall function_37a629(dword headroom);
	HRESULT __stdcall function_37a64c(const s_mixbins *volumes);
	HRESULT __stdcall function_37a669();
	HRESULT __stdcall function_37a67a(dword);
	HRESULT __stdcall function_37bf03(dword rate);
	HRESULT __stdcall function_37bf27(struct s_buffer *output);
	HRESULT __stdcall function_37bf7b(const s_mixbins *mixbins);
	HRESULT __stdcall function_37bf98(long volume, dword deferred);
	HRESULT __stdcall function_37bfcb(float distance, dword deferred);
	HRESULT __stdcall function_37bffe(float distance, dword deferred);
	HRESULT __stdcall function_37c031(float x, float y, float z, dword deferred);
	HRESULT __stdcall function_37c083(float factor, dword deferred);
	HRESULT __stdcall function_37c0b6(float factor, dword deferred);
	HRESULT __stdcall function_37c0e9(const s_voice_reverb_values *reverb, dword deferred);
};

// what the title holds: pointers into the objects below
struct s_device {};
HRESULT __stdcall function_37b6df(struct s_buffer *buffer, dword, dword, dword flags);
HRESULT __stdcall function_37b75b(struct s_buffer *buffer, dword *status);
HRESULT __stdcall function_37cc4a(struct s_buffer *buffer, void *data, dword size);
struct s_buffer
{
	HRESULT play(dword a, dword b, dword flags) { return function_37b6df(this, a, b, flags); }
	HRESULT get_status(dword *status) { return function_37b75b(this, status); }
	HRESULT set_data(void *data, dword size) { return function_37cc4a(this, data, size); }
};
struct s_stream_status { dword field_0, field_4, field_8, field_c; };
class __declspec(novtable) c_stream_interface
{
public:
	c_stream_interface() {}
	virtual dword __stdcall add_reference() = 0;
	virtual dword __stdcall release() = 0;
	virtual HRESULT __stdcall function_37abd5(s_stream_status *info) = 0;
	virtual HRESULT __stdcall function_37acd4(dword *status) = 0;
	virtual HRESULT __stdcall function_37ad25(const void *packet, const void *output) = 0;
	virtual HRESULT __stdcall function_37ac3c() = 0;
	virtual HRESULT __stdcall function_37ac89() = 0;
};

// @symbol ??_7c_buffer@@6B@ 0x417150
// @symbol ??_Gc_buffer@@UAEPAXI@Z 0x37c1ef
// @symbol ??0c_buffer@@QAE@PAVc_device@@@Z 0x37c1d7
// @symbol ?add_reference@c_buffer@@UAGKXZ 0x37a14f
// @symbol ?release@c_buffer@@UAGKXZ 0x37a795
// @symbol ??1c_buffer@@UAE@XZ 0x37a762
class c_buffer : public c_voice, public s_buffer    // 0x24 bytes
{
public:
	c_buffer_settings *buffer_settings;   // 0x1c
	c_hardware_buffer *hardware;  // 0x20

	c_buffer(class c_device *device);
	virtual ~c_buffer();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	HRESULT __stdcall function_37cf56(const s_buffer_description *description);
	HRESULT __stdcall function_37a7df(dword, dword, dword flags);
	HRESULT __stdcall function_37a830();
	HRESULT __stdcall function_37a87f(dword, dword, dword);
	HRESULT __stdcall function_37a8d8(dword *);
	HRESULT __stdcall function_37a929(dword *status);
	HRESULT __stdcall function_37a97a(dword *play, dword *write);
	HRESULT __stdcall function_37a9cf(dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags);
	HRESULT __stdcall function_37aab1(dword position);
	HRESULT __stdcall function_37b198(long volume);
	HRESULT __stdcall function_37b1e6(dword);
	HRESULT __stdcall function_37b234(dword headroom);
	HRESULT __stdcall function_37b282(const s_mixbins *volumes);
	HRESULT __stdcall function_37b2d0(dword);
	HRESULT __stdcall function_37c225(dword rate);
	HRESULT __stdcall function_37c273(const s_mixbins *mixbins);
	HRESULT __stdcall function_37c2c1(long volume, dword deferred);
	HRESULT __stdcall function_37c313(float distance, dword deferred);
	HRESULT __stdcall function_37c369(float distance, dword deferred);
	HRESULT __stdcall function_37c3bf(float x, float y, float z, dword deferred);
	HRESULT __stdcall function_37c426(float factor, dword deferred);
	HRESULT __stdcall function_37c47c(float factor, dword deferred);
	HRESULT __stdcall function_37c4d2(const s_voice_reverb_values *reverb, dword deferred);
	HRESULT __stdcall function_37c937(void *data, dword size);
};

// @symbol ??_7c_stream@@6Bc_stream_interface@@@ 0x417170
// @symbol ??_7c_stream@@6Bc_voice@@@ 0x417160
// @symbol ??_Ec_stream@@W3AEPAXI@Z 0x3321c5
// @symbol ?add_reference@c_stream@@W3AGKXZ 0x37b184
// @symbol ?release@c_stream@@W3AGKXZ 0x37b18e
// @symbol ??_Ec_stream@@UAEPAXI@Z 0x37c20a
// @symbol ??_Gc_stream@@UAEPAXI@Z 0x37c20a
// @symbol ??0c_stream@@QAE@PAVc_device@@@Z 0x37c9e5
// @symbol ?add_reference@c_stream@@UAGKXZ 0x37ab40
// @symbol ?release@c_stream@@UAGKXZ 0x37ab87
// @symbol ??1c_stream@@UAE@XZ 0x37ab02
class c_stream : public c_stream_interface, public c_voice   // 0x28 bytes
{
public:
	c_stream_settings *stream_settings;   // 0x20
	c_hardware_stream *hardware;  // 0x24

	c_stream(class c_device *device);
	virtual ~c_stream();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	virtual HRESULT __stdcall function_37abd5(s_stream_status *info);
	virtual HRESULT __stdcall function_37acd4(dword *status);
	virtual HRESULT __stdcall function_37ad25(const void *packet, const void *output);
	virtual HRESULT __stdcall function_37ac3c();
	virtual HRESULT __stdcall function_37ac89();
	HRESULT __stdcall function_37d097(const s_stream_description *description);
	HRESULT __stdcall function_37ad9c(dword);
	HRESULT __stdcall function_37aded(qword time, dword flags);
	HRESULT __stdcall function_37b31e(long pitch);
	HRESULT __stdcall function_37b370(long volume);
	HRESULT __stdcall function_37b3c2(dword);
	HRESULT __stdcall function_37b414(dword);
	HRESULT __stdcall function_37b466(dword);
	HRESULT __stdcall function_37b4b8(dword headroom);
	HRESULT __stdcall function_37b50a(const s_mixbins *volumes);
	HRESULT __stdcall function_37b55c(dword);
	HRESULT __stdcall function_37c524(s_buffer *output);
	HRESULT __stdcall function_37c576(const s_mixbins *mixbins);
};

extern c_device *data_387198;     // the only device

// @symbol ??_7c_device@@6B@ 0x417120
// @symbol ??_Gc_device@@UAEPAXI@Z 0x37bc6e
// @symbol ??0c_device@@QAE@XZ 0x37a132
// @symbol ?add_reference@c_device@@UAGKXZ 0x37a14f
// @symbol ?release@c_device@@UAGKXZ 0x37c70f
// @symbol ??1c_device@@UAE@XZ 0x37a196
class c_device : public c_object, public s_device   // 0x2c bytes
{
public:
	c_device_settings *settings;  // 0x8
	c_processor *processor;       // 0xc
	s_list voices;                // 0x10, the voices that are placed in space
	s_buffer *noise[4];           // 0x18
	void *noise_data;             // 0x28

	c_device();
	virtual ~c_device();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	HRESULT __stdcall function_37d5f1();
	HRESULT __stdcall function_37a1d0(s_stream_status *caps);
	HRESULT __stdcall function_37a23c(dword *configuration);
	HRESULT __stdcall function_37a289(void *image, dword size, const s_effect_map *map, void **description);
	HRESULT __stdcall function_37a2ed(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT __stdcall function_37a34f(dword effect, dword offset, void *data, dword size);
	HRESULT __stdcall function_37a3ae();
	HRESULT __stdcall function_37a3fe(dword mixbin, dword headroom);
	HRESULT __stdcall function_37a45d();
	void __stdcall function_37a4aa();
	HRESULT __stdcall function_37cd15();
	HRESULT __stdcall function_37d159(const s_buffer_description *description, s_buffer **out, void *);
	HRESULT __stdcall function_37d1f5(const s_stream_description *description, c_stream_interface **out, void *);
	HRESULT __stdcall function_37d286(float factor, dword deferred);
	HRESULT __stdcall function_37d2e5(float factor, dword deferred);
	HRESULT __stdcall function_37d344(float factor, dword deferred);
	HRESULT __stdcall function_37d3a3(float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred);
	HRESULT __stdcall function_37d430(float x, float y, float z, dword deferred);
};
