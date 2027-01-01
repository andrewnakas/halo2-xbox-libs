// Check class names and setting counts in the physics descriptors.
// The game supplies storage and a registry. This registry records constructor arguments and removals.
#ifdef k_include_havok_classes
#include "../src/initializers/havok_classes.cpp"
#else
#include "start_names.h"
#include "havok_descriptors.h"
#endif
#include <assert.h>

extern void (*cleanup)();
extern const char *g_havok_base_type_descriptor_name;
static c_havok_type_descriptor *created, *removed;

c_havok_type_descriptor::c_havok_type_descriptor(const char *text, c_havok_type_descriptor *base, const t_descriptor_callback *functions,
	long bytes, const s_havok_enum *const *lists, long list_count, const s_havok_type_member *fields, long count)
	: name(text), parent(base), callbacks(functions), settings_size(bytes), enums(lists), enum_count(list_count), members(fields), member_count(count)
{
	created = this;
}

c_havok_type_descriptor::~c_havok_type_descriptor() { removed = this; }

#define CLASSES(X) \
	X(base_type_descriptor, "TestBase") \
	X(descriptor_type, "hkClass") \
	X(swept_shape_type, "hkConvexSweepShape") \
	X(rounded_shape_type, "hkConvexShape") \
	X(rounded_shape_parent_type, "hkSphereRepShape") \
	X(shape_base_type, "hkShape") \
	X(capsule_type, "hkCapsuleShape") \
	X(sphere_type, "hkSphereShape") \
	X(transform_shape_type, "hkTransformShape") \
	X(mask_filter_type, "hkGroupFilter") \
	X(shape_collection_type, "hkShapeCollection") \
	X(child_wrapper_type, "hkConvexWelderShape") \
	X(shape_reference_type, "hkBvTreeShape") \
	X(multisphere_type, "hkMultiSphereShape") \
	X(triangle_type, "hkTriangleShape") \
	X(convex_hull_type, "hkConvexVerticesShape") \
	X(shape_list_type, "hkListShape") \
	X(contact_listener_type, "hkPhantomCallbackShape") \
	X(tree_shape_type, "hkMoppBvTreeShape") \
	X(paired_shape_type, "hkBvShape") \
	X(box_shape_type, "hkBoxShape") \
	X(filter_type, "hkCollisionFilter") \
	X(transform_volume_type, "hkSimpleShapePhantom") \
	X(world_type, "hkWorld") \
	X(rigid_body_type, "hkRigidBody") \
	X(box_volume_type, "hkAabbPhantom") \
	X(ragdoll_type, "hkRagdollConstraint") \
	X(limited_hinge_type, "hkLimitedHingeConstraint") \
	X(hinge_type, "hkHingeConstraint") \
	X(ball_socket_type, "hkBallAndSocketConstraint") \
	X(motion_deactivator_type, "hkSpatialRigidBodyDeactivator") \
	X(spring_type, "hkStiffSpringConstraint") \
	X(prismatic_type, "hkPrismaticConstraint") \
	X(property_type, "Property") \
	X(world_object_type, "hkWorldObject") \
	X(query_volume_type, "hkPhantom") \
	X(placed_shape_type, "hkShapePhantom") \
	X(entity_type, "hkEntity") \
	X(action_type, "hkAction") \
	X(constraint_type, "hkConstraint") \
	X(joint_base_type, "hkRigidConstraint") \
	X(rigid_body_deactivator_type, "hkRigidBodyDeactivator") \
	X(deactivator_base_type, "hkEntityDeactivator") \
	X(shared_deactivator_type, "hkFakeRigidBodyDeactivator") \
	X(default_filter_type, "hkNullCollisionFilter")
#define DECLARE(id, text) \
	alignas(c_havok_type_descriptor) byte storage_##id[sizeof(c_havok_type_descriptor)] __asm__("g_havok_" #id); \
	void construct_havok_##id(); \
	void destroy_havok_##id();
CLASSES(DECLARE)
#undef DECLARE

// The class records point to the callback tables. No callback runs here.
extern const t_descriptor_callback g_havok_type_descriptor_callback_table[6] = {};
extern const t_descriptor_callback g_havok_swept_shape_callback_table[6] = {};
extern const t_descriptor_callback g_havok_capsule_callback_table[6] = {};
extern const t_descriptor_callback g_havok_sphere_callback_table[6] = {};
extern const t_descriptor_callback g_havok_transform_shape_callback_table[6] = {};
extern const t_descriptor_callback g_havok_mask_filter_callback_table[6] = {};
extern const t_descriptor_callback g_havok_child_wrapper_callback_table[6] = {};
extern const t_descriptor_callback g_havok_multisphere_callback_table[6] = {};
extern const t_descriptor_callback g_havok_triangle_callback_table[6] = {};
extern const t_descriptor_callback g_havok_convex_hull_callback_table[6] = {};
extern const t_descriptor_callback g_havok_shape_list_callback_table[6] = {};
extern const t_descriptor_callback g_havok_tree_shape_callback_table[6] = {};
extern const t_descriptor_callback g_havok_paired_shape_callback_table[6] = {};
extern const t_descriptor_callback g_havok_box_shape_callback_table[6] = {};
extern const t_descriptor_callback g_havok_transform_volume_callback_table[6] = {};
extern const t_descriptor_callback g_havok_world_callback_table[6] = {};
extern const t_descriptor_callback g_havok_rigid_body_callback_table[6] = {};
extern const t_descriptor_callback g_havok_box_volume_callback_table[6] = {};
extern const t_descriptor_callback g_havok_ragdoll_callback_table[6] = {};
extern const t_descriptor_callback g_havok_limited_hinge_callback_table[6] = {};
extern const t_descriptor_callback g_havok_hinge_callback_table[6] = {};
extern const t_descriptor_callback g_havok_ball_socket_callback_table[6] = {};
extern const t_descriptor_callback g_havok_motion_deactivator_callback_table[6] = {};
extern const t_descriptor_callback g_havok_spring_callback_table[6] = {};
extern const t_descriptor_callback g_havok_prismatic_joint_callback_table[6] = {};
extern const t_descriptor_callback g_havok_shared_deactivator_callback_table[6] = {};
extern const t_descriptor_callback g_havok_default_filter_callback_table[6] = {};

static void descriptors()
{
	g_havok_base_type_descriptor_name = "TestBase";
	assert(!strcmp(g_havok_callbacks_type.name, "CinfoFunctions") && g_havok_callbacks_type.member_count == 6);
#define CHECK(id, text) \
	created = 0; cleanup = 0; \
	construct_havok_##id(); \
	assert(created == &g_havok_##id && !strcmp(created->name, text)); \
	assert(cleanup == destroy_havok_##id); \
	assert((created->members != 0) == (created->member_count > 0)); \
	assert((created->enums != 0) == (created->enum_count > 0));
	CLASSES(CHECK)
#undef CHECK
	assert(!g_havok_base_type_descriptor.parent && !g_havok_base_type_descriptor.member_count);
	assert(g_havok_box_shape_type.parent == &g_havok_rounded_shape_type);
	assert(g_havok_box_shape_type.members == g_havok_box_shape_members && g_havok_box_shape_type.member_count == 1);
	assert(g_havok_box_shape_type.callbacks == g_havok_box_shape_callback_table);
	assert(g_havok_rigid_body_type.parent == &g_havok_entity_type);
	assert(g_havok_rigid_body_type.member_count == 13 && g_havok_rigid_body_type.enum_count == 2);
	assert(g_havok_world_type.member_count == 26 && g_havok_world_type.enum_count == 1);
	assert(g_havok_default_filter_type.parent == &g_havok_filter_type);

#define REMOVE(id, text) removed = 0; destroy_havok_##id(); assert(removed == &g_havok_##id);
	CLASSES(REMOVE)
#undef REMOVE
}

struct s_havok_registration { void *(*create)(); s_havok_registration *next; void **storage; };
s_havok_registration *g_havok_service_registrations;
#define SERVICES(X) \
	X(object_name_registry) \
	X(startup_hook) \
	X(timing_buffer) \
	X(processor_clock) \
	X(array_service) \
	X(solver_workspace) \
	X(pointer_array) \
	X(text_record)
#define SERVICE(id) s_havok_registration g_havok_##id##_registration; void register_havok_##id();
SERVICES(SERVICE)
#undef SERVICE

// The supplied constructors only record the address passed to them. The library chooses the object
// and registers its matching destructor.
using t_method = const void *;
struct c_game_havok_memory
{
	const t_method *methods;
	void havok_allocator_set_stack_buffer(void *, long);
} g_havok_game_allocator;
extern const t_method g_havok_abstract_allocator_methods[] = { 0 };
extern byte g_havok_scratch_stack[];
static void *constructed, *destroyed;
void c_game_havok_memory::havok_allocator_set_stack_buffer(void *buffer, long size)
{
	assert(this == &g_havok_game_allocator && buffer == g_havok_scratch_stack && size == 16384);
	constructed = this;
}
void construct_havok_game_allocator();
void destroy_havok_game_allocator();

#define OBJECTS(X) \
	X(empty_pair_agent, empty_pair_agent) \
	X(mass_scaled_contact, mass_scaled_contact_table) \
	X(velocity_bias_contact, velocity_bias_contact_table) \
	X(default_contact_constraint, unmodified_contact_table) \
	X(shared_deactivator, shared_deactivator)
struct s_havok_contact { const t_method *methods; byte contact_data[0x10c]; };
#define LIFETIME(id) c_havok_##id(); ~c_havok_##id();
struct c_havok_empty_pair_agent
{
	const t_method *methods;
	long unknown_4;
	void *contact_manager;
	LIFETIME(empty_pair_agent)
};
struct c_havok_shared_deactivator
{
	const t_method *methods;
	word size, references;
	LIFETIME(shared_deactivator)
};
struct c_havok_mass_scaled_contact : s_havok_contact { LIFETIME(mass_scaled_contact) };
struct c_havok_velocity_bias_contact : s_havok_contact { LIFETIME(velocity_bias_contact) };
struct c_havok_default_contact_constraint : s_havok_contact { LIFETIME(default_contact_constraint) };
#undef LIFETIME
#define STORAGE(type, id) \
	c_havok_##type::c_havok_##type() { constructed = this; } \
	c_havok_##type::~c_havok_##type() { destroyed = this; } \
	alignas(c_havok_##type) byte space_##id[sizeof(c_havok_##type)] __asm__("g_havok_" #id); \
	void construct_havok_##id(); \
	void destroy_havok_##id();
OBJECTS(STORAGE)
#undef STORAGE

static void objects()
{
	construct_havok_game_allocator();
	assert(constructed == &g_havok_game_allocator && cleanup == destroy_havok_game_allocator);
	cleanup();
	assert(g_havok_game_allocator.methods == g_havok_abstract_allocator_methods);
#define CHECK(type, id) \
	construct_havok_##id(); \
	assert(constructed == space_##id && cleanup == destroy_havok_##id); \
	cleanup(); \
	assert(destroyed == space_##id);
	OBJECTS(CHECK)
#undef CHECK
}

void physics()
{
	objects();
	descriptors();
	// Every registration adds one record at the head without dropping the existing list.
	s_havok_registration *last = 0;
#define ADD(id) \
	register_havok_##id(); \
	assert(g_havok_service_registrations == &g_havok_##id##_registration && g_havok_service_registrations->next == last); \
	last = g_havok_service_registrations;
	SERVICES(ADD)
#undef ADD
}
