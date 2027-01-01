// The C library: C++ exceptions, and the frames of functions with __try.
//
// The way of an exception: _CxxThrowException (exception_objects.cpp) hands it to the system. The system calls the handler of each
// handler frame, from the newest one outward, until one takes it. The handler of a C++ function is __CxxFrameHandler (frame_jumps.cpp);
// it finds a catch block, unwinds and runs it (frame_handler.cpp). That of a function with __try is _except_handler3 (try_frames.cpp).
//
// Words:
//   __try            how a C program handles exceptions of the system, an extension of the compiler. __try { } __finally { }: the second
//                    block runs in any case, also when an unwind leaves the first. __try { } __except (filter) { }: the second block,
//                    the handler, runs if the filter takes an exception out of the first
//   a filter         the expression in __except, with constants from excpt.h: EXCEPTION_EXECUTE_HANDLER (1) takes the exception,
//                    EXCEPTION_CONTINUE_SEARCH (0) leaves it to somebody further outward, and with EXCEPTION_CONTINUE_EXECUTION (-1)
//                    the program can resume there if the exception allows it
//   a handler frame  a record on the stack with the address of a handler. fs:[0] points to the newest one, and each one to the one
//                    before it. A function with catch blocks, with objects to destroy or with __try has one in its frame
//   to unwind        to leave functions before their end. The system calls the handlers of their frames once more, with a flag in the
//                    exception record; now they destroy objects and run __finally blocks
//   a state          a number that a C++ function keeps in its frame: which part of it runs. The tables that the compiler writes for
//                    the function (_s_FuncInfo) tell for each state which object to destroy next and which try blocks are around it.
//                    -1 is the state outside of all that
//   the context      the processor's registers at the time of the exception. The dispatcher context is memory of the system in which
//                    a handler can name another frame; the C++ functions only pass it on
//   the depth        how many running catch blocks of the function are around a place: they can be nested
//   a guard          a handler frame that is put in front of the function's own while a catch block or a translator runs
//   the marker       the guard in front of which an exception was thrown: frames are unwound only up to there. Null: up to the
//                    function's own handler frame
//   a translator     a function that can turn a system exception into a C++ exception during the search for a catch block.
//                    The search skips breakpoints and does not call the translator recursively. Each thread can have one
#pragma once
#include "crt_lib.h"
#include "layout_checks.h"

// @symbol _RtlUnwind@16 0x36d1dc
// @symbol _notify_unwind@4 0x320cd1
// @symbol __NLG_Notify 0x320cda

struct _s_TryBlockMapEntry        // 0x14 bytes: a try block. In the table the inner ones are in front of the outer ones
{
	int try_low;                  // its states: from this one
	int try_high;                 // ... up to this one
	int catch_high;               // the states of its catch blocks: from try_high + 1 up to this one
	int catch_count;
	const void *catches;          // s_catch, one for each catch block
};
CHECK_SIZE(_s_TryBlockMapEntry, 0x14);

struct _s_FuncInfo                // the tables of a function
{
	unsigned long magic;          // 0x0: the low 29 bits are k_cxx_magic
	int state_count;              // 0x4: number of entries in unwind_map
	const void *unwind_map;       // 0x8: s_unwind_entry for each state
	unsigned int try_count;       // 0xc
	const _s_TryBlockMapEntry *tries;   // 0x10
	unsigned int ip_count;        // 0x14: this one and the next are not used by the library
	const void *ip_map;
};
CHECK_SIZE(_s_FuncInfo, 0x1c);

struct EHRegistrationNode         // the handler frame of a C++ function. The function's esp is in front of it, its ebp is k_frame_offset above
{
	EHRegistrationNode *next;
	void *handler;
	int state;                    // index into unwind_map, or -1 outside all states
};
CHECK_SIZE(EHRegistrationNode, 0xc);

struct EHExceptionRecord          // the exception record of the system, with what C++ adds
{
	unsigned long code;           // 0x0: k_cxx_exception for a C++ throw
	unsigned long flags;          // 0x4: EXCEPTION_ bits. Any bit in k_exception_any_unwind selects unwinding
	EHExceptionRecord *nested;    // 0x8
	void *address;                // 0xc: where it happened
	unsigned long count;          // 0x10: of the arguments, which follow; C++ has three
	unsigned long magic;          // 0x14: k_cxx_magic, or higher for a newer form
	void *object;                 // 0x18: what was thrown
	const void *throw_info;       // 0x1c: s_throw_info; 0: `throw;`
};
CHECK_SIZE(EHExceptionRecord, 0x20);

struct _EXCEPTION_POINTERS { EHExceptionRecord *record; void *context; };       // from _exception_info(); a public name
CHECK_SIZE(_EXCEPTION_POINTERS, 0x8);

struct s_catch_guard              // the guard of a catch block; its handler is catch_guard_handler
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8: g_security_cookie
	const _s_FuncInfo *info;      // 0xc: of the function that the catch block belongs to
	EHRegistrationNode *node;     // 0x10: the handler frame of that function
	int depth;                    // 0x14: inside of the catch block
};
CHECK_SIZE(s_catch_guard, 0x18);

struct s_translator_guard         // the guard of a translator; its handler is translator_guard_handler
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8: g_security_cookie
	const _s_FuncInfo *info;      // 0xc
	EHRegistrationNode *node;     // 0x10
	int depth;                    // 0x14
	EHRegistrationNode *marker;   // 0x18
	void *esp_value;              // 0x1c: this one and the next are the registers of _CallSETranslator, which goes on with them
	void *ebp_value;              // 0x20
	int unwound;                  // 0x24: 1: the guard has seen an unwind, so the frames inside of it are gone
};
CHECK_SIZE(s_translator_guard, 0x28);

enum                              // exceptions of the system
{
	STATUS_BREAKPOINT = 0x80000003,
	k_cxx_exception = 0xe06d7363,   // the letters "msc" and 0xe0: from C++
	k_cxx_magic = 0x19930520,       // in the record and in the tables: the version of their form
	k_cxx_arguments = 3
};

enum                              // EHExceptionRecord::flags
{
	EXCEPTION_NONCONTINUABLE = 1,
	EXCEPTION_UNWINDING = 2,
	EXCEPTION_EXIT_UNWIND = 4,
	EXCEPTION_STACK_INVALID = 8,  // the handler frames are damaged
	k_exception_any_unwind = 0x66   // both unwinds, 0x20 (this is the frame where it ends) and 0x40 (it has met another unwind)
};

enum                              // what a handler returns
{
	_continue_execution = 0,
	_continue_search = 1,
	_collided_unwind = 3          // an unwind has met another one that was still under way
};

enum                              // what a debugger is told that a jump out of a block leads to (g_unwind_notice)
{
	_notice_except = 1,           // the handler of a __try
	_notice_after_catch = 2,      // where the function goes on after a catch block
	_notice_catch = 0x100,
	_notice_finally = 0x101,
	_notice_unwind = 0x103        // the call of a destructor
};

enum { k_frame_offset = 12 };       // from an EHRegistrationNode to ebp of its function

// Tells whether an exception comes from C++, in the form that this library knows. Records of a newer form have a higher number in
// `magic`, and count as foreign here; __InternalCxxFrameHandler hands them on if they name a handler of their own.
#define IS_CXX(record) ((record)->code == k_cxx_exception && (record)->count == k_cxx_arguments && (record)->magic == k_cxx_magic)

extern "C"
{
	extern unsigned long g_security_cookie;        // left out on purpose: a secret number, by which a frame shows that nothing has overwritten it

	void *__cdecl _exception_info();
	int __cdecl __InternalCxxFrameHandler(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
		const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);
	void __cdecl __FrameUnwindToState(EHRegistrationNode *node, void *dispatcher, const _s_FuncInfo *info, int target);
	void *__stdcall _CallSettingFrame(void *block, EHRegistrationNode *, unsigned long code);
	void __stdcall RtlUnwind(void *frame, void *resume, void *record, void *value);
	int __cdecl can_read(const void *, unsigned int);
	int __cdecl can_write(void *, unsigned int);
}

int __cdecl _ValidateExecute(int (__stdcall *)());
void __cdecl _inconsistency();
__declspec(noreturn) void __cdecl terminate();

void *__cdecl _CallCatchBlock2(EHRegistrationNode *, const _s_FuncInfo *, void *address, int depth, unsigned long code);
const _s_TryBlockMapEntry *__cdecl _GetRangeOfTrysToCheck(const _s_FuncInfo *, int depth, int state, unsigned int *first,
	unsigned int *after_last);
FrameInfo *__cdecl _CreateFrameInfo(FrameInfo *, void *object);
void __cdecl _FindAndUnlinkFrame(FrameInfo *);
int __cdecl IsExceptionObjectToBeDestroyed(void *);
void __stdcall _UnwindNestedFrames(EHRegistrationNode *, EHExceptionRecord *);
void __stdcall _JumpToContinuation(void *, EHRegistrationNode *);
int __cdecl _CallSETranslator(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
	const _s_FuncInfo *, int depth, EHRegistrationNode *marker);
