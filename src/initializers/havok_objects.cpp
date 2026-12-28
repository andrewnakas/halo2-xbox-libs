// Objects of Havok, the physics library, other than its type descriptors (havok_classes.cpp): the records of its services, the
// allocator that the game gives it, and single objects that all bodies or pairs share.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

inline void *__cdecl operator new(unsigned int, void *address) { return address; }     // builds an object in memory that is there already
#include "layout_checks.h"

// ---- services: objects that the library makes when it starts. Each has a record in a list, with the function that makes it

struct s_havok_registration             // 0xc bytes
{
	void *create;                   // 0x0: the function that makes the service
	s_havok_registration *next;     // 0x4
	void **storage;                 // 0x8: the global that then points to it
};
CHECK_SIZE(s_havok_registration, 0xc);
extern s_havok_registration *g_havok_service_registrations;
extern s_havok_registration g_havok_object_name_registry_registration, g_havok_startup_hook_registration,
	g_havok_timing_buffer_registration, g_havok_processor_clock_registration, g_havok_array_service_registration,
	g_havok_solver_workspace_registration, g_havok_pointer_array_registration, g_havok_text_record_registration;

// Puts the record in front of the list.
inline void register_service(s_havok_registration *record)
{
	record->next = g_havok_service_registrations;
	g_havok_service_registrations = record;
}

// The registry with the names of objects.
// @retail 0x378ad0
void register_havok_object_name_registry()
{
	register_service(&g_havok_object_name_registry_registration);
}

// The object that is told of the start of the library.
// @retail 0x378af0
void register_havok_startup_hook()
{
	register_service(&g_havok_startup_hook_registration);
}

// The owner of the buffer for time marks.
// @retail 0x378b10
void register_havok_timing_buffer()
{
	register_service(&g_havok_timing_buffer_registration);
}

// The processor's clock.
// @retail 0x378ba0
void register_havok_processor_clock()
{
	register_service(&g_havok_processor_clock_registration);
}

// The service for arrays.
// @retail 0x378c00
void register_havok_array_service()
{
	register_service(&g_havok_array_service_registration);
}

// The working memory of the solver.
// @retail 0x379630
void register_havok_solver_workspace()
{
	register_service(&g_havok_solver_workspace_registration);
}

// The owner of a list of pointers.
// @retail 0x379650
void register_havok_pointer_array()
{
	register_service(&g_havok_pointer_array_registration);
}

// The owner of a list of text records.
// @retail 0x379670
void register_havok_text_record()
{
	register_service(&g_havok_text_record_registration);
}

// ---- the allocator that Havok gets from the game

struct c_game_havok_memory
{
	const void *methods;
	void havok_allocator_set_stack_buffer(void *buffer, long size);
};
CHECK_SIZE(c_game_havok_memory, 0x4);
// @symbol ?havok_allocator_set_stack_buffer@c_game_havok_memory@@QAEXPAXJ@Z 0x2d6fc0
extern c_game_havok_memory g_havok_game_allocator;
extern byte g_havok_scratch_stack[0x4000];
extern const t_method g_havok_abstract_allocator_methods[];

// Destroys it: the abstract base class leaves its methods in the object.
// @retail 0x3798a0
void destroy_havok_game_allocator()
{
	g_havok_game_allocator.methods = g_havok_abstract_allocator_methods;
}

// Gives the allocator 16 KB for its scratch stack. The rest is finished at compile time.
// @retail 0x3772d0
void construct_havok_game_allocator()
{
	g_havok_game_allocator.havok_allocator_set_stack_buffer(g_havok_scratch_stack, sizeof(g_havok_scratch_stack));
	atexit(destroy_havok_game_allocator);
}

// ---- single objects that all share. The contacts are whole objects of 0x110 bytes, kept for their tables of virtual functions: a real
// contact takes the table of one of them. That is why their globals are called tables

struct c_havok_empty_pair_agent { long unknown_0[3]; c_havok_empty_pair_agent(); ~c_havok_empty_pair_agent(); };
CHECK_SIZE(c_havok_empty_pair_agent, 0xc);
struct c_havok_mass_scaled_contact { byte unknown_0[0x110]; c_havok_mass_scaled_contact(); ~c_havok_mass_scaled_contact(); };
CHECK_SIZE(c_havok_mass_scaled_contact, 0x110);
struct c_havok_velocity_bias_contact { byte unknown_0[0x110]; c_havok_velocity_bias_contact(); ~c_havok_velocity_bias_contact(); };
CHECK_SIZE(c_havok_velocity_bias_contact, 0x110);
struct c_havok_default_contact_constraint
{
	byte unknown_0[0x110];
	c_havok_default_contact_constraint();
	~c_havok_default_contact_constraint();
};
CHECK_SIZE(c_havok_default_contact_constraint, 0x110);
struct c_havok_shared_deactivator { long unknown_0[2]; c_havok_shared_deactivator(); ~c_havok_shared_deactivator(); };
CHECK_SIZE(c_havok_shared_deactivator, 0x8);
// @symbol ??0c_havok_empty_pair_agent@@QAE@XZ 0x301a50
// @symbol ??1c_havok_empty_pair_agent@@QAE@XZ 0x318970
// @symbol ??0c_havok_mass_scaled_contact@@QAE@XZ 0x315700
// @symbol ??1c_havok_mass_scaled_contact@@QAE@XZ 0x3156c0
// @symbol ??0c_havok_velocity_bias_contact@@QAE@XZ 0x3155d0
// @symbol ??1c_havok_velocity_bias_contact@@QAE@XZ 0x3156c0
// @symbol ??0c_havok_default_contact_constraint@@QAE@XZ 0x31c000
// @symbol ??1c_havok_default_contact_constraint@@QAE@XZ 0x315510
// @symbol ??0c_havok_shared_deactivator@@QAE@XZ 0x3192c0
// @symbol ??1c_havok_shared_deactivator@@QAE@XZ 0x3192b0
extern c_havok_empty_pair_agent g_havok_empty_pair_agent;
extern c_havok_mass_scaled_contact g_havok_mass_scaled_contact_table;
extern c_havok_velocity_bias_contact g_havok_velocity_bias_contact_table;
extern c_havok_default_contact_constraint g_havok_unmodified_contact_table;
extern c_havok_shared_deactivator g_havok_shared_deactivator;

// Leaves the methods of the base class in it.
// @retail 0x379a50
void destroy_havok_empty_pair_agent()
{
	g_havok_empty_pair_agent.~c_havok_empty_pair_agent();
}

// The agent for pairs of shapes that a filter excludes: it does nothing.
// @retail 0x379060
void construct_havok_empty_pair_agent()
{
	new (&g_havok_empty_pair_agent) c_havok_empty_pair_agent;
	atexit(destroy_havok_empty_pair_agent);
}

// Frees its arrays, if they have grown out of the object.
// @retail 0x379b30
void destroy_havok_mass_scaled_contact_table()
{
	g_havok_mass_scaled_contact_table.~c_havok_mass_scaled_contact();
}

// A contact that scales the masses of the two bodies.
// @retail 0x379350
void construct_havok_mass_scaled_contact_table()
{
	new (&g_havok_mass_scaled_contact_table) c_havok_mass_scaled_contact;
	atexit(destroy_havok_mass_scaled_contact_table);
}

// Frees its arrays, if they have grown out of the object.
// @retail 0x379b20
void destroy_havok_velocity_bias_contact_table()
{
	g_havok_velocity_bias_contact_table.~c_havok_velocity_bias_contact();
}

// A contact that adds a velocity.
// @retail 0x379370
void construct_havok_velocity_bias_contact_table()
{
	new (&g_havok_velocity_bias_contact_table) c_havok_velocity_bias_contact;
	atexit(destroy_havok_velocity_bias_contact_table);
}

// Frees its arrays, if they have grown out of the object.
// @retail 0x379b10
void destroy_havok_unmodified_contact_table()
{
	g_havok_unmodified_contact_table.~c_havok_default_contact_constraint();
}

// A plain contact.
// @retail 0x379390
void construct_havok_unmodified_contact_table()
{
	new (&g_havok_unmodified_contact_table) c_havok_default_contact_constraint;
	atexit(destroy_havok_unmodified_contact_table);
}

// Forgets the name that it may have been given.
// @retail 0x379bb0
void destroy_havok_shared_deactivator()
{
	g_havok_shared_deactivator.~c_havok_shared_deactivator();
}

// The deactivator of all bodies that never go to sleep.
// @retail 0x379520
void construct_havok_shared_deactivator()
{
	new (&g_havok_shared_deactivator) c_havok_shared_deactivator;
	atexit(destroy_havok_shared_deactivator);
}
