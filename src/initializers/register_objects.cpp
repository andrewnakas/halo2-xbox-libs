// Constructors and one destructor of game objects that get the object in a register: the linker gave them that convention because nothing
// else calls them. They are the game's and match there. The eight bodies here only stand in for them: they are made up, and use the object
// in the same way, so that the call comes out the same. The checker shows them as "near", which means nothing. They must stay in one
// file with their callers. (Only for the compiler; see docs/STEERED.md.)
// @flags /O2 /arch:SSE /d2inlT-60
// @ltcg
// @nopin
#include "initializers_lib.h"
#include "layout_checks.h"

struct s_object { long words[5]; };     // any of them; the words mean nothing
CHECK_SIZE(s_object, 0x14);
extern s_object g_shader_cache, g_session_lifecycle_state, g_cache_file_table,
	g_network_runtime_objects, g_window_manager, g_online_result_upload_connection;

struct s_upload_storage
{
	void *buffer;                   // 0x0
	long capacity;                  // 0x4: bytes
	long bytes_written;             // 0x8
	long upload_pending;            // 0xc
	long attempt_count;             // 0x10
	dword expires;                  // 0x14: milliseconds, as GetTickCount counts them
};
CHECK_SIZE(s_upload_storage, 0x18);
extern s_upload_storage g_upload_storage;
extern long g_54760c;                // stands between the two, and nothing else uses it

// nowhere defined: calls that keep the stand-ins from being changed
void outside_1(long value);

#pragma inline_depth(0)

// Stands in for the constructor of the shader cache.
// @retail 0x01c4a0
void shader_cache_constructor(s_object *object)
{
	object->words[0] = 0;
	object->words[1] = 0;
	object->words[2] = 0;
}

// Stands in for the constructor of the states of a session.
// @retail 0x058e70
void session_states_constructor(s_object *object)
{
	object->words[0] = 0;
	object->words[1] = 0;
	object->words[3] = 0;
}

// Stands in for the constructor of the table of map cache files.
// @retail 0x2135c0
void cache_file_table_constructor(s_object *object)
{
	object->words[0] = 0;
	object->words[2] = 0;
	object->words[3] = 0;
}

// Stands in for the constructor of the network objects.
// @retail 0x0815e0
void network_objects_constructor(s_object *object)
{
	outside_1(1);
	object->words[0] = 0;
	outside_1(2);
	object->words[1] = 0;
}

// Stands in for the destructor of the network objects.
// @retail 0x0816f0
void network_objects_destructor(s_object *object)
{
	outside_1(3);
	object->words[0] = 0;
	outside_1(4);
	object->words[2] = 0;
}

// Stands in for the constructor of the window manager.
// @retail 0x147645
void window_manager_constructor(s_object *object)
{
	outside_1(5);
	object->words[0] = 0;
	outside_1(6);
	object->words[3] = 0;
}

// Stands in for the function that prepares an upload.
// @retail 0x0b62b0
void http_upload_initialize(s_object *object)
{
	outside_1(7);
	object->words[0] = 0;
	outside_1(8);
	object->words[1] = 0;
}

// Stands in for the constructor of the connection.
// @retail 0x0b5cd0
void http_connection_constructor(s_object *object)
{
	http_upload_initialize(object + 2);
	object->words[0] = 0;
	outside_1(9);
	object->words[1] = 0;
}

// ---- the functions of the initializers

// The renderer's cache of vertex programs and streams.
// @retail 0x3762f0
void construct_shader_cache()
{
	shader_cache_constructor(&g_shader_cache);
}

// The party and match sessions with all their states.
// @retail 0x376a20
void construct_session_lifecycle_state()
{
	session_states_constructor(&g_session_lifecycle_state);
}

// The table of the open map cache files.
// @retail 0x377f00
void construct_cache_file_table()
{
	cache_file_table_constructor(&g_cache_file_table);
}

// Runs the destructors of the parts of the network objects.
// @retail 0x379720
void destroy_network_runtime_objects()
{
	network_objects_destructor(&g_network_runtime_objects);
}

// The network link, the message services, the sessions and the simulated world.
// @retail 0x376a50
void construct_network_runtime_objects()
{
	network_objects_constructor(&g_network_runtime_objects);
	atexit(destroy_network_runtime_objects);
}

// The windows of the menus.
// @retail 0x3772f0
void construct_window_manager()
{
	window_manager_constructor(&g_window_manager);
}

// The connection that sends the results of a game, and the file that it sends: there is none yet.
// @retail 0x376bf0
void construct_online_result_upload_connection()
{
	http_connection_constructor(&g_online_result_upload_connection);
	g_54760c = 0;
	g_upload_storage.buffer = 0;
	g_upload_storage.capacity = 0;
	g_upload_storage.bytes_written = 0;
	g_upload_storage.upload_pending = 0;
	g_upload_storage.attempt_count = 0;
	g_upload_storage.expires = 0;
}
