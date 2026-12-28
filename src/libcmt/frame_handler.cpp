// The frame handler of C++ exceptions: finds the catch block for an exception, makes the object that it declares, unwinds the
// frames in between and enters it. Begin with __InternalCxxFrameHandler, at the end, which the handler of each function calls,
// then find_catch. The words are explained in crt_eh.h.
// @flags /O1
#include "crt_eh.h"
#include "layout_checks.h"

// @symbol ?_CallMemberFunction1@@YGXPAX00@Z 0x32203a
// @symbol ?_CallMemberFunction2@@YGXPAX00H@Z 0x32203a
#pragma intrinsic(strcmp)

struct s_type_name { void *vtable; void *readable; char decorated[1]; };   // the start of a type_info
CHECK_SIZE(s_type_name, 0xc);

struct s_displacement             // how a pointer to a class becomes one to its base
{
	int offset;                   // 0x0
	int table_offset;             // 0x4: of the table of virtual bases, negative: none
	int entry_offset;             // 0x8: in that table
};
CHECK_SIZE(s_displacement, 0xc);

struct s_catchable_type           // a type in whose form an exception can be caught
{
	unsigned int properties;      // 0x0: _type_..
	const s_type_name *type;      // 0x4
	s_displacement displacement;  // 0x8
	int size;                     // 0x14
	void *copy;                   // 0x18: the copy constructor
};
CHECK_SIZE(s_catchable_type, 0x1c);

enum e_type { _type_plain_data = 1, _type_by_reference_only = 2, _type_has_virtual_bases = 4 };

struct s_catchable_types { int count; const s_catchable_type *types[1]; };
CHECK_SIZE(s_catchable_types, 0x8);

typedef int (__cdecl *forward_handler)(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
	const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);

struct s_throw_info               // what a throw tells about its object
{
	unsigned int attributes;      // 0x0: _thrown_..
	void *destroy;                // 0x4: the destructor
	forward_handler forward;      // 0x8: searches in place of the frame handler, for exceptions of a newer form
	const s_catchable_types *types;                     // 0xc
};
CHECK_SIZE(s_throw_info, 0x10);

enum { _thrown_const = 1, _thrown_volatile = 2 };

struct s_catch                    // 0x10 bytes: one catch block
{
	unsigned int adjectives;      // 0x0: _catch_..
	const s_type_name *type;      // 0x4: 0, or an empty name: catch (...)
	int object_offset;            // 0x8: in the frame, 0: the object has no name
	void *handler;                // 0xc
};
CHECK_SIZE(s_catch, 0x10);

enum e_catch
{
	_catch_const = 1,
	_catch_volatile = 2,
	_catch_reference = 8,
	_catch_into_node = 0x80000000  // the object goes to the handler frame itself
};

struct s_unwind_entry { int next; void *action; };      // the state outside of this one, and the call of a destructor
CHECK_SIZE(s_unwind_entry, 0x8);

enum { k_cxx_magic_bits = 0x1fffffff };                   // of _s_FuncInfo::magic; the others are not looked at

enum                              // for _CallSettingFrame, which tells it to a debugger
{
	_code_catch = 0x100,
	_code_unwind = 0x103
};

extern "C"
{
	int __cdecl _abnormal_termination();
	void __cdecl __DestructExceptionObject(EHExceptionRecord *, unsigned char abnormal);
}

void __stdcall _CallMemberFunction0(void *object, void *function);
void __stdcall _CallMemberFunction1(void *object, void *function, void *);         // the same code: the arguments stay where they are
void __stdcall _CallMemberFunction2(void *object, void *function, void *, int);

#define IS_CATCH_ALL(handler) ((handler)->type == 0 || (handler)->type->decorated[0] == 0)
#define THROW_INFO(record) ((const s_throw_info *)(record)->throw_info)
#define CATCHES(entry) ((const s_catch *)(entry)->catches)
#define UNWIND_MAP(info) ((const s_unwind_entry *)(info)->unwind_map)

// A filter for `throw;`: the same exception without its description.
__forceinline int is_rethrow(s_exception_pointers *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (IS_CXX(record) && record->throw_info == 0)
		return 1;
	else
		return 0;
}

#pragma auto_inline(off)

// Does a catch block take an exception in the form of this type? The names must be equal, and const, volatile and "by reference
// only" must fit.
// @retail 0x326bc0
static int type_matches(const s_catch *handler, const s_catchable_type *type, const s_throw_info *info)
{
	if (IS_CATCH_ALL(handler))
		return 1;
	if (handler->type != type->type && strcmp(handler->type->decorated, type->type->decorated) != 0)
		return 0;
	if ((type->properties & _type_by_reference_only) && !(handler->adjectives & _catch_reference))
		return 0;
	if ((info->attributes & _thrown_const) && !(handler->adjectives & _catch_const))
		return 0;
	if ((info->attributes & _thrown_volatile) && !(handler->adjectives & _catch_volatile))
		return 0;
	return 1;
}

// A C++ exception out of a destructor that runs because of another one ends the program. Others go on (0).
// @retail 0x326c32
static int unwind_filter(s_exception_pointers *pointers)
{
	if (pointers->record->code != k_cxx_exception)
		return 0;
	_getptd()->unwinding = 0;
	terminate();
}

// Destroys the objects of a frame, from its current state down to `target`. A state outside of the tables ends the program.
// @retail 0x326c50
extern "C" void __cdecl __FrameUnwindToState(EHRegistrationNode *node, void *, const _s_FuncInfo *info, int target)
{
	int state = node->state;
	int next;
	_getptd()->unwinding++;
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
					_CallSettingFrame(UNWIND_MAP(info)[state].action, node, _code_unwind);
				}
			}
			__except (unwind_filter((s_exception_pointers *)_exception_info()))
			{
			}
			state = next;
		}
	}
	__finally
	{
		if (_getptd()->unwinding > 0)
			_getptd()->unwinding--;
	}
	if (state != target)
		_inconsistency();
	node->state = state;
}

// Destroys the object of an exception, if it has a destructor. An exception out of that ends the program when `abnormal` is
// set.
// @retail 0x326d1e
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

// From a pointer to an object to one of its bases.
// @retail 0x326d63
static void *adjust_pointer(void *object, const s_displacement *displacement)
{
	char *result = (char *)object + displacement->offset;
	if (displacement->table_offset >= 0)
		result += *(int *)(*(char **)((char *)object + displacement->table_offset) + displacement->entry_offset)
			+ displacement->table_offset;
	return result;
}

// Runs a catch block, and destroys the object of the exception behind it unless somebody still needs it. Returns the address
// where the function goes on, or 0 if the block ended with `throw;`: then the search goes on outside.
// @retail 0x326d82
static void *call_catch_block(EHExceptionRecord *record, EHRegistrationNode *node, void *context, const _s_FuncInfo *info,
	void *handler, int depth, unsigned long code)
{
	void *next = handler;
	int rethrown = 0;             // never set, as in the original; next = 0 says the same
	long saved_esp = ((long *)node)[-1];
	FrameInfo frame;
	FrameInfo *this_frame = _CreateFrameInfo(&frame, record->object);
	EHExceptionRecord *previous_exception = _getptd()->current_exception;
	void *previous_context = _getptd()->current_context;
	_getptd()->current_exception = record;
	_getptd()->current_context = context;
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
		_getptd()->current_exception = previous_exception;
		_getptd()->current_context = previous_context;
		if (IS_CXX(record) && !rethrown && next != 0 && IsExceptionObjectToBeDestroyed(record->object))
			__DestructExceptionObject(record, (unsigned char)_abnormal_termination());
	}
	return next;
}

// Makes the object that a catch block declares: a reference, a copy of the bits, or by the copy constructor. An exception on
// the way ends the program.
// @retail 0x326f29
static void build_catch_object(EHExceptionRecord *record, EHRegistrationNode *node, const s_catch *handler,
	const s_catchable_type *type)
{
	void **object;
	if (IS_CATCH_ALL(handler)
		|| (handler->object_offset == 0 && !(handler->adjectives & _catch_into_node)))
		return;
	if (handler->adjectives & _catch_into_node)
		object = (void **)node;
	else
		object = (void **)((char *)node + handler->object_offset + k_frame_offset);
	__try
	{
		if (handler->adjectives & _catch_reference)
		{
			if (can_read(record->object, 1) && can_write(object, 1))
			{
				*object = record->object;
				*object = adjust_pointer(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		else if (type->properties & _type_plain_data)
		{
			if (can_read(record->object, 1) && can_write(object, 1))
			{
				memcpy(object, record->object, type->size);
				if (type->size == sizeof(void *) && *object != 0)
					*object = adjust_pointer(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		else if (type->copy == 0)
		{
			if (can_read(record->object, 1) && can_write(object, 1))
				memcpy(object, adjust_pointer(record->object, &type->displacement), type->size);
			else
				_inconsistency();
		}
		else
		{
			if (can_read(record->object, 1) && can_write(object, 1)
				&& _ValidateExecute((int (__stdcall *)())type->copy))
			{
				if (type->properties & _type_has_virtual_bases)
					_CallMemberFunction2(object, type->copy, adjust_pointer(record->object, &type->displacement), 1);
				else
					_CallMemberFunction1(object, type->copy, adjust_pointer(record->object, &type->displacement));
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

// Enters a catch block: makes its object, unwinds the frames in between and the try block, runs it, and goes on behind it.
// Returns only if the block ended with `throw;`.
// @retail 0x3270a5
static void catch_exception(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, const s_catch *handler, const s_catchable_type *type, const _s_TryBlockMapEntry *entry,
	int depth, EHRegistrationNode *marker, unsigned char)                // the last one, "thrown again", is not used
{
	void *next;
	if (type != 0)
		build_catch_object(record, node, handler, type);
	if (marker == 0)
		_UnwindNestedFrames(node, record);
	else
		_UnwindNestedFrames(marker, record);
	__FrameUnwindToState(node, dispatcher, info, entry->try_low);
	node->state = entry->try_high + 1;
	next = call_catch_block(record, node, context, info, handler->handler, depth, _code_catch);
	if (next != 0)
		_JumpToContinuation(next, node);
}

// An exception that is not from C++ (a breakpoint is left alone): offers it to the thread's translator, then to each catch
// (...) around the current state.
// @retail 0x32710c
static void find_foreign_catch(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, int state, int depth, EHRegistrationNode *marker)
{
	unsigned int current, end;
	const _s_TryBlockMapEntry *entry;
	if (record->code == STATUS_BREAKPOINT)
		return;
	if (_getptd()->translator != 0
		&& _CallSETranslator(record, node, context, dispatcher, info, depth, marker))
		return;
	for (entry = _GetRangeOfTrysToCheck(info, depth, state, &current, &end); current < end; current++, entry++)
	{
		if (state < entry->try_low || state > entry->try_high)
			continue;
		if (CATCHES(entry)[entry->catch_count - 1].type != 0
			&& CATCHES(entry)[entry->catch_count - 1].type->decorated[0] != 0)
			continue;
		catch_exception(record, node, context, dispatcher, info, &CATCHES(entry)[entry->catch_count - 1], 0, entry, depth,
			marker, 1);
	}
}

// Looks for a catch block that takes the exception, and enters it. Returns if this function has none. For `throw;` it takes the
// exception that is being handled. `recursive`: thrown by a translator.
// @retail 0x3271ca
extern "C" void __cdecl find_catch(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, unsigned char recursive, int depth, EHRegistrationNode *marker)
{
	unsigned char rethrown = 0;
	int state = node->state;
	if (state < -1 || state >= info->state_count)
		_inconsistency();
	if (IS_CXX(record) && record->throw_info == 0)
	{
		if (_getptd()->current_exception == 0)
			return;
		record = _getptd()->current_exception;
		context = _getptd()->current_context;
		rethrown = 1;
		if (!can_read(record, 1))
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
					if (!type_matches(handler, thrown, THROW_INFO(record)))
						continue;
					catch_exception(record, node, context, dispatcher, info, handler, thrown, entry, depth, marker, rethrown);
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
			find_foreign_catch(record, node, context, dispatcher, info, state, depth, marker);
		else
			terminate();
	}
}

// What the frame handler does: destroys the objects of the frame during an unwind, else looks for a catch block. Always returns
// _continue_search, unless a handler of the exception itself decides.
// @retail 0x3273a9
extern "C" int __cdecl __InternalCxxFrameHandler(EHExceptionRecord *record, EHRegistrationNode *node, void *context,
	void *dispatcher, const _s_FuncInfo *info, int depth, EHRegistrationNode *marker, int recursive)
{
	if ((info->magic & k_cxx_magic_bits) != k_cxx_magic)
		_inconsistency();
	if (record->flags & k_exception_any_unwind)
	{
		if (info->state_count != 0 && depth == 0)
			__FrameUnwindToState(node, dispatcher, info, -1);
	}
	else if (info->try_count != 0)
	{
		if (record->code == k_cxx_exception && record->magic > k_cxx_magic)
		{
			forward_handler forward = THROW_INFO(record)->forward;
			if (forward != 0)
				return forward(record, node, context, dispatcher, info, depth, marker, (unsigned char)recursive);
		}
		find_catch(record, node, context, dispatcher, info, recursive, depth, marker);
	}
	return _continue_search;
}
