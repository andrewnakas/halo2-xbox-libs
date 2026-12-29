// C++ exceptions: finds the catch block for an exception, makes the object that it declares, unwinds the frames in between and runs
// it. Begin with __InternalCxxFrameHandler, at the end, which the handler of every function calls, then find_catch. The words are
// explained in crt_eh.h.
// @flags /O1 /Ob1
#include "crt_eh.h"
#include <excpt.h>
#include "layout_checks.h"

// @symbol ?_CallMemberFunction1@@YGXPAX00@Z 0x32203a
// @symbol ?_CallMemberFunction2@@YGXPAX00H@Z 0x32203a
#pragma intrinsic(strcmp)

struct s_type_name { void *vtable; void *readable; char decorated[1]; };   // a type_info; it is as long as the name at its end
CHECK_SIZE(s_type_name, 0xc);

struct s_displacement             // where a base is in an object of a derived class; adjust_pointer uses it
{
	int offset;                   // 0x0
	int table_offset;             // 0x4: where the object has the address of its table of virtual bases; negative: it needs none
	int entry_offset;             // 0x8: the entry of the base in that table
};
CHECK_SIZE(s_displacement, 0xc);

struct s_catchable_type           // a type in whose form an exception can be caught: its own, or one of its bases
{
	unsigned int properties;      // 0x0: _type_..
	const s_type_name *type;      // 0x4
	s_displacement displacement;  // 0x8
	int size;                     // 0x14
	void *copy;                   // 0x18: the copy constructor, or 0
};
CHECK_SIZE(s_catchable_type, 0x1c);

enum e_type
{
	_type_plain_data = 1,         // a number or a pointer: its bits are copied
	_type_by_reference_only = 2,
	_type_has_virtual_bases = 4   // the copy constructor takes one more argument
};

struct s_catchable_types { int count; const s_catchable_type *types[1]; };
CHECK_SIZE(s_catchable_types, 0x8);

typedef int (__cdecl *forward_handler)(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
	const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);

struct s_throw_info               // what a throw tells about its object
{
	unsigned int attributes;      // 0x0: _thrown_..
	void *destroy;                // 0x4: the destructor, or 0
	forward_handler forward;      // 0x8: searches in place of the functions of this file, for exceptions of a newer form; or 0
	const s_catchable_types *types;                     // 0xc
};
CHECK_SIZE(s_throw_info, 0x10);

enum { _thrown_const = 1, _thrown_volatile = 2 };

struct s_catch                    // 0x10 bytes: one catch block
{
	unsigned int flags;           // 0x0: _catch_..
	const s_type_name *type;      // 0x4: 0, or an empty name: catch (...)
	int object_offset;            // 0x8: in the frame; 0: the object has no name, unless _catch_into_node is set
	void *address;                // 0xc: of its code
};
CHECK_SIZE(s_catch, 0x10);

enum e_catch
{
	_catch_const = 1,
	_catch_volatile = 2,
	_catch_reference = 8,
	_catch_into_node = 0x80000000  // the object goes to the handler frame itself
};

struct s_unwind_entry { int next; void *action; };      // the next state outward, and code that destroys an object on the way there, or 0
CHECK_SIZE(s_unwind_entry, 0x8);

enum { k_cxx_magic_bits = 0x1fffffff };                   // of _s_FuncInfo::magic; the three others are not looked at

extern "C"
{
	int __cdecl _abnormal_termination();
	void __cdecl __DestructExceptionObject(EHExceptionRecord *, unsigned char abnormal);
}

void __stdcall _CallMemberFunction0(void *object, void *function);                 // all three are one function, see frame_jumps.cpp
void __stdcall _CallMemberFunction1(void *object, void *function, void *);
void __stdcall _CallMemberFunction2(void *object, void *function, void *, int);

// Tells whether a catch block is catch (...), which takes everything.
#define IS_CATCH_ALL(catch_block) ((catch_block)->type == 0 || (catch_block)->type->decorated[0] == 0)
#define THROW_INFO(record) ((const s_throw_info *)(record)->throw_info)
#define CATCHES(entry) ((const s_catch *)(entry)->catches)
// Tells whether the first byte of the thrown object can be read, and that of the catch block's object be written.
#define CAN_COPY(record, to) (can_read((record)->object, 1) && can_write(to, 1))
#define UNWIND_MAP(info) ((const s_unwind_entry *)(info)->unwind_map)

// Takes the exception if it comes from `throw;`, which throws a C++ exception without a description. A filter of __except.
__forceinline int is_rethrow(_EXCEPTION_POINTERS *pointers)
{
	EHExceptionRecord *record = pointers->record;
	if (IS_CXX(record) && record->throw_info == 0)
		return EXCEPTION_EXECUTE_HANDLER;
	else
		return EXCEPTION_CONTINUE_SEARCH;
}

// Returns 1 if a catch block takes an exception in the form of this type, else 0. catch (...) takes every type. Any other must name
// the same type, must be const or volatile if the thrown object is, and must take a reference if the type can only be had so.
// @retail 0x326bc0
static int type_matches(const s_catch *catch_block, const s_catchable_type *type, const s_throw_info *info)
{
	if (IS_CATCH_ALL(catch_block))
		return 1;
	if (catch_block->type != type->type && strcmp(catch_block->type->decorated, type->type->decorated) != 0)
		return 0;
	if ((type->properties & _type_by_reference_only) && !(catch_block->flags & _catch_reference))
		return 0;
	if ((info->attributes & _thrown_const) && !(catch_block->flags & _catch_const))
		return 0;
	if ((info->attributes & _thrown_volatile) && !(catch_block->flags & _catch_volatile))
		return 0;
	return 1;
}

// Ends the program if a destructor that runs because of an exception throws a C++ exception itself. Any other goes on its way. A filter
// of __except.
// @retail 0x326c32
static int unwind_filter(_EXCEPTION_POINTERS *pointers)
{
	if (pointers->record->code != k_cxx_exception)
		return EXCEPTION_CONTINUE_SEARCH;
	_getptd()->unwinding = 0;
	terminate();
}

// Destroys the objects of a frame, state by state outward, from its current state until `target` is reached; with -1 all that are left.
// If it comes to a state that is not in the tables, the program ends.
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
					_CallSettingFrame(UNWIND_MAP(info)[state].action, node, _notice_unwind);
				}
			}
			__except (unwind_filter((_EXCEPTION_POINTERS *)_exception_info()))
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

// Destroys the object of an exception, if it has a destructor. If `abnormal` is not 0 an exception out of the destructor ends the
// program; otherwise it goes on its way.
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

// Returns the address of a base inside of an object. A virtual base has no fixed place: a table that the object points to has its
// offset.
// @retail 0x326d63
static void *adjust_pointer(void *object, const s_displacement *displacement)
{
	char *result = (char *)object + displacement->offset;
	if (displacement->table_offset >= 0)
		result += *(int *)(*(char **)((char *)object + displacement->table_offset) + displacement->entry_offset)
			+ displacement->table_offset;
	return result;
}

// Runs the catch block at `address`, and destroys the object of the exception after it unless another catch block still uses it.
// Returns the address where the function goes on. Returns null if the block ended with `throw;`: then the object stays, the frame has
// been unwound to the outside of its try block, and the search goes on there. `code` is for the debugger (_notice_..).
// @retail 0x326d82
static void *call_catch_block(EHExceptionRecord *record, EHRegistrationNode *node, void *context, const _s_FuncInfo *info,
	void *address, int depth, unsigned long code)
{
	void *next = address;         // not 0, also when an exception leaves the block
	int rethrown = 0;             // never set: as in the original its test at the end has no effect; next = 0 says the same
	long saved_esp = ((long *)node)[-1];                // of the function, in front of its handler frame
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
			next = _CallCatchBlock2(node, info, address, depth, code);
		}
		__except (is_rethrow((_EXCEPTION_POINTERS *)_exception_info()))
		{
			const s_unwind_entry *unwind_map = UNWIND_MAP(info);
			int state = node->state;
			const _s_TryBlockMapEntry *tries = info->tries;
			unsigned int i;
			// which try block has the catch block that was running? The first state after its own is that of its catch blocks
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

// Makes the object that a catch block declares, in the frame of the function: a reference to the thrown object, a copy of its bits, or
// a copy by its copy constructor. Does nothing if the block does not name one. An exception on the way ends the program.
// @retail 0x326f29
static void build_catch_object(EHExceptionRecord *record, EHRegistrationNode *node, const s_catch *catch_block,
	const s_catchable_type *type)
{
	void **object;
	if (IS_CATCH_ALL(catch_block)
		|| (catch_block->object_offset == 0 && !(catch_block->flags & _catch_into_node)))
		return;
	// where the object is in the frame
	if (catch_block->flags & _catch_into_node)
		object = (void **)node;
	else
		object = (void **)((char *)node + catch_block->object_offset + k_frame_offset);
	__try
	{
		// a reference
		if (catch_block->flags & _catch_reference)
		{
			if (CAN_COPY(record, object))
			{
				*object = record->object;
				*object = adjust_pointer(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		// plain data: a copy of the bits; a pointer to a class may have to be adjusted
		else if (type->properties & _type_plain_data)
		{
			if (CAN_COPY(record, object))
			{
				memcpy(object, record->object, type->size);
				if (type->size == sizeof(void *) && *object != 0)
					*object = adjust_pointer(*object, &type->displacement);
			}
			else
				_inconsistency();
		}
		// an object of a class without a copy constructor
		else if (type->copy == 0)
		{
			if (CAN_COPY(record, object))
				memcpy(object, adjust_pointer(record->object, &type->displacement), type->size);
			else
				_inconsistency();
		}
		// an object of a class with one
		else
		{
			if (CAN_COPY(record, object)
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
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		terminate();
	}
}

// Handles an exception with this catch block: makes the block's object, unwinds the frames in between and the try block, runs the
// catch block and goes on after it. Returns only if the block ended with `throw;`. `type` is null for an exception that is not from
// C++.
// @retail 0x3270a5
static void catch_exception(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, const s_catch *catch_block, const s_catchable_type *type, const _s_TryBlockMapEntry *entry,
	int depth, EHRegistrationNode *marker, unsigned char)                // the last one says "thrown again"; it is not used
{
	void *next;
	if (type != 0)
		build_catch_object(record, node, catch_block, type);
	if (marker == 0)
		_UnwindNestedFrames(node, record);
	else
		_UnwindNestedFrames(marker, record);
	__FrameUnwindToState(node, dispatcher, info, entry->try_low);
	node->state = entry->try_high + 1;                                    // that of the catch blocks
	next = call_catch_block(record, node, context, info, catch_block->address, depth, _notice_catch);
	if (next != 0)
		_JumpToContinuation(next, node);
}

// Looks for a catch block for an exception that is not from C++, and enters it. Offers the exception to the thread's translator
// first, then to every catch (...) around the state. Returns if no handler takes it, or if the translator has thrown a C++ exception that
// this function does not catch. A breakpoint is left alone.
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
		if (!IS_CATCH_ALL(&CATCHES(entry)[entry->catch_count - 1]))
			continue;
		catch_exception(record, node, context, dispatcher, info, &CATCHES(entry)[entry->catch_count - 1], 0, entry, depth,
			marker, 1);
	}
}

// Looks for a catch block of this function that takes the exception, and enters it. Returns if there is none. For `throw;` it takes
// the exception that is being handled. If a catch block ends with `throw;` itself, the search goes on with the next try block.
// `recursive` is not 0 if a translator has thrown the exception: if no handler takes it then, a C++ one is destroyed, and any other
// ends the program.
// @retail 0x3271ca
extern "C" void __cdecl find_catch(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *dispatcher,
	const _s_FuncInfo *info, unsigned char recursive, int depth, EHRegistrationNode *marker)
{
	unsigned char rethrown = 0;
	int state = node->state;
	if (state < -1 || state >= info->state_count)
		_inconsistency();
	if (IS_CXX(record) && record->throw_info == 0)      // `throw;`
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
		const s_catch *catch_block;
		const s_catchable_type *const *type;
		int blocks_left, types_left;
		for (entry = _GetRangeOfTrysToCheck(info, depth, state, &current, &end); current < end; current++, entry++)
		{
			if (entry->try_low > state || state > entry->try_high)
				continue;
			catch_block = CATCHES(entry);
			for (blocks_left = entry->catch_count; blocks_left > 0; blocks_left--, catch_block++)
			{
				type = THROW_INFO(record)->types->types;
				for (types_left = THROW_INFO(record)->types->count; types_left > 0; types_left--, type++)
				{
					const s_catchable_type *thrown = *type;
					if (!type_matches(catch_block, thrown, THROW_INFO(record)))
						continue;
					catch_exception(record, node, context, dispatcher, info, catch_block, thrown, entry, depth, marker, rethrown);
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

// Does the work of a function's exception handler. During an unwind it destroys the objects of the frame, unless it is called for the
// guard of a catch block (`depth` above 0). Otherwise it looks for a catch block. If one takes the exception and ends normally, the
// function goes on after it and nothing returns here. Returns _continue_search if none takes it, or if those that did have thrown it
// again. An exception of a newer form can bring a function of its own for the search, whose result is returned then.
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
