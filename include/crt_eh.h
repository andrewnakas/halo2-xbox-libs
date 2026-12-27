// C library: C++ exception handling. The compiler writes tables for each function that has objects to destroy or try blocks (_s_FuncInfo).
// Such a function counts in its frame which part of it runs: its state. The state says which objects exist and which try blocks are
// around. -1 is the state outside of everything. Catch blocks can be nested: how deep is the "depth" of many functions here.
#pragma once
#include "crt_lib.h"

// @symbol _RtlUnwind@16 0x36d1dc
// @symbol _notify_unwind@4 0x320cd1

struct _s_TryBlockMapEntry        // 0x14 bytes
{
	int try_low;                  // states of the guarded block
	int try_high;
	int catch_high;               // highest state inside of its catch blocks
	int catch_count;
	const void *catches;          // s_catch
};

struct _s_FuncInfo                // the tables of a function
{
	unsigned long magic;          // 0x0: CXX_MAGIC
	int state_count;              // 0x4
	const void *unwind_map;       // 0x8: s_unwind_entry for each state
	unsigned int try_count;       // 0xc
	const _s_TryBlockMapEntry *tries;   // 0x10
	unsigned int ip_count;        // 0x14: not used by this library
	const void *ip_map;
};

struct EHRegistrationNode         // the handler frame of such a function; its ebp is FRAME_OFFSET above, its esp stands in front
{
	EHRegistrationNode *next;
	void *handler;
	int state;
};

struct EHExceptionRecord          // the exception record of the system, with what C++ adds
{
	unsigned long code;           // 0x0
	unsigned long flags;          // 0x4: EXCEPTION_
	EHExceptionRecord *nested;    // 0x8
	void *address;                // 0xc
	unsigned long count;          // 0x10: of the arguments; the next three
	unsigned long magic;          // 0x14
	void *object;                 // 0x18
	const void *throw_info;       // 0x1c: s_throw_info; 0: `throw;`
};

struct s_exception_pointers { EHExceptionRecord *record; void *context; };      // from _exception_info()

struct s_catch_guard              // handler frame around a catch block
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8: g_security_cookie
	const _s_FuncInfo *info;      // 0xc
	EHRegistrationNode *node;     // 0x10
	int depth;                    // 0x14
};

struct s_translator_guard         // handler frame around the call of a translator
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8: g_security_cookie
	const _s_FuncInfo *info;      // 0xc
	EHRegistrationNode *node;     // 0x10
	int depth;                    // 0x14
	EHRegistrationNode *marker;   // 0x18: unwind up to this frame, not to `node`, if there is one
	void *esp_value;              // 0x1c
	void *ebp_value;              // 0x20
	int unwound;                  // 0x24: the frames inside of it are gone already
};

enum                              // exceptions of the system
{
	STATUS_BREAKPOINT = 0x80000003,
	CXX_EXCEPTION = 0xe06d7363,   // the letters "msc" and 0xe0: from C++
	CXX_MAGIC = 0x19930520,       // in the record and in the tables: the version of their form
	CXX_ARGUMENTS = 3
};

enum                              // EHExceptionRecord::flags
{
	EXCEPTION_NONCONTINUABLE = 1,
	EXCEPTION_UNWINDING = 2,
	EXCEPTION_EXIT_UNWIND = 4,
	EXCEPTION_STACK_INVALID = 8,  // the handler frames are damaged
	EXCEPTION_ANY_UNWIND = 0x66   // both unwinds, 0x20 (the frame where it ends) and 0x40 (it met another unwind)
};

enum                              // what a handler returns
{
	CONTINUE_EXECUTION = 0,
	CONTINUE_SEARCH = 1
};

enum { FRAME_OFFSET = 12 };       // from an EHRegistrationNode to ebp of its function

#define IS_CXX(record) ((record)->code == CXX_EXCEPTION && (record)->count == CXX_ARGUMENTS && (record)->magic == CXX_MAGIC)

extern "C"
{
	extern unsigned long g_security_cookie;

	void *__cdecl _exception_info();
	int __cdecl __InternalCxxFrameHandler(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
		const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);
	void __cdecl __FrameUnwindToState(EHRegistrationNode *, void *dispatcher, const _s_FuncInfo *, int state);
	void *__stdcall _CallSettingFrame(void *block, EHRegistrationNode *, unsigned long code);
	void __stdcall RtlUnwind(void *frame, void *resume, void *record, void *value);
	int __cdecl can_read(const void *, unsigned int);
	int __cdecl can_write(void *, unsigned int);
}

int __cdecl _ValidateExecute(int (__stdcall *)());
void __cdecl _inconsistency();
__declspec(noreturn) void __cdecl terminate();

void *__cdecl _CallCatchBlock2(EHRegistrationNode *, const _s_FuncInfo *, void *handler, int depth, unsigned long code);
const _s_TryBlockMapEntry *__cdecl _GetRangeOfTrysToCheck(const _s_FuncInfo *, int depth, int state, unsigned int *first,
	unsigned int *end);
FrameInfo *__cdecl _CreateFrameInfo(FrameInfo *, void *object);
void __cdecl _FindAndUnlinkFrame(FrameInfo *);
int __cdecl IsExceptionObjectToBeDestroyed(void *);
void __stdcall _UnwindNestedFrames(EHRegistrationNode *, EHExceptionRecord *);
void __stdcall _JumpToContinuation(void *, EHRegistrationNode *);
int __cdecl _CallSETranslator(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
	const _s_FuncInfo *, int depth, EHRegistrationNode *marker);
