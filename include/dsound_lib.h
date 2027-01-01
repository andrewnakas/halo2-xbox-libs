// The sound library. Begin with c_device in dsound_device.h: with it the title makes the buffers and streams that it plays.
// This header has what all parts need: memory, lists, locks, units, objects. At its end it includes the others:
// dsound_parameters.h (3-D sound, reverb, formats, settings), dsound_hardware.h (the audio processor, its voices, the output) and
// dsound_device.h (the device, the buffers and the streams).
//
// Words that all comments use:
//   the title          the game
//   the processor      the console's audio processor
//   a voice            a buffer or a stream: something that plays samples
//   a processor voice  one of the 256 voices of the processor. A voice takes up to three of them, one for each two channels
//   the hardware side  the object that plays a buffer or a stream on the processor (c_hardware_voice and the classes made from it)
//   a mix bin          one of the 32 sums into which the processor mixes its voices
//   a frame            32 samples of each channel: the processor works on this many at a time
//   to signal          to set an event of the kernel, for which a thread of the title may wait
//   deferred procedure what the kernel calls soon after an interrupt, for work that the interrupt has left. It runs at a raised
//                      interrupt level: nothing may wait there
#pragma once
#include "xl.h"
#include "short_addresses.h"
#include <xboxkrnl/xboxkrnl.h>
#include "win32_values.h"
#include "console_records.h"
#include "media_objects.h"
#include "dsound_registers.h"

#define k_lock_pages   0        // the last parameter of MmLockUnlockBufferPages
#define k_unlock_pages 1

#include "layout_checks.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
}

// ---- results of the public functions, besides those in win32_values.h

#define k_dserr_invalidcall     0x88780032
#define k_dserr_nodriver        0x88780078

// ---- memory

#define k_page_mask  0xfff

enum { k_object_tag = 0x626f5344, k_data_tag = 0x61645344 };   // the kernel records a four-character tag with each block of its pool
enum { k_pool_block = 0x6c6f6f70, k_heap_block = 0x706f6c73 }; // the mark in front of a block of sound_allocate: where it came from

void *__stdcall sound_allocate(dword tag, dword size, long zero);
void __stdcall sound_free(void *block);
void *__stdcall sound_pool_allocate(dword tag, dword size, long zero);
void __stdcall sound_pool_free(void *block);
void *__stdcall sound_contiguous_allocate(dword size, dword alignment, dword protection, long zero);
void __stdcall sound_contiguous_free(void *block);

// Stands in the classes whose objects do not count their references: their memory is the library's too. `new` fills it with 0. It returns null if there
// is no memory, and throw() says so: without it a compiler may take for granted that there is an object.
#define OBJECT_MEMORY \
	void *operator new(size_t size) throw() { return sound_allocate(k_object_tag, size, 1); } \
	void operator delete(void *block) { sound_free(block); }
#define HRESULT_FROM_POINTER(p) ((p) ? 0 : E_OUTOFMEMORY)          // of memory that was just allocated

// Worded for the compiler: the references to the library's statistics are set by start-up code in the executable. That happens when
// an object with a constructor is in front of them, even if the constructor comes to nothing. The text is made up.
inline long debugging() { return 0; }
struct s_debug_setup
{
	s_debug_setup() { if (debugging()) DbgPrint("sound library\n"); }
};
CHECK_SIZE(s_debug_setup, 0x1);

// ---- lists: rings that go through the list itself, so an empty list points to itself

struct s_list
{
	s_list *next;
	s_list *prev;
};
CHECK_SIZE(s_list, 0x8);

// Puts an entry in front of another one. In front of the list itself is its end.
inline void list_insert_before(s_list *list, s_list *entry)
{
	entry->next = list;
	entry->prev = list->prev;
	entry->prev->next = entry;
	entry->next->prev = entry;
}

// Puts an entry at the end of a list. The same as list_insert_before, but for the order in which the pointers are stored: the
// executable has both.
inline void list_insert_tail(s_list *list, s_list *entry)
{
	entry->next = list;
	entry->prev = list->prev;
	list->prev = entry;
	entry->prev->next = entry;
}

// Puts an entry at the head of a list, or after another entry.
inline void list_insert_head(s_list *list, s_list *entry)
{
	entry->next = list->next;
	entry->prev = list;
	entry->next->prev = entry;
	entry->prev->next = entry;
}

#define LIST_INIT(entry) ((entry).next = (entry).prev = &(entry))   // an empty list, or an entry that is in none
s_list *__stdcall list_unlink(s_list *entry);
void __stdcall list_move_to_tail(s_list *list, s_list *entry);
s_list *__stdcall list_move_first(s_list *to, s_list *from);

// What the title can ask for with c_device::get_caps
extern dword g_free_voices, g_free_3d_voices;      // c_processor counts them
extern dword g_free_pages;                         // c_page_pool
extern dword g_pool_bytes, g_contiguous_bytes;     // memory.cpp

// ---- locks

extern RTL_CRITICAL_SECTION g_sound_lock;

// Set when the console shuts down or restarts. From then on the methods of the device, of buffers and of streams that take the
// lock do nothing. Those that return a value return E_FAIL, also in place of a number of references; c_device::run_events returns
// none, so its caller does not notice.
extern dword g_sound_shut_down;

long sound_take_lock();

// Holds the library's lock while it lives. At a raised interrupt level nothing may wait, so there it does without the lock.
class c_library_lock
{
	dword locked;
public:
	c_library_lock() { locked = (byte)sound_take_lock(); }
	~c_library_lock() { if (locked) RtlLeaveCriticalSection(&g_sound_lock); }
};
CHECK_SIZE(c_library_lock, 0x4);

#define k_dpc_object 0x13                       // KDPC::Type once the object has been initialized; the library spoils it at the end

inline dword in_deferred_call() { __asm mov eax, fs:[0x58] }           // not 0 while a deferred procedure runs

// The two classes below have their bodies here because the compiler looks into them: their callers rely on which
// registers they leave alone and on whether they use `this`.

// Raises the interrupt level to that of deferred procedures and back. In between no other thread and no deferred procedure runs, so
// this protects the data that they share.
// @symbol ?raise@c_irql_level@@QAEXXZ 0x379c90
// @symbol ?lower@c_irql_level@@QAEXXZ 0x379cb2
class c_irql_level
{
protected:
	byte old_irql;               // saved only when raised is set
	dword raised;
public:
	c_irql_level() : raised(0) {}

	__declspec(noinline) void raise()
	{
		raised = current_irql() < DISPATCH_LEVEL;
		if (raised)
			old_irql = KfRaiseIrql(DISPATCH_LEVEL);
	}
	__declspec(noinline) void lower()
	{
		if (raised)
		{
			KfLowerIrql(old_irql);
			raised = 0;
		}
	}
};
CHECK_SIZE(c_irql_level, 0x8);

// keeps the interrupt level raised while it lives
class c_irql_lock : public c_irql_level
{
public:
	c_irql_lock() { raise(); }
	~c_irql_lock() { lower(); }
};
CHECK_SIZE(c_irql_lock, 0x8);

extern long g_fpu_saves;                      // how many of these objects want the state kept at the moment
extern KFLOATING_SAVE g_fpu_state;

// Lets a deferred procedure calculate with floating point numbers while it lives: it keeps the state of the code that was
// interrupted. Does nothing for other callers.
// @symbol ?save@c_fpu_state@@QAEXXZ 0x379cc9
// @symbol ?restore@c_fpu_state@@QAEXXZ 0x379cee
class c_fpu_state
{
public:
	c_fpu_state() { save(); }
	~c_fpu_state() { restore(); }

	__declspec(noinline) void save()
	{
		if (in_deferred_call() && g_fpu_saves++ == 0)
			KeSaveFloatingPointState(&g_fpu_state);
	}
	__declspec(noinline) void restore()
	{
		if (in_deferred_call() && --g_fpu_saves == 0)
			KeRestoreFloatingPointState(&g_fpu_state);
	}
};
CHECK_SIZE(c_fpu_state, 0x1);

// ---- units

// One over a constant, rounded to a float. The original multiplies by that number instead of dividing, which can give another last place. The cast is
// for compilers that calculate with floats as with doubles: they would not round it.
#define RECIPROCAL(constant)    ((float)(1.0f / (constant)))

#define k_pitch_octave          4096            // pitches: 0 = the processor's own rate, and this much more for each octave
#define k_lowest_pitch          (-32767)
#define k_highest_pitch         8191
#define k_volume_per_power_of_ten 2000.0f       // volumes are hundredths of a decibel: 20 decibels for each power of ten of the amplitude
#define k_processor_rate        48000           // samples of each channel a second

// fractions of 24 bits, the numbers of the signal processors: from -1 to just below 1
#define k_fraction_24_one       8388608.0       // what 1 would be: 2^23
#define k_fraction_24_largest   0x7fffff
#define k_fraction_24_lowest    0x800000        // -1
#define k_fraction_24_mask      0xffffff

// Returns the value, or the nearer end if it lies outside of the range from `low` to `high`.
inline long limit(long value, long low, long high) { return value < low ? low : value > high ? high : value; }

long __stdcall float_to_long(float value);               // reverb.cpp; the other three are in units.cpp
long __stdcall factor_to_volume(float factor);
long __stdcall factor_to_pitch(float factor);
long __stdcall rate_to_pitch(dword rate);

// ---- objects that count their references; the last one that is given back destroys the object

// @symbol ??_7c_object@@6B@ 0x4170e4
// @symbol ??_Gc_object@@UAEPAXI@Z 0x37ccf9
// @symbol ?add_reference@c_object@@UAGKXZ 0x379d0c
// @symbol ?release@c_object@@UAGKXZ 0x379d2a
// @symbol ?destroy@c_object@@UAGXXZ 0x379d19
// @symbol ??2c_object@@SAPAXI@Z 0x379c7f
class c_object
{
public:
	dword references;             // 0x4: release calls destroy on the change from 1 to 0

	c_object(dword count = 1) : references(count) {}
	virtual ~c_object() {}
	virtual dword __stdcall add_reference() { return ++references; }
	virtual dword __stdcall release();
	virtual void __stdcall destroy();

	void *operator new(size_t size) throw();                             // filled with 0, or null; memory.cpp
	void operator delete(void *block) { sound_free(block); }
};
CHECK_SIZE(c_object, 0x8);

// Both leave a null pointer alone and set any other to null afterward.
#define FREE(p) if (p) { sound_free(p); (p) = 0; }
#define RELEASE(p) if (p) { (p)->release(); (p) = 0; }

c_object *__stdcall object_add_reference(c_object *object);
#define SHARE(type, p) ((type *)object_add_reference(p))            // the same pointer, with one more reference

#include "dsound_parameters.h"
#include "dsound_hardware.h"
#include "dsound_device.h"
