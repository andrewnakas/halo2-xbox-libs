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

#define HRESULT_FROM_POINTER(p) ((p) ? 0 : 0x8007000e)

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

#define LIST_INIT(entry) ((entry).next = (entry).prev = &(entry))
void __stdcall function_379c60(s_list *entry);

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

// (assembly is inlined only if it stands before any `#pragma auto_inline(off)`)
inline byte current_irql() { __asm movzx eax, byte ptr fs:[0x24] }
inline dword current_dpc() { __asm mov eax, fs:[0x58] }

// The two classes below have their bodies here because the compiler looks into them: their callers rely on which
// registers they leave alone and on whether they use `this`.

// raises to dispatch level while it lives
class c_irql_lock
{
	byte old_irql;
	dword raised;
public:
	c_irql_lock() : raised(0) { function_379c90(); }
	~c_irql_lock() { function_379cb2(); }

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
	dword *envelopes;             // 0xb8, 0x38 bytes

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

	c_buffer_settings() {}        // the bodies are written out because generated ones are not inlined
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

// @symbol ??0c_processor@@QAE@PAVc_device_settings@@@Z 0x37e63c
class c_processor : public c_object            // 0x540 bytes
{
public:
	byte unknown_08[0x14 - 8];
	class c_effects *effects;     // 0x14
	byte unknown_18[0x80 - 0x18];
	dword flags;                  // 0x80
	byte unknown_84[0x540 - 0x84];

	c_processor(c_device_settings *settings);
	HRESULT function_379ebc(void *image, dword size, void **description);
	void function_37ebeb();
	HRESULT function_37ecca(dword mixbin);
	HRESULT function_37ed47();
	void function_37ee86();
	HRESULT function_37f298();
};

class c_effects
{
public:
	HRESULT function_37e3c5(long, long);
	HRESULT function_37e496(void *image, dword size, void **description);
	HRESULT function_37e52f(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT function_37e5d8(dword effect, dword offset, void *data, dword size);
};

struct s_reverb_program          // 0x220 bytes, the state of the reverb effect
{
	byte unknown_00[0x10];
	dword flags;                  // 0x10
	byte unknown_14[0x118 - 0x14];
	byte parameters[0x108];       // 0x118
};

class c_reverb_converter
{
	s_reverb_program *program;
public:
	void function_3833e9();
	void function_3838a4(const s_reverb *reverb, s_reverb_program *program);
};

class c_hardware_voice : public c_object
{
public:
	void function_37db87();
	HRESULT function_38144f(dword);
	HRESULT function_38157e(dword);
	HRESULT function_381710(dword);
	HRESULT function_3818e5(dword);
	HRESULT function_381c23();
	HRESULT function_381ce4();
	HRESULT function_381d7c();
	HRESULT function_382032();
	HRESULT function_3820b7();
	HRESULT function_3821c4();
};

// @symbol ??0c_hardware_buffer@@QAE@PAVc_processor@@PAVc_buffer_settings@@@Z 0x382b22
class c_hardware_buffer : public c_hardware_voice   // 0x158 bytes
{
public:
	byte unknown_08[0x158 - 8];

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
	HRESULT function_3830cc(long);
};

// @symbol ??0c_hardware_stream@@QAE@PAVc_processor@@PAVc_stream_settings@@@Z 0x37f925
class c_hardware_stream : public c_hardware_voice   // 0x198 bytes
{
public:
	byte unknown_08[0x80 - 8];
	c_stream_settings *settings;  // 0x80
	byte unknown_84[0x198 - 0x84];

	c_hardware_stream(c_processor *processor, c_stream_settings *settings);
	dword function_379eeb();
	HRESULT function_37f478();
	HRESULT function_37f591(dword *status);
	HRESULT function_37f9d0(qword time, dword flags);
	HRESULT function_37fb0e();
	void function_37fbfe(dword);
	HRESULT function_37ffa6(const void *packet);
	HRESULT function_380074(dword);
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
