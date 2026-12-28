// The type descriptors of Havok, the physics library: 46 records. Each describes a class to code that makes, saves and loads objects:
// its name, its parent class, callbacks, and the settings that it adds to those of its parent.
// The names in quotes are in the executable. The sentence above each function gives the class and its own settings.
// Other objects of Havok are in havok_objects.cpp.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

#pragma warning(disable: 4291)
inline void *__cdecl operator new(unsigned int, void *address) { return address; }     // builds an object in memory that is there already
#include "layout_checks.h"

typedef void (__cdecl *t_descriptor_callback)();        // make, prepare, clean up, save, load; the types differ
struct s_havok_enum;                                    // an enumeration: its name, and the names of its values

struct s_havok_type_member              // one setting: a field of the record with an object's settings
{
	const char *name;               // 0x0
	const void *type_info;          // 0x4: the descriptor of what it points to
	word type;                      // 0x8: 11 a float, 12 a vector, 18 a pointer, 19 an array, ...
	word element_type;              // 0xa: of an array
	word flags;                     // 0xc
	word offset;                    // 0xe: in the record
};
CHECK_SIZE(s_havok_type_member, 0x10);

struct c_havok_type_descriptor          // 0x28 bytes, the vtable first
{
	long unknown_0[10];
	c_havok_type_descriptor(const char *name, c_havok_type_descriptor *parent, const t_descriptor_callback *callbacks,
		long settings_size,     // bytes of the record with the settings, those of the parents included
		const s_havok_enum *const *enums, long enum_count, const s_havok_type_member *members, long member_count);
	~c_havok_type_descriptor();     // that of the base class: it forgets the name in the registry of objects
};
CHECK_SIZE(c_havok_type_descriptor, 0x28);
// @symbol ??0c_havok_type_descriptor@@QAE@PBDPAU0@PBQ6AXXZJPBQBUs_havok_enum@@JPBUs_havok_type_member@@J@Z 0x2d9750
// @symbol ??1c_havok_type_descriptor@@QAE@XZ 0x3192b0

#define LIST(array) array, sizeof(array) / sizeof(array[0])     // two arguments: a list and its length
#define k_no_list 0, 0

extern c_havok_type_descriptor g_havok_base_type_descriptor, g_havok_callbacks_type, g_havok_descriptor_type,
	g_havok_swept_shape_type, g_havok_rounded_shape_type, g_havok_rounded_shape_parent_type, g_havok_shape_base_type,
	g_havok_capsule_type, g_havok_sphere_type, g_havok_transform_shape_type, g_havok_mask_filter_type,
	g_havok_shape_collection_type, g_havok_child_wrapper_type, g_havok_shape_reference_type, g_havok_multisphere_type,
	g_havok_triangle_type, g_havok_convex_hull_type, g_havok_shape_list_type, g_havok_contact_listener_type,
	g_havok_tree_shape_type, g_havok_paired_shape_type, g_havok_box_shape_type, g_havok_filter_type,
	g_havok_transform_volume_type, g_havok_world_type, g_havok_rigid_body_type, g_havok_box_volume_type,
	g_havok_ragdoll_type, g_havok_limited_hinge_type, g_havok_hinge_type, g_havok_ball_socket_type,
	g_havok_motion_deactivator_type, g_havok_spring_type, g_havok_prismatic_type, g_havok_property_type,
	g_havok_world_object_type, g_havok_query_volume_type, g_havok_placed_shape_type, g_havok_entity_type,
	g_havok_action_type, g_havok_constraint_type, g_havok_joint_base_type, g_havok_entity_deactivator_type,
	g_havok_deactivator_base_type, g_havok_shared_deactivator_type, g_havok_default_filter_type;

extern const t_descriptor_callback g_havok_type_descriptor_callback_table[], g_havok_swept_shape_callback_table[],
	g_havok_capsule_callback_table[], g_havok_sphere_callback_table[], g_havok_transform_shape_callback_table[],
	g_havok_mask_filter_callback_table[], g_havok_child_wrapper_callback_table[], g_havok_multisphere_callback_table[],
	g_havok_triangle_callback_table[], g_havok_convex_hull_callback_table[], g_havok_shape_list_callback_table[],
	g_havok_tree_shape_callback_table[], g_havok_paired_shape_callback_table[], g_havok_box_shape_callback_table[],
	g_havok_transform_volume_callback_table[], g_havok_world_callback_table[], g_havok_rigid_body_callback_table[],
	g_havok_box_volume_callback_table[], g_havok_ragdoll_callback_table[], g_havok_limited_hinge_callback_table[],
	g_havok_hinge_callback_table[], g_havok_ball_socket_callback_table[], g_havok_motion_deactivator_callback_table[],
	g_havok_spring_callback_table[], g_havok_prismatic_joint_callback_table[], g_havok_shared_deactivator_callback_table[],
	g_havok_default_filter_callback_table[];

extern const s_havok_type_member g_havok_callbacks_members[6], g_havok_descriptor_members[8], g_havok_swept_shape_members[3],
	g_havok_rounded_shape_members[1], g_havok_shape_base_members[1], g_havok_capsule_members[2],
	g_havok_transform_shape_members[2], g_havok_mask_filter_members[2], g_havok_child_wrapper_members[1],
	g_havok_shape_reference_members[1], g_havok_multisphere_members[1], g_havok_triangle_members[3],
	g_havok_convex_hull_members[2], g_havok_shape_list_members[2], g_havok_tree_shape_members[1],
	g_havok_paired_shape_members[2], g_havok_box_shape_members[1], g_havok_world_members[26], g_havok_rigid_body_members[13],
	g_havok_box_volume_members[2], g_havok_ragdoll_members[12], g_havok_limited_hinge_members[10], g_havok_hinge_members[5],
	g_havok_ball_socket_members[2], g_havok_motion_deactivator_members[5], g_havok_spring_members[3],
	g_havok_prismatic_members[9], g_havok_property_members[2], g_havok_world_object_members[4],
	g_havok_placed_shape_members[1], g_havok_entity_members[2], g_havok_action_members[1], g_havok_constraint_members[3];

extern const s_havok_enum *const g_havok_world_enums[1], *const g_havok_rigid_body_enums[2],
	*const g_havok_world_object_enums[1], *const g_havok_entity_enums[1];

extern const char *g_havok_base_type_descriptor_name;     // hkSerializable; a variable, unlike the others

// Forgets the name that g_havok_base_type_descriptor may have been given.
// @retail 0x3798e0
void destroy_havok_base_type_descriptor()
{
	g_havok_base_type_descriptor.~c_havok_type_descriptor();
}

// hkSerializable: the class from which all others descend.
// @retail 0x378aa0
void construct_havok_base_type_descriptor()
{
	new (&g_havok_base_type_descriptor) c_havok_type_descriptor(g_havok_base_type_descriptor_name, 0,
		0, 0, k_no_list, k_no_list);
	atexit(destroy_havok_base_type_descriptor);
}

// Forgets the name that g_havok_callbacks_type may have been given.
// @retail 0x379900
void destroy_havok_callbacks_type()
{
	g_havok_callbacks_type.~c_havok_type_descriptor();
}

// CinfoFunctions: the callbacks of a class, as a class of their own. 6 settings: createFunc, initCinfoFunc, destroyCinfoFunc,
// getCinfoFunc and others.
// @retail 0x378b30
void construct_havok_callbacks_type()
{
	new (&g_havok_callbacks_type) c_havok_type_descriptor("CinfoFunctions", 0,
		0, 24, k_no_list, LIST(g_havok_callbacks_members));
	atexit(destroy_havok_callbacks_type);
}

// Forgets the name that g_havok_descriptor_type may have been given.
// @retail 0x3798f0
void destroy_havok_descriptor_type()
{
	g_havok_descriptor_type.~c_havok_type_descriptor();
}

// hkClass: the class of these records themselves. 8 settings: name, cinfoFunctions, parent, sizeCinfo and others.
// @retail 0x378b60
void construct_havok_descriptor_type()
{
	new (&g_havok_descriptor_type) c_havok_type_descriptor("hkClass", &g_havok_base_type_descriptor,
		g_havok_type_descriptor_callback_table, 32, k_no_list, LIST(g_havok_descriptor_members));
	atexit(destroy_havok_descriptor_type);
}

// Forgets the name that g_havok_swept_shape_type may have been given.
// @retail 0x379910
void destroy_havok_swept_shape_type()
{
	g_havok_swept_shape_type.~c_havok_type_descriptor();
}

// hkConvexSweepShape: the class of swept shapes. Settings: childShape, maxLinearVelocity, linearVelocityClipDiff.
// @retail 0x378bc0
void construct_havok_swept_shape_type()
{
	new (&g_havok_swept_shape_type) c_havok_type_descriptor("hkConvexSweepShape", &g_havok_rounded_shape_type,
		g_havok_swept_shape_callback_table, 20, k_no_list, LIST(g_havok_swept_shape_members));
	atexit(destroy_havok_swept_shape_type);
}

// Forgets the name that g_havok_rounded_shape_type may have been given.
// @retail 0x379920
void destroy_havok_rounded_shape_type()
{
	g_havok_rounded_shape_type.~c_havok_type_descriptor();
}

// hkConvexShape: the class of convex shapes with a radius, the parent of box, capsule, hull, sphere, triangle and swept shape.
// Settings: radius.
// @retail 0x378c20
void construct_havok_rounded_shape_type()
{
	new (&g_havok_rounded_shape_type) c_havok_type_descriptor("hkConvexShape", &g_havok_rounded_shape_parent_type,
		0, 8, k_no_list, LIST(g_havok_rounded_shape_members));
	atexit(destroy_havok_rounded_shape_type);
}

// Forgets the name that g_havok_rounded_shape_parent_type may have been given.
// @retail 0x379930
void destroy_havok_rounded_shape_parent_type()
{
	g_havok_rounded_shape_parent_type.~c_havok_type_descriptor();
}

// hkSphereRepShape: the class between all shapes and those with a radius; multispheres derive from it too.
// @retail 0x378c50
void construct_havok_rounded_shape_parent_type()
{
	new (&g_havok_rounded_shape_parent_type) c_havok_type_descriptor("hkSphereRepShape", &g_havok_shape_base_type,
		0, 4, k_no_list, k_no_list);
	atexit(destroy_havok_rounded_shape_parent_type);
}

// Forgets the name that g_havok_shape_base_type may have been given.
// @retail 0x379940
void destroy_havok_shape_base_type()
{
	g_havok_shape_base_type.~c_havok_type_descriptor();
}

// hkShape: the class that all shapes derive from. Settings: userData.
// @retail 0x378c80
void construct_havok_shape_base_type()
{
	new (&g_havok_shape_base_type) c_havok_type_descriptor("hkShape", &g_havok_base_type_descriptor,
		0, 4, k_no_list, LIST(g_havok_shape_base_members));
	atexit(destroy_havok_shape_base_type);
}

// Forgets the name that g_havok_capsule_type may have been given.
// @retail 0x379950
void destroy_havok_capsule_type()
{
	g_havok_capsule_type.~c_havok_type_descriptor();
}

// hkCapsuleShape: the class of capsules. Settings: vertexA, vertexB.
// @retail 0x378cb0
void construct_havok_capsule_type()
{
	new (&g_havok_capsule_type) c_havok_type_descriptor("hkCapsuleShape", &g_havok_rounded_shape_type,
		g_havok_capsule_callback_table, 48, k_no_list, LIST(g_havok_capsule_members));
	atexit(destroy_havok_capsule_type);
}

// Forgets the name that g_havok_sphere_type may have been given.
// @retail 0x379960
void destroy_havok_sphere_type()
{
	g_havok_sphere_type.~c_havok_type_descriptor();
}

// hkSphereShape: the class of spheres.
// @retail 0x378cf0
void construct_havok_sphere_type()
{
	new (&g_havok_sphere_type) c_havok_type_descriptor("hkSphereShape", &g_havok_rounded_shape_type,
		g_havok_sphere_callback_table, 8, k_no_list, k_no_list);
	atexit(destroy_havok_sphere_type);
}

// Forgets the name that g_havok_transform_shape_type may have been given.
// @retail 0x379970
void destroy_havok_transform_shape_type()
{
	g_havok_transform_shape_type.~c_havok_type_descriptor();
}

// hkTransformShape: the class of shapes that place a child shape by a transform. Settings: childShape, transform.
// @retail 0x378d20
void construct_havok_transform_shape_type()
{
	new (&g_havok_transform_shape_type) c_havok_type_descriptor("hkTransformShape", &g_havok_shape_base_type,
		g_havok_transform_shape_callback_table, 80, k_no_list, LIST(g_havok_transform_shape_members));
	atexit(destroy_havok_transform_shape_type);
}

// Forgets the name that g_havok_mask_filter_type may have been given.
// @retail 0x379980
void destroy_havok_mask_filter_type()
{
	g_havok_mask_filter_type.~c_havok_type_descriptor();
}

// hkGroupFilter: the class of the collision filter that tests group masks. Settings: nextFreeSystemGroup, collisionLookupTable.
// @retail 0x378d60
void construct_havok_mask_filter_type()
{
	new (&g_havok_mask_filter_type) c_havok_type_descriptor("hkGroupFilter", &g_havok_filter_type,
		g_havok_mask_filter_callback_table, 132, k_no_list, LIST(g_havok_mask_filter_members));
	atexit(destroy_havok_mask_filter_type);
}

// Forgets the name that g_havok_shape_collection_type may have been given.
// @retail 0x379990
void destroy_havok_shape_collection_type()
{
	g_havok_shape_collection_type.~c_havok_type_descriptor();
}

// hkShapeCollection: the base class of shapes that hold several child shapes.
// @retail 0x378da0
void construct_havok_shape_collection_type()
{
	new (&g_havok_shape_collection_type) c_havok_type_descriptor("hkShapeCollection", &g_havok_shape_base_type,
		0, 4, k_no_list, k_no_list);
	atexit(destroy_havok_shape_collection_type);
}

// Forgets the name that g_havok_child_wrapper_type may have been given.
// @retail 0x3799a0
void destroy_havok_child_wrapper_type()
{
	g_havok_child_wrapper_type.~c_havok_type_descriptor();
}

// hkConvexWelderShape: the class of shapes that wrap one child shape. Settings: compoundShapeToBeWelded.
// @retail 0x378dd0
void construct_havok_child_wrapper_type()
{
	new (&g_havok_child_wrapper_type) c_havok_type_descriptor("hkConvexWelderShape", &g_havok_shape_base_type,
		g_havok_child_wrapper_callback_table, 8, k_no_list, LIST(g_havok_child_wrapper_members));
	atexit(destroy_havok_child_wrapper_type);
}

// Forgets the name that g_havok_shape_reference_type may have been given.
// @retail 0x3799b0
void destroy_havok_shape_reference_type()
{
	g_havok_shape_reference_type.~c_havok_type_descriptor();
}

// hkBvTreeShape: the class of shapes that refer to another shape, the parent of the tree shape. Settings: shapeCollection.
// @retail 0x378e10
void construct_havok_shape_reference_type()
{
	new (&g_havok_shape_reference_type) c_havok_type_descriptor("hkBvTreeShape", &g_havok_shape_base_type,
		0, 8, k_no_list, LIST(g_havok_shape_reference_members));
	atexit(destroy_havok_shape_reference_type);
}

// Forgets the name that g_havok_multisphere_type may have been given.
// @retail 0x3799c0
void destroy_havok_multisphere_type()
{
	g_havok_multisphere_type.~c_havok_type_descriptor();
}

// hkMultiSphereShape: the class of shapes made of several spheres. Settings: spheres.
// @retail 0x378e40
void construct_havok_multisphere_type()
{
	new (&g_havok_multisphere_type) c_havok_type_descriptor("hkMultiSphereShape", &g_havok_rounded_shape_parent_type,
		g_havok_multisphere_callback_table, 16, k_no_list, LIST(g_havok_multisphere_members));
	atexit(destroy_havok_multisphere_type);
}

// Forgets the name that g_havok_triangle_type may have been given.
// @retail 0x3799d0
void destroy_havok_triangle_type()
{
	g_havok_triangle_type.~c_havok_type_descriptor();
}

// hkTriangleShape: the class of triangle shapes. Settings: vertexA, vertexB, vertexC.
// @retail 0x378e80
void construct_havok_triangle_type()
{
	new (&g_havok_triangle_type) c_havok_type_descriptor("hkTriangleShape", &g_havok_rounded_shape_type,
		g_havok_triangle_callback_table, 64, k_no_list, LIST(g_havok_triangle_members));
	atexit(destroy_havok_triangle_type);
}

// Forgets the name that g_havok_convex_hull_type may have been given.
// @retail 0x3799e0
void destroy_havok_convex_hull_type()
{
	g_havok_convex_hull_type.~c_havok_type_descriptor();
}

// hkConvexVerticesShape: the class of convex hull shapes. Settings: vertices, planeEquations.
// @retail 0x378ec0
void construct_havok_convex_hull_type()
{
	new (&g_havok_convex_hull_type) c_havok_type_descriptor("hkConvexVerticesShape", &g_havok_rounded_shape_type,
		g_havok_convex_hull_callback_table, 32, k_no_list, LIST(g_havok_convex_hull_members));
	atexit(destroy_havok_convex_hull_type);
}

// Forgets the name that g_havok_shape_list_type may have been given.
// @retail 0x3799f0
void destroy_havok_shape_list_type()
{
	g_havok_shape_list_type.~c_havok_type_descriptor();
}

// hkListShape: the class of shapes that are a list of other shapes. Settings: childShapes, childShapeFilterInfo.
// @retail 0x378f00
void construct_havok_shape_list_type()
{
	new (&g_havok_shape_list_type) c_havok_type_descriptor("hkListShape", &g_havok_shape_collection_type,
		g_havok_shape_list_callback_table, 28, k_no_list, LIST(g_havok_shape_list_members));
	atexit(destroy_havok_shape_list_type);
}

// Forgets the name that g_havok_contact_listener_type may have been given.
// @retail 0x379a00
void destroy_havok_contact_listener_type()
{
	g_havok_contact_listener_type.~c_havok_type_descriptor();
}

// hkPhantomCallbackShape: the class of shapes that listen for their contacts.
// @retail 0x378f40
void construct_havok_contact_listener_type()
{
	new (&g_havok_contact_listener_type) c_havok_type_descriptor("hkPhantomCallbackShape", &g_havok_shape_base_type,
		0, 4, k_no_list, k_no_list);
	atexit(destroy_havok_contact_listener_type);
}

// Forgets the name that g_havok_tree_shape_type may have been given.
// @retail 0x379a10
void destroy_havok_tree_shape_type()
{
	g_havok_tree_shape_type.~c_havok_type_descriptor();
}

// hkMoppBvTreeShape: the class of shapes that search their children through a tree. Settings: code.
// @retail 0x378f70
void construct_havok_tree_shape_type()
{
	new (&g_havok_tree_shape_type) c_havok_type_descriptor("hkMoppBvTreeShape", &g_havok_shape_reference_type,
		g_havok_tree_shape_callback_table, 12, k_no_list, LIST(g_havok_tree_shape_members));
	atexit(destroy_havok_tree_shape_type);
}

// Forgets the name that g_havok_paired_shape_type may have been given.
// @retail 0x379a20
void destroy_havok_paired_shape_type()
{
	g_havok_paired_shape_type.~c_havok_type_descriptor();
}

// hkBvShape: the class of shapes made of a pair of shapes. Settings: boundingVolumeShape, childShape.
// @retail 0x378fb0
void construct_havok_paired_shape_type()
{
	new (&g_havok_paired_shape_type) c_havok_type_descriptor("hkBvShape", &g_havok_shape_base_type,
		g_havok_paired_shape_callback_table, 12, k_no_list, LIST(g_havok_paired_shape_members));
	atexit(destroy_havok_paired_shape_type);
}

// Forgets the name that g_havok_box_shape_type may have been given.
// @retail 0x379a30
void destroy_havok_box_shape_type()
{
	g_havok_box_shape_type.~c_havok_type_descriptor();
}

// hkBoxShape: the class of box shapes. Settings: halfExtents.
// @retail 0x378ff0
void construct_havok_box_shape_type()
{
	new (&g_havok_box_shape_type) c_havok_type_descriptor("hkBoxShape", &g_havok_rounded_shape_type,
		g_havok_box_shape_callback_table, 32, k_no_list, LIST(g_havok_box_shape_members));
	atexit(destroy_havok_box_shape_type);
}

// Forgets the name that g_havok_filter_type may have been given.
// @retail 0x379a40
void destroy_havok_filter_type()
{
	g_havok_filter_type.~c_havok_type_descriptor();
}

// hkCollisionFilter: the base class of collision filters; the world takes such an object as its filter.
// @retail 0x379030
void construct_havok_filter_type()
{
	new (&g_havok_filter_type) c_havok_type_descriptor("hkCollisionFilter", &g_havok_base_type_descriptor,
		0, 1, k_no_list, k_no_list);
	atexit(destroy_havok_filter_type);
}

// Forgets the name that g_havok_transform_volume_type may have been given.
// @retail 0x379a60
void destroy_havok_transform_volume_type()
{
	g_havok_transform_volume_type.~c_havok_type_descriptor();
}

// hkSimpleShapePhantom: the class of query volumes with a shape and a transform.
// @retail 0x3790a0
void construct_havok_transform_volume_type()
{
	new (&g_havok_transform_volume_type) c_havok_type_descriptor("hkSimpleShapePhantom", &g_havok_placed_shape_type,
		g_havok_transform_volume_callback_table, 96, k_no_list, k_no_list);
	atexit(destroy_havok_transform_volume_type);
}

// Forgets the name that g_havok_world_type may have been given.
// @retail 0x379a70
void destroy_havok_world_type()
{
	g_havok_world_type.~c_havok_type_descriptor();
}

// hkWorld: the class of physics worlds. 26 settings: gravity, enableSimulationIslands, broadPhaseQuerySize, broadPhaseWorldMin and
// others. Declares SolverType.
// @retail 0x3790d0
void construct_havok_world_type()
{
	new (&g_havok_world_type) c_havok_type_descriptor("hkWorld", &g_havok_base_type_descriptor,
		g_havok_world_callback_table, 144, LIST(g_havok_world_enums), LIST(g_havok_world_members));
	atexit(destroy_havok_world_type);
}

// Forgets the name that g_havok_rigid_body_type may have been given.
// @retail 0x379a80
void destroy_havok_rigid_body_type()
{
	g_havok_rigid_body_type.~c_havok_type_descriptor();
}

// hkRigidBody: the class of rigid bodies; the world inserts such objects as entities. 13 settings: position, rotation,
// linearVelocity, angularVelocity and others. Declares DeactivatorType and MotionType.
// @retail 0x379110
void construct_havok_rigid_body_type()
{
	new (&g_havok_rigid_body_type) c_havok_type_descriptor("hkRigidBody", &g_havok_entity_type,
		g_havok_rigid_body_callback_table, 192, LIST(g_havok_rigid_body_enums), LIST(g_havok_rigid_body_members));
	atexit(destroy_havok_rigid_body_type);
}

// Forgets the name that g_havok_box_volume_type may have been given.
// @retail 0x379a90
void destroy_havok_box_volume_type()
{
	g_havok_box_volume_type.~c_havok_type_descriptor();
}

// hkAabbPhantom: the class of query volumes given by a lowest and a highest corner. Settings: min, max.
// @retail 0x379150
void construct_havok_box_volume_type()
{
	new (&g_havok_box_volume_type) c_havok_type_descriptor("hkAabbPhantom", &g_havok_query_volume_type,
		g_havok_box_volume_callback_table, 64, k_no_list, LIST(g_havok_box_volume_members));
	atexit(destroy_havok_box_volume_type);
}

// Forgets the name that g_havok_ragdoll_type may have been given.
// @retail 0x379aa0
void destroy_havok_ragdoll_type()
{
	g_havok_ragdoll_type.~c_havok_type_descriptor();
}

// hkRagdollConstraint: the class of ragdoll joints. 12 settings: pivotInA, pivotInB, planeAxisInA, planeAxisInB and others.
// @retail 0x379190
void construct_havok_ragdoll_type()
{
	new (&g_havok_ragdoll_type) c_havok_type_descriptor("hkRagdollConstraint", &g_havok_joint_base_type,
		g_havok_ragdoll_callback_table, 144, k_no_list, LIST(g_havok_ragdoll_members));
	atexit(destroy_havok_ragdoll_type);
}

// Forgets the name that g_havok_limited_hinge_type may have been given.
// @retail 0x379ab0
void destroy_havok_limited_hinge_type()
{
	g_havok_limited_hinge_type.~c_havok_type_descriptor();
}

// hkLimitedHingeConstraint: the class of hinge joints with angle limits. 10 settings: pivotInA, pivotInB, axleInA, axleInB and others.
// @retail 0x3791d0
void construct_havok_limited_hinge_type()
{
	new (&g_havok_limited_hinge_type) c_havok_type_descriptor("hkLimitedHingeConstraint", &g_havok_joint_base_type,
		g_havok_limited_hinge_callback_table, 144, k_no_list, LIST(g_havok_limited_hinge_members));
	atexit(destroy_havok_limited_hinge_type);
}

// Forgets the name that g_havok_hinge_type may have been given.
// @retail 0x379ac0
void destroy_havok_hinge_type()
{
	g_havok_hinge_type.~c_havok_type_descriptor();
}

// hkHingeConstraint: the class of plain hinge joints. 5 settings: pivotInA, pivotInB, axleInB, perpToAxleInA1 and others.
// @retail 0x379210
void construct_havok_hinge_type()
{
	new (&g_havok_hinge_type) c_havok_type_descriptor("hkHingeConstraint", &g_havok_joint_base_type,
		g_havok_hinge_callback_table, 96, k_no_list, LIST(g_havok_hinge_members));
	atexit(destroy_havok_hinge_type);
}

// Forgets the name that g_havok_ball_socket_type may have been given.
// @retail 0x379ad0
void destroy_havok_ball_socket_type()
{
	g_havok_ball_socket_type.~c_havok_type_descriptor();
}

// hkBallAndSocketConstraint: the class of ball and socket joints. Settings: pivotInA, pivotInB.
// @retail 0x379250
void construct_havok_ball_socket_type()
{
	new (&g_havok_ball_socket_type) c_havok_type_descriptor("hkBallAndSocketConstraint", &g_havok_joint_base_type,
		g_havok_ball_socket_callback_table, 48, k_no_list, LIST(g_havok_ball_socket_members));
	atexit(destroy_havok_ball_socket_type);
}

// Forgets the name that g_havok_motion_deactivator_type may have been given.
// @retail 0x379ae0
void destroy_havok_motion_deactivator_type()
{
	g_havok_motion_deactivator_type.~c_havok_type_descriptor();
}

// hkSpatialRigidBodyDeactivator: the class of deactivators that put a body to sleep by how little it moves. 5 settings: radiusSqrd,
// minHighFrequencyTranslation, minHighFrequencyRotation, minLowFrequencyTranslation and others.
// @retail 0x379290
void construct_havok_motion_deactivator_type()
{
	new (&g_havok_motion_deactivator_type) c_havok_type_descriptor("hkSpatialRigidBodyDeactivator", &g_havok_entity_deactivator_type,
		g_havok_motion_deactivator_callback_table, 20, k_no_list, LIST(g_havok_motion_deactivator_members));
	atexit(destroy_havok_motion_deactivator_type);
}

// Forgets the name that g_havok_spring_type may have been given.
// @retail 0x379af0
void destroy_havok_spring_type()
{
	g_havok_spring_type.~c_havok_type_descriptor();
}

// hkStiffSpringConstraint: the class of spring joints. Settings: pivotInA, pivotInB, springLength.
// @retail 0x3792d0
void construct_havok_spring_type()
{
	new (&g_havok_spring_type) c_havok_type_descriptor("hkStiffSpringConstraint", &g_havok_joint_base_type,
		g_havok_spring_callback_table, 64, k_no_list, LIST(g_havok_spring_members));
	atexit(destroy_havok_spring_type);
}

// Forgets the name that g_havok_prismatic_type may have been given.
// @retail 0x379b00
void destroy_havok_prismatic_type()
{
	g_havok_prismatic_type.~c_havok_type_descriptor();
}

// hkPrismaticConstraint: the class of joints that slide along one axis. 9 settings: pivotInA, pivotInB, shaftInA, shaftInB and others.
// @retail 0x379310
void construct_havok_prismatic_type()
{
	new (&g_havok_prismatic_type) c_havok_type_descriptor("hkPrismaticConstraint", &g_havok_joint_base_type,
		g_havok_prismatic_joint_callback_table, 160, k_no_list, LIST(g_havok_prismatic_members));
	atexit(destroy_havok_prismatic_type);
}

// Forgets the name that g_havok_property_type may have been given.
// @retail 0x379b50
void destroy_havok_property_type()
{
	g_havok_property_type.~c_havok_type_descriptor();
}

// Property: the record of a property of an object: a key and a value. Settings: key, value.
// @retail 0x3793b0
void construct_havok_property_type()
{
	new (&g_havok_property_type) c_havok_type_descriptor("Property", 0,
		0, 8, k_no_list, LIST(g_havok_property_members));
	atexit(destroy_havok_property_type);
}

// Forgets the name that g_havok_world_object_type may have been given.
// @retail 0x379b40
void destroy_havok_world_object_type()
{
	g_havok_world_object_type.~c_havok_type_descriptor();
}

// hkWorldObject: the base class of the entities and query volumes in a world. Settings: collisionFilterInfo, shape, broadPhaseType,
// properties. Declares BroadPhaseType.
// @retail 0x3793e0
void construct_havok_world_object_type()
{
	new (&g_havok_world_object_type) c_havok_type_descriptor("hkWorldObject", &g_havok_base_type_descriptor,
		0, 24, LIST(g_havok_world_object_enums), LIST(g_havok_world_object_members));
	atexit(destroy_havok_world_object_type);
}

// Forgets the name that g_havok_query_volume_type may have been given.
// @retail 0x379b60
void destroy_havok_query_volume_type()
{
	g_havok_query_volume_type.~c_havok_type_descriptor();
}

// hkPhantom: the base class of volumes that track overlaps.
// @retail 0x379420
void construct_havok_query_volume_type()
{
	new (&g_havok_query_volume_type) c_havok_type_descriptor("hkPhantom", &g_havok_world_object_type,
		0, 24, k_no_list, k_no_list);
	atexit(destroy_havok_query_volume_type);
}

// Forgets the name that g_havok_placed_shape_type may have been given.
// @retail 0x379b70
void destroy_havok_placed_shape_type()
{
	g_havok_placed_shape_type.~c_havok_type_descriptor();
}

// hkShapePhantom: the class of query shapes with a transform, the parent of the transform volume. Settings: transform.
// @retail 0x379450
void construct_havok_placed_shape_type()
{
	new (&g_havok_placed_shape_type) c_havok_type_descriptor("hkShapePhantom", &g_havok_query_volume_type,
		0, 96, k_no_list, LIST(g_havok_placed_shape_members));
	atexit(destroy_havok_placed_shape_type);
}

// Forgets the name that g_havok_entity_type may have been given.
// @retail 0x379b80
void destroy_havok_entity_type()
{
	g_havok_entity_type.~c_havok_type_descriptor();
}

// hkEntity: the class of physics entities, the parent of rigid bodies. Settings: collisionResponse, processContactCallbackDelay.
// Declares ResponseType.
// @retail 0x379480
void construct_havok_entity_type()
{
	new (&g_havok_entity_type) c_havok_type_descriptor("hkEntity", &g_havok_world_object_type,
		0, 28, LIST(g_havok_entity_enums), LIST(g_havok_entity_members));
	atexit(destroy_havok_entity_type);
}

// Forgets the name that g_havok_action_type may have been given.
// @retail 0x379b90
void destroy_havok_action_type()
{
	g_havok_action_type.~c_havok_type_descriptor();
}

// hkAction: the base class of world actions. Settings: userData.
// @retail 0x3794c0
void construct_havok_action_type()
{
	new (&g_havok_action_type) c_havok_type_descriptor("hkAction", &g_havok_base_type_descriptor,
		0, 4, k_no_list, LIST(g_havok_action_members));
	atexit(destroy_havok_action_type);
}

// Forgets the name that g_havok_constraint_type may have been given.
// @retail 0x379ba0
void destroy_havok_constraint_type()
{
	g_havok_constraint_type.~c_havok_type_descriptor();
}

// hkConstraint: the base class of constraints. Settings: bodyA, bodyB, userData.
// @retail 0x3794f0
void construct_havok_constraint_type()
{
	new (&g_havok_constraint_type) c_havok_type_descriptor("hkConstraint", &g_havok_base_type_descriptor,
		0, 12, k_no_list, LIST(g_havok_constraint_members));
	atexit(destroy_havok_constraint_type);
}

// Forgets the name that g_havok_joint_base_type may have been given.
// @retail 0x379bc0
void destroy_havok_joint_base_type()
{
	g_havok_joint_base_type.~c_havok_type_descriptor();
}

// hkRigidConstraint: the class between constraints and the six kinds of joints.
// @retail 0x379540
void construct_havok_joint_base_type()
{
	new (&g_havok_joint_base_type) c_havok_type_descriptor("hkRigidConstraint", &g_havok_constraint_type,
		0, 12, k_no_list, k_no_list);
	atexit(destroy_havok_joint_base_type);
}

// Forgets the name that g_havok_entity_deactivator_type may have been given.
// @retail 0x379bd0
void destroy_havok_entity_deactivator_type()
{
	g_havok_entity_deactivator_type.~c_havok_type_descriptor();
}

// hkRigidBodyDeactivator: the parent class of the motion deactivator and the shared deactivator.
// @retail 0x379570
void construct_havok_entity_deactivator_type()
{
	new (&g_havok_entity_deactivator_type) c_havok_type_descriptor("hkRigidBodyDeactivator", &g_havok_deactivator_base_type,
		0, 1, k_no_list, k_no_list);
	atexit(destroy_havok_entity_deactivator_type);
}

// Forgets the name that g_havok_deactivator_base_type may have been given.
// @retail 0x379be0
void destroy_havok_deactivator_base_type()
{
	g_havok_deactivator_base_type.~c_havok_type_descriptor();
}

// hkEntityDeactivator: the class at the root of the deactivators.
// @retail 0x3795a0
void construct_havok_deactivator_base_type()
{
	new (&g_havok_deactivator_base_type) c_havok_type_descriptor("hkEntityDeactivator", &g_havok_base_type_descriptor,
		0, 1, k_no_list, k_no_list);
	atexit(destroy_havok_deactivator_base_type);
}

// Forgets the name that g_havok_shared_deactivator_type may have been given.
// @retail 0x379bf0
void destroy_havok_shared_deactivator_type()
{
	g_havok_shared_deactivator_type.~c_havok_type_descriptor();
}

// hkFakeRigidBodyDeactivator: the class of the deactivator that never lets a body sleep.
// @retail 0x3795d0
void construct_havok_shared_deactivator_type()
{
	new (&g_havok_shared_deactivator_type) c_havok_type_descriptor("hkFakeRigidBodyDeactivator", &g_havok_entity_deactivator_type,
		g_havok_shared_deactivator_callback_table, 1, k_no_list, k_no_list);
	atexit(destroy_havok_shared_deactivator_type);
}

// Forgets the name that g_havok_default_filter_type may have been given.
// @retail 0x379c40
void destroy_havok_default_filter_type()
{
	g_havok_default_filter_type.~c_havok_type_descriptor();
}

// hkNullCollisionFilter: the class of the default collision filter.
// @retail 0x379690
void construct_havok_default_filter_type()
{
	new (&g_havok_default_filter_type) c_havok_type_descriptor("hkNullCollisionFilter", &g_havok_filter_type,
		g_havok_default_filter_callback_table, 1, k_no_list, k_no_list);
	atexit(destroy_havok_default_filter_type);
}
