// Constructs the objects of Havok, the physics library, other than its type descriptors (havok_classes.cpp): puts the records of its
// services into a list, prepares the allocator that the game gives it, and constructs five single objects that all bodies or pairs of
// shapes share. Begin with register_service.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, but not the destroy_ ones, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"
#include "placement_new.h"

// ---- services: objects that the library makes when the game starts it, one of each. Until then a service is only a record in a list, with
// the function that will make it. The compiler has filled in the records; the functions here put them into the list

struct s_havok_registration             // 0xc bytes
{
	void *(__cdecl *create)();      // 0x0: makes the service. While another service that it needs is missing it returns 0 and is
	                                // called again later
	s_havok_registration *next;     // 0x4: the next record of the list, or 0
	void **storage;                 // 0x8: the global that then points to it
};
CHECK_SIZE(s_havok_registration, 0xc);
extern s_havok_registration *g_havok_service_registrations;     // the first record of the list; the game's own sources define it
extern s_havok_registration g_havok_object_name_registry_registration, g_havok_startup_hook_registration,
	g_havok_timing_buffer_registration, g_havok_processor_clock_registration, g_havok_array_service_registration,
	g_havok_solver_workspace_registration, g_havok_pointer_array_registration, g_havok_text_record_registration;

// Puts `record` in front of the list of services.
inline void register_service(s_havok_registration *record)
{
	record->next = g_havok_service_registrations;
	g_havok_service_registrations = record;
}

// Registers the registry that keeps names for objects.
// @retail 0x378ad0
void register_havok_object_name_registry()
{
	register_service(&g_havok_object_name_registry_registration);
}

// Registers the object that is told once that the library starts. The usual one does nothing.
// @retail 0x378af0
void register_havok_startup_hook()
{
	register_service(&g_havok_startup_hook_registration);
}

// Registers the owner of the buffer into which the library writes the times that it measures.
// @retail 0x378b10
void register_havok_timing_buffer()
{
	register_service(&g_havok_timing_buffer_registration);
}

// Registers the clock that counts the processor's cycles.
// @retail 0x378ba0
void register_havok_processor_clock()
{
	register_service(&g_havok_processor_clock_registration);
}

// Registers the owner of a list of records of eight bytes. Nothing uses the list.
// @retail 0x378c00
void register_havok_array_service()
{
	register_service(&g_havok_array_service_registration);
}

// Registers the working memory of the solver, the part that works out how bodies in contact move.
// @retail 0x379630
void register_havok_solver_workspace()
{
	register_service(&g_havok_solver_workspace_registration);
}

// Registers the owner of a list of pointers. Nothing uses the list.
// @retail 0x379650
void register_havok_pointer_array()
{
	register_service(&g_havok_pointer_array_registration);
}

// Registers the owner of a list of records with texts. Nothing uses the list.
// @retail 0x379670
void register_havok_text_record()
{
	register_service(&g_havok_text_record_registration);
}

// ---- the allocator that Havok gets from the game

struct c_game_havok_memory              // only its beginning
{
	const t_method *methods;        // 0x0
	void havok_allocator_set_stack_buffer(void *buffer, long size);         // the memory for the stack, and its size in bytes
};
CHECK_SIZE(c_game_havok_memory, 0x4);
// @symbol ?havok_allocator_set_stack_buffer@c_game_havok_memory@@QAEXPAXJ@Z 0x2d6fc0
extern c_game_havok_memory g_havok_game_allocator;
extern byte g_havok_scratch_stack[0x4000];     // 16 KB
extern const t_method g_havok_abstract_allocator_methods[];

// Destroys the allocator: sets its pointer to the virtual functions of the abstract base class. Nothing else is left of the destructor.
// @retail 0x3798a0
void destroy_havok_game_allocator()
{
	g_havok_game_allocator.methods = g_havok_abstract_allocator_methods;
}

// Constructs the allocator: gives it 16 KB for its scratch stack, the memory for short use that is given back in reverse order. The
// compiler has filled in the rest.
// @retail 0x3772d0
void construct_havok_game_allocator()
{
	g_havok_game_allocator.havok_allocator_set_stack_buffer(g_havok_scratch_stack, sizeof(g_havok_scratch_stack));
	atexit(destroy_havok_game_allocator);
}

// ---- single objects that all share. Three of them are contacts, objects for the place where two bodies touch. They are whole objects of
// 0x110 bytes, but the library only needs their tables of virtual functions: a real contact uses the table of one of them. That is
// why the names of these globals end in "table"

struct c_havok_empty_pair_agent
{
	const t_method *methods;        // 0x0
	long unknown_4;                 // 0x4: nothing here sets it
	void *contact_manager;          // 0x8: 0, for there are no contacts
	c_havok_empty_pair_agent();
	~c_havok_empty_pair_agent();
};
CHECK_SIZE(c_havok_empty_pair_agent, 0xc);

struct s_havok_contact                  // what the three contacts have in common
{
	const t_method *methods;        // 0x0: what a real contact uses
	byte unknown_4[0x10c];          // the two bodies, the points where they touch, and more
};
CHECK_SIZE(s_havok_contact, 0x110);
struct c_havok_mass_scaled_contact : s_havok_contact { c_havok_mass_scaled_contact(); ~c_havok_mass_scaled_contact(); };
CHECK_SIZE(c_havok_mass_scaled_contact, 0x110);
struct c_havok_velocity_bias_contact : s_havok_contact { c_havok_velocity_bias_contact(); ~c_havok_velocity_bias_contact(); };
CHECK_SIZE(c_havok_velocity_bias_contact, 0x110);
struct c_havok_default_contact_constraint : s_havok_contact
{
	c_havok_default_contact_constraint();
	~c_havok_default_contact_constraint();
};
CHECK_SIZE(c_havok_default_contact_constraint, 0x110);

struct c_havok_shared_deactivator
{
	const t_method *methods;        // 0x0
	word size;                      // 0x4: bytes, for the allocator. 0 here: no allocator made this
	word references;                // 0x6: 1 from the start
	c_havok_shared_deactivator();
	~c_havok_shared_deactivator();
};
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

// Destroys the empty agent: its base class sets the pointer to its own virtual functions.
// @retail 0x379a50
void destroy_havok_empty_pair_agent()
{
	g_havok_empty_pair_agent.~c_havok_empty_pair_agent();
}

// Constructs the agent for pairs of shapes that a filter excludes. An agent finds the contacts of two shapes; this one does nothing.
// @retail 0x379060
void construct_havok_empty_pair_agent()
{
	new (&g_havok_empty_pair_agent) c_havok_empty_pair_agent;
	atexit(destroy_havok_empty_pair_agent);
}

// Destroys the contact: frees its arrays, if they have grown out of the object.
// @retail 0x379b30
void destroy_havok_mass_scaled_contact_table()
{
	g_havok_mass_scaled_contact_table.~c_havok_mass_scaled_contact();
}

// Constructs the contact that scales the inverse mass and inertia of each of the two bodies.
// @retail 0x379350
void construct_havok_mass_scaled_contact_table()
{
	new (&g_havok_mass_scaled_contact_table) c_havok_mass_scaled_contact;
	atexit(destroy_havok_mass_scaled_contact_table);
}

// Destroys the contact: frees its arrays, if they have grown out of the object.
// @retail 0x379b20
void destroy_havok_velocity_bias_contact_table()
{
	g_havok_velocity_bias_contact_table.~c_havok_velocity_bias_contact();
}

// Constructs the contact that adds a velocity between the surfaces of the two bodies.
// @retail 0x379370
void construct_havok_velocity_bias_contact_table()
{
	new (&g_havok_velocity_bias_contact_table) c_havok_velocity_bias_contact;
	atexit(destroy_havok_velocity_bias_contact_table);
}

// Destroys the contact: frees its arrays, if they have grown out of the object.
// @retail 0x379b10
void destroy_havok_unmodified_contact_table()
{
	g_havok_unmodified_contact_table.~c_havok_default_contact_constraint();
}

// Constructs the plain contact: it takes the masses as they are, and adds no velocity between the surfaces.
// @retail 0x379390
void construct_havok_unmodified_contact_table()
{
	new (&g_havok_unmodified_contact_table) c_havok_default_contact_constraint;
	atexit(destroy_havok_unmodified_contact_table);
}

// Destroys the deactivator: takes it out of the registry of names, if it is there.
// @retail 0x379bb0
void destroy_havok_shared_deactivator()
{
	g_havok_shared_deactivator.~c_havok_shared_deactivator();
}

// Constructs the deactivator that all bodies share which must stay awake. A deactivator decides whether a body may go to sleep, so that the
// physics skips it; this one always says no.
// @retail 0x379520
void construct_havok_shared_deactivator()
{
	new (&g_havok_shared_deactivator) c_havok_shared_deactivator;
	atexit(destroy_havok_shared_deactivator);
}
