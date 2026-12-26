// C runtime: the frame handler of C++ exceptions: finds the catch block for an exception, makes the object it catches,
// unwinds the frames in between and enters it.
// @flags /O1
#include "crt_lib.h"
#include "crt_eh.h"
#include "crt_thread.h"

// @symbol ?_CallMemberFunction1@@YGXPAX00@Z 0x32203a
// @symbol ?_CallMemberFunction2@@YGXPAX00H@Z 0x32203a
#pragma intrinsic(strcmp)

struct s_type_name { void *vtable; void *readable; char decorated[1]; };   // the start of a type_info

struct s_displacement             // how a pointer to a class becomes one to its base
{
	int offset;                   // 0x0
	int table_offset;             // 0x4: of the table of virtual bases, negative: none
	int entry_offset;             // 0x8: in that table
};

struct s_catchable_type           // a type that catches an exception
{
	unsigned int properties;      // 0x0: 1 plain data, 2 by reference only, 4 has virtual bases
	const s_type_name *type;      // 0x4
	s_displacement displacement;  // 0x8
	int size;                     // 0x14
	void *copy;                   // 0x18: the copy constructor
};

struct s_catchable_types { int count; const s_catchable_type *types[1]; };

struct s_throw_info               // what a throw passes on
{
	unsigned int attributes;      // 0x0: 1 const, 2 volatile
	void *destroy;                // 0x4
	void *forward;                // 0x8
	const s_catchable_types *types;                     // 0xc
};

struct s_catch                    // 0x10 bytes: one catch block
{
	unsigned int adjectives;      // 0x0: 1 const, 2 volatile, 8 reference, the sign: the object has no place of its own
	const s_type_name *type;      // 0x4
	int object_offset;            // 0x8: in the frame
	void *handler;                // 0xc
};

struct s_unwind_entry { int next; void *action; };

struct s_exception_pointers { EHExceptionRecord *record; void *context; };

extern "C"
{
	void *__cdecl _exception_info();
	int __cdecl _abnormal_termination();
	void __cdecl __FrameUnwindToState(EHRegistrationNode *, void *dispatcher, const _s_FuncInfo *, int state);
	void __cdecl __DestructExceptionObject(EHExceptionRecord *, unsigned char abnormal);
	int __cdecl function_3291fc(const void *, unsigned int);   // can be read
	int __cdecl function_329217(void *, unsigned int);         // can be written
}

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
int __cdecl _ValidateExecute(int (__stdcall *)());
void __stdcall _CallMemberFunction0(void *object, void *function);
void __stdcall _CallMemberFunction1(void *object, void *function, void *);
void __stdcall _CallMemberFunction2(void *object, void *function, void *, int);

#define CXX_CODE 0xe06d7363
#define IS_CXX(record) ((record)->code == CXX_CODE && (record)->count == 3 && (record)->magic == 0x19930520)
#define THROW_INFO(record) ((const s_throw_info *)(record)->throw_info)
#define CATCHES(entry) ((const s_catch *)(entry)->catches)
#define UNWIND_MAP(info) ((const s_unwind_entry *)(info)->unwind_map)

// a rethrow: the same exception without its description
__forceinline int is_rethrow(s_exception_pointers *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (IS_CXX(record) && record->throw_info == 0)
		return 1;
	else
		return 0;
}

#pragma auto_inline(off)

static int catches_326bc0(const s_catch *handler, const s_catchable_type *type, const s_throw_info *info)
{
	if (handler->type == 0 || handler->type->decorated[0] == 0)
		return 1;
	if (handler->type != type->type && strcmp(handler->type->decorated, type->type->decorated) != 0)
		return 0;
	if ((type->properties & 2) && !(handler->adjectives & 8))
		return 0;
	if ((info->attributes & 1) && !(handler->adjectives & 1))
		return 0;
	if ((info->attributes & 2) && !(handler->adjectives & 2))
		return 0;
	return 1;
}

// a C++ exception out of a destructor that runs because of another one ends the program
static int unwind_filter_326c32(s_exception_pointers *pointers)
{
	if (pointers->record->code != CXX_CODE)
		return 0;
	THREAD_STATE()->unwinding = 0;
	terminate();
}

extern "C" void __cdecl __FrameUnwindToState(EHRegistrationNode *node, void *, const _s_FuncInfo *info, int target)
{
	int state = node->state;
	int next;
	THREAD_STATE()->unwinding++;
	__try
	{
		while (state != target)
		{
			if (state <= -1 || state >= info->state_count)
				_inconsistency();
			next = UNWIND_MAP(info)[state].next;
			__try
			{
				if (UNWIND_MAP(info)[state].action != 0)
				{
					node->state = next;
					_CallSettingFrame(UNWIND_MAP(info)[state].action, node, 0x103);
				}
			}
			__except (unwind_filter_326c32((s_exception_pointers *)_exception_info()))
			{
			}
			state = next;
		}
	}
	__finally
	{
		if (THREAD_STATE()->unwinding > 0)
			THREAD_STATE()->unwinding--;
	}
	if (state != target)
		_inconsistency();
	node->state = state;
}

extern "C" void __cdecl __DestructExceptionObject(EHExceptionRecord *record, unsigned char abnormal)
{
	if (record != 0 && THROW_INFO(record)->destroy != 0)
	{
		__try
		{
			_CallMemberFunction0(record->object, THROW_INFO(record)->destroy);
		}
		__except (abnormal != 0)
		{
			terminate();
		}
	}
}

static void *to_base_326d63(void *object, const s_displacement *displacement)
{
	char *result = (char *)object + displacement->offset;
	if (displacement->table_offset >= 0)
		result += *(int *)(*(char **)((char *)object + displacement->table_offset) + displacement->entry_offset)
			+ displacement->table_offset;
	return result;
}

// runs a catch block; returns the address where the function goes on
static void *call_catch_326d82(EHExceptionRecord *record, EHRegistrationNode *node, void *context, const _s_FuncInfo *info,
	void *handler, int depth, unsigned long code)
{
	void *next = handler;
	int rethrown = 0;
	long saved_esp = ((long *)node)[-1];
	FrameInfo frame;
	FrameInfo *this_frame = _CreateFrameInfo(&frame, record->object);
	EHExceptionRecord *previous_exception = THREAD_STATE()->current_exception;
	void *previous_context = THREAD_STATE()->current_context;
	THREAD_STATE()->current_exception = record;
	THREAD_STATE()->current_context = context;
	__try
	{
		__try
		{
			next = _CallCatchBlock2(node, info, handler, depth, code);
		}
		__except (is_rethrow((s_exception_pointers *)_exception_info()))
		{
			const s_unwind_entry *unwind_map = UNWIND_MAP(info);
			int state = node->state;
			const _s_TryBlockMapEntry *tries = info->tries;
			unsigned int i;
			for (i = 0; i < info->try_count; i++)
			{
				if (state > tries[i].try_high && state <= tries[i].catch_high)
				{
					state = tries[i].try_high + 1;
					state = unwind_map[state].next;
					break;
				}
			}
			__FrameUnwindToState(node, 0, info, state);
			next = 0;
		}
	}
	__finally
	{
		((long *)node)[-1] = saved_esp;
		_FindAndUnlinkFrame(this_frame);
		THREAD_STATE()->current_exception = previous_exception;
		THREAD_STATE()->current_context = previous_context;
		if (IS_CXX(record) && !rethrown && next != 0 && IsExceptionObjectToBeDestroyed(record->object))
			__DestructExceptionObject(record, (unsigned char)_abnormal_termination());
	}
	return next;
}

// makes the object a catch block declares
static void make_object_326f29(EHExceptionRecord *record, EHRegistrationNode *node, const s_catch *handler,
	const s_catchable_type *type)
{
	void **object;
	if (handler->type == 0 || handler->type->decorated[0] == 0
		|| (handler->object_offset == 0 && !(handler->adjectives & 0x80000000)))
		return;
	if (handler->adjectives & 0x80000000)
		object = (void **)node;
	else
		object = (void **)((char *)node + handler->object_offset + 12);
	__try
	{
		if (handler->adjectives & 8)
		{
			if (function_3291fc(record->object, 1) && function_329217(object, 1))
			{
				*object = record->object;
				*object = to_base_326d63(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		else if (type->properties & 1)
		{
			if (function_3291fc(record->object, 1) && function_329217(object, 1))
			{
				memcpy(object, record->object, type->size);
				if (type->size == 4 && *object != 0)
					*object = to_base_326d63(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		else if (type->copy == 0)
		{
			if (function_3291fc(record->object, 1) && function_329217(object, 1))
				memcpy(object, to_base_326d63(record->object, &type->displacement), type->size);
			else
				_inconsistency();
		}
		else
		{
			if (function_3291fc(record->object, 1) && function_329217(object, 1)
				&& _ValidateExecute((int (__stdcall *)())type->copy))
			{
				if (type->properties & 4)
					_CallMemberFunction2(object, type->copy, to_base_326d63(record->object, &type->displacement), 1);
				else
					_CallMemberFunction1(object, type->copy, to_base_326d63(record->object, &type->displacement));
			}
			else
				_inconsistency();
		}
	}
	__except (1)
	{
		terminate();
	}
}

static void catch_it_3270a5(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, const s_catch *handler, const s_catchable_type *type, const _s_TryBlockMapEntry *entry,
	int depth, EHRegistrationNode *marker, unsigned char)
{
	void *next;
	if (type != 0)
		make_object_326f29(record, node, handler, type);
	if (marker == 0)
		_UnwindNestedFrames(node, record);
	else
		_UnwindNestedFrames(marker, record);
	__FrameUnwindToState(node, dispatcher, info, entry->try_low);
	node->state = entry->try_high + 1;
	next = call_catch_326d82(record, node, context, info, handler->handler, depth, 0x100);
	if (next != 0)
		_JumpToContinuation(next, node);
}

// an exception that is not from C++: for the translator, or for a catch (...)
static void find_for_foreign_32710c(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, int state, int depth, EHRegistrationNode *marker)
{
	unsigned int current, end;
	const _s_TryBlockMapEntry *entry;
	if (record->code == 0x80000003)
		return;
	if (THREAD_STATE()->translator != 0
		&& _CallSETranslator(record, node, context, dispatcher, info, depth, marker))
		return;
	for (entry = _GetRangeOfTrysToCheck(info, depth, state, &current, &end); current < end; current++, entry++)
	{
		if (state < entry->try_low || state > entry->try_high)
			continue;
		if (CATCHES(entry)[entry->catch_count - 1].type != 0
			&& CATCHES(entry)[entry->catch_count - 1].type->decorated[0] != 0)
			continue;
		catch_it_3270a5(record, node, context, dispatcher, info, &CATCHES(entry)[entry->catch_count - 1], 0, entry, depth,
			marker, 1);
	}
}

extern "C" void __cdecl function_3271ca(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, unsigned char recursive, int depth, EHRegistrationNode *marker)
{
	unsigned char rethrown = 0;
	int state = node->state;
	if (state < -1 || state >= info->state_count)
		_inconsistency();
	if (IS_CXX(record) && record->throw_info == 0)
	{
		if (THREAD_STATE()->current_exception == 0)
			return;
		record = THREAD_STATE()->current_exception;
		context = THREAD_STATE()->current_context;
		rethrown = 1;
		if (!function_3291fc(record, 1))
			_inconsistency();
		if (IS_CXX(record) && record->throw_info == 0)
			_inconsistency();
	}
	if (IS_CXX(record))
	{
		unsigned int current, end;
		const _s_TryBlockMapEntry *entry;
		const s_catch *handler;
		const s_catchable_type *const *type;
		int handlers, types;
		for (entry = _GetRangeOfTrysToCheck(info, depth, state, &current, &end); current < end; current++, entry++)
		{
			if (entry->try_low > state || state > entry->try_high)
				continue;
			handler = CATCHES(entry);
			for (handlers = entry->catch_count; handlers > 0; handlers--, handler++)
			{
				type = THROW_INFO(record)->types->types;
				for (types = THROW_INFO(record)->types->count; types > 0; types--, type++)
				{
					const s_catchable_type *thrown = *type;
					if (!catches_326bc0(handler, thrown, THROW_INFO(record)))
						continue;
					catch_it_3270a5(record, node, context, dispatcher, info, handler, thrown, entry, depth, marker, rethrown);
					goto next_entry;
				}
			}
next_entry:	;
		}
		if (recursive)
			__DestructExceptionObject(record, 1);
	}
	else
	{
		if (!recursive)
			find_for_foreign_32710c(record, node, context, dispatcher, info, state, depth, marker);
		else
			terminate();
	}
}
