// The last functions of the physics library's code: a type descriptor getter, a constructor in place, and the creation of an
// object that listens on four interfaces.
// @flags /O2 /GX
#include "xl.h"
#include "layout_checks.h"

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
extern c_allocator *g_480118;

extern long g_484b4c[];
long *function_372ba0()
{
	return g_484b4c;
}

inline void *operator new(unsigned int, void *place) { return place; }
void operator delete(void *, void *);
struct c_described
{
	c_described();
	long field_0;
};
CHECK_SIZE(c_described, 0x4);
// @symbol ??0c_described@@QAE@XZ 0x31bc70
// @symbol ??3@YAXPAX0@Z 0x175f40
void function_372bb0(void *storage)
{
	new (storage) c_described;
}

struct c_referenced
{
	virtual ~c_referenced() {}
	word size;
	word references;
	void *operator new(unsigned int bytes)
	{
		c_referenced *object = (c_referenced *)g_480118->allocate(bytes, 0x22);
		object->size = (word)bytes;
		return object;
	}
	void operator delete(void *block);
	c_referenced() { references = 1; }
};
CHECK_SIZE(c_referenced, 0x8);

struct c_listener_a { virtual void slot_0() = 0; };
CHECK_SIZE(c_listener_a, 0x4);
struct c_listener_b { virtual void slot_0() = 0; };
CHECK_SIZE(c_listener_b, 0x4);
struct c_listener_c { virtual void slot_0() = 0; };
CHECK_SIZE(c_listener_c, 0x4);
struct c_listener_d { virtual void slot_0() = 0; };
CHECK_SIZE(c_listener_d, 0x4);
struct c_listener : c_referenced, c_listener_a, c_listener_b, c_listener_c, c_listener_d
{
	c_listener() {}
	virtual void slot_0();
};
CHECK_SIZE(c_listener, 0x18);
// @symbol ??_7c_referenced@@6B@ 0x412588
// @symbol ??_7c_listener_a@@6B@ 0x412588
// @symbol ??_7c_listener_b@@6B@ 0x455570
// @symbol ??_7c_listener_c@@6B@ 0x455590
// @symbol ??_7c_listener_d@@6B@ 0x412588
// @symbol ??_7c_listener@@6Bc_referenced@@@ 0x4138dc
// @symbol ??_7c_listener@@6Bc_listener_a@@@ 0x4138c8
// @symbol ??_7c_listener@@6Bc_listener_b@@@ 0x4138d4
// @symbol ??_7c_listener@@6Bc_listener_c@@@ 0x4138cc
// @symbol ??_7c_listener@@6Bc_listener_d@@@ 0x4138c8
c_listener *function_372bf0()
{
	return new c_listener;
}
