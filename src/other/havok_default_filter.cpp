// The default collision filter of the physics library (Havok): what describes its class, and what makes such a filter. A
// collision filter says which objects may touch each other; this one allows everything. The library's own tables call the class
// hkNullCollisionFilter. Begin with havok_create_default_filter. Nothing calls it or havok_construct_default_filter_settings by
// name: the descriptor of the class points to both, in g_havok_default_filter_callback_table.
// @flags /O2 /GX
#include "xl.h"
#include "placement_new.h"
#include "layout_checks.h"

#define k_filter_memory_class 0x22     // tells the allocator what the memory is for

struct c_allocator                      // gives the library its memory
{
	virtual void *allocate(long size, long memory_class) = 0;
	virtual void release(void *address) = 0;
	virtual void *allocate_aligned(long alignment, long size, long memory_class) = 0;
	virtual void release_aligned(void *address) = 0;
	// for blocks whose owner knows their size and names it again when it gives them back
	virtual void *allocate_block(long size, long memory_class) = 0;
	virtual void release_block(void *block, long size, long memory_class) = 0;
};
CHECK_SIZE(c_allocator, 0x4);
extern c_allocator *g_havok_allocator;  // other code of the physics library has it, which is part of the game's sources

struct c_havok_type_descriptor;         // describes a class to the code that makes, saves and loads objects
extern c_havok_type_descriptor g_havok_default_filter_type;

// Returns the descriptor of the filter's class, which src/initializers/havok_classes.cpp fills in. It is in the filter's table
// of virtual functions.
// @retail 0x372ba0
c_havok_type_descriptor *havok_get_default_filter_type()
{
	return &g_havok_default_filter_type;
}

struct c_filter_settings { c_filter_settings(); };      // the record with an object's settings; this class has none
CHECK_SIZE(c_filter_settings, 0x1);
// @symbol ??0c_filter_settings@@QAE@XZ 0x31bc70

// Makes a record of settings in the memory that the caller gives; the constructor does nothing. The second function in the
// table of the descriptor.
// @retail 0x372bb0
void havok_construct_default_filter_settings(void *storage)
{
	new (storage) c_filter_settings;
}

// The base of most objects of the library. In the filter's table of virtual functions three more are after the destructor,
// the last of them havok_get_default_filter_type; they are left out here.
struct c_referenced
{
	virtual ~c_referenced() = 0;
	word size;                      // 0x4: bytes, for release_block. The highest bit says that the object has a name
	word references;                // 0x6: the object goes with the last one
	void *operator new(unsigned int bytes)
	{
		c_referenced *object = (c_referenced *)g_havok_allocator->allocate_block(bytes, k_filter_memory_class);
		object->size = (word)bytes;
		return object;
	}
	void operator delete(void *block) { g_havok_allocator->release_block(block, ((c_referenced *)block)->size, k_filter_memory_class); }
	c_referenced() { references = 1; }
};
CHECK_SIZE(c_referenced, 0x8);
// @symbol ??1c_referenced@@UAE@XZ 0x0dc370

// The four interfaces of a collision filter. Each asks one question and gets the answer in *result. The functions that answer
// for the default filter are at 0x30d200 to 0x30d220 and always write true. The second and the third interface have a
// destructor as well.
struct c_body_pair_filter
{
	virtual void accept_body_pair(bool *result, const void *body, const void *other_body) = 0;
};
CHECK_SIZE(c_body_pair_filter, 0x4);
struct c_child_filter                   // a body and one child of a shape that consists of several
{
	virtual void accept_child(bool *result, const void *query, const void *body, const void *parent_body, const void *parent_shape, long child_key) = 0;
	virtual ~c_child_filter() {}
};
CHECK_SIZE(c_child_filter, 0x4);
struct c_ray_child_filter               // a ray and one child of such a shape
{
	virtual void accept_ray_child(bool *result, const void *ray, const void *parent_shape, long child_key) = 0;
	virtual ~c_ray_child_filter() {}
};
CHECK_SIZE(c_ray_child_filter, 0x4);
struct c_ray_filter                     // a ray and a whole body
{
	virtual void accept_ray(bool *result, const void *ray, const void *body) = 0;
};
CHECK_SIZE(c_ray_filter, 0x4);
struct c_default_filter : c_referenced, c_body_pair_filter, c_child_filter, c_ray_child_filter, c_ray_filter
{
	c_default_filter() {}
	virtual void accept_body_pair(bool *result, const void *body, const void *other_body);
	virtual void accept_child(bool *result, const void *query, const void *body, const void *parent_body, const void *parent_shape, long child_key);
	virtual void accept_ray_child(bool *result, const void *ray, const void *parent_shape, long child_key);
	virtual void accept_ray(bool *result, const void *ray, const void *body);
};
CHECK_SIZE(c_default_filter, 0x18);
// @symbol ?accept_body_pair@c_default_filter@@UAEXPA_NPBX1@Z 0x30d220
// @symbol ?accept_child@c_default_filter@@UAEXPA_NPBX111J@Z 0x30d200
// @symbol ?accept_ray_child@c_default_filter@@UAEXPA_NPBX1J@Z 0x30d210
// @symbol ?accept_ray@c_default_filter@@UAEXPA_NPBX1@Z 0x30d220
// @symbol ??_7c_referenced@@6B@ 0x412588
// @symbol ??_7c_body_pair_filter@@6B@ 0x412588
// @symbol ??_7c_child_filter@@6B@ 0x455570
// @symbol ??_7c_ray_child_filter@@6B@ 0x455590
// @symbol ??_7c_ray_filter@@6B@ 0x412588
// @symbol ??_7c_default_filter@@6Bc_referenced@@@ 0x4138dc
// @symbol ??_7c_default_filter@@6Bc_body_pair_filter@@@ 0x4138c8
// @symbol ??_7c_default_filter@@6Bc_child_filter@@@ 0x4138d4
// @symbol ??_7c_default_filter@@6Bc_ray_child_filter@@@ 0x4138cc
// @symbol ??_7c_default_filter@@6Bc_ray_filter@@@ 0x4138c8

// Makes a default filter with one reference. The first function in the table of the descriptor. As in the original nothing tests
// whether the allocator gave any memory: if it has none, this writes the size of the object through a null pointer.
// @retail 0x372bf0
c_default_filter *havok_create_default_filter()
{
	return new c_default_filter;
}
