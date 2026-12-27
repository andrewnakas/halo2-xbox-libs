// The end of the physics library's code: what makes its default collision filter, the class hkNullCollisionFilter of its own
// tables. The filter has four interfaces, each asks one question about collisions, and the answer is always yes. Two of the
// three functions are the callbacks of the class (g_havok_default_filter_callback_table).
// @flags /O2 /GX
#include "xl.h"
#include "layout_checks.h"

#define k_filter_memory_class 0x22     // tells the allocator what the memory is for

struct c_allocator
{
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void *allocate(long size, long memory_class) = 0;
	virtual void release(void *block, long size, long memory_class) = 0;
};
CHECK_SIZE(c_allocator, 0x4);
extern c_allocator *g_havok_allocator;

extern long g_havok_default_filter_type[];

// The descriptor of the filter's class (src/initializers/havok_classes.cpp). Stands in the filter's table of virtual functions.
// @retail 0x372ba0
long *havok_get_default_filter_type()
{
	return g_havok_default_filter_type;
}

// @symbol ??3@YAXPAX0@Z 0x175f40
inline void *operator new(unsigned int, void *place) { return place; }
void operator delete(void *, void *);

struct c_filter_settings { c_filter_settings(); };
CHECK_SIZE(c_filter_settings, 0x1);
// @symbol ??0c_filter_settings@@QAE@XZ 0x31bc70

// The second callback of the class: makes a record of settings in place. The constructor does nothing, for this filter has no
// settings.
// @retail 0x372bb0
void havok_construct_default_filter_settings(void *storage)
{
	new (storage) c_filter_settings;
}

// the base of most objects of the library
struct c_referenced
{
	virtual ~c_referenced() {}
	word size;                      // 0x4: bytes, for the allocator
	word references;                // 0x6: the object goes with the last one
	void *operator new(unsigned int bytes)
	{
		c_referenced *object = (c_referenced *)g_havok_allocator->allocate(bytes, k_filter_memory_class);
		object->size = (word)bytes;
		return object;
	}
	void operator delete(void *block);
	c_referenced() { references = 1; }
};
CHECK_SIZE(c_referenced, 0x8);

// The four interfaces. Each has one question here; what else their tables in the executable hold is left out.
struct c_filter_question_a { virtual void slot_0() = 0; };
CHECK_SIZE(c_filter_question_a, 0x4);
struct c_filter_question_b { virtual void slot_0() = 0; };
CHECK_SIZE(c_filter_question_b, 0x4);
struct c_filter_question_c { virtual void slot_0() = 0; };
CHECK_SIZE(c_filter_question_c, 0x4);
struct c_filter_question_d { virtual void slot_0() = 0; };
CHECK_SIZE(c_filter_question_d, 0x4);
struct c_default_filter : c_referenced, c_filter_question_a, c_filter_question_b, c_filter_question_c, c_filter_question_d
{
	c_default_filter() {}
	virtual void slot_0();
};
CHECK_SIZE(c_default_filter, 0x18);
// @symbol ??_7c_referenced@@6B@ 0x412588
// @symbol ??_7c_filter_question_a@@6B@ 0x412588
// @symbol ??_7c_filter_question_b@@6B@ 0x455570
// @symbol ??_7c_filter_question_c@@6B@ 0x455590
// @symbol ??_7c_filter_question_d@@6B@ 0x412588
// @symbol ??_7c_default_filter@@6Bc_referenced@@@ 0x4138dc
// @symbol ??_7c_default_filter@@6Bc_filter_question_a@@@ 0x4138c8
// @symbol ??_7c_default_filter@@6Bc_filter_question_b@@@ 0x4138d4
// @symbol ??_7c_default_filter@@6Bc_filter_question_c@@@ 0x4138cc
// @symbol ??_7c_default_filter@@6Bc_filter_question_d@@@ 0x4138c8

// The first callback of the class: makes a default filter. Without memory it would write through a null pointer, as in the
// original.
// @retail 0x372bf0
c_default_filter *havok_create_default_filter()
{
	return new c_default_filter;
}
