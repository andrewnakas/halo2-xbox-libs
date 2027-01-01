// Constructs six objects of the game whose constructors get the object in a register, and destroys one of them. Begin at the line "the
// functions of the library"; the eight functions in front of it are there only for the compiler.
//
// The linker of the original saw the whole game at once. A function that only one other calls could take its arguments in any register, and
// so it was with these constructors. To make the same calls, the compiler has to see functions here that use their object in the same
// way. The real ones are the game's and are in halo2-decompiled; the eight bodies here are made up and only stand in for them. So the
// checker finds that their code differs from the original and calls them "near": that is as it should be. Only the seven functions after
// them have to match. The stand-ins must stay in one file with their callers. (See docs/STEERED.md. With @nopin the functions here may
// get their arguments in registers.)
// _cinit (src/xapilib/startup.cpp) calls the six construct_ functions before the game starts, see initializers_lib.h.
// @flags /O2 /Ob1 /arch:SSE
// @ltcg
// @nopin
#include "initializers_lib.h"
#include "layout_checks.h"

struct s_object { long words[5]; };     // any object; the words mean nothing
CHECK_SIZE(s_object, 0x14);
extern s_object g_shader_cache, g_session_lifecycle_state, g_cache_file_table,
	g_network_runtime_objects, g_window_manager, g_online_result_upload_connection;

struct s_upload_storage
{
	void *buffer;                   // 0x0
	long capacity;                  // 0x4: bytes in the buffer
	long bytes_written;             // 0x8: of them, those that are used
	long upload_pending;            // 0xc: not 0 while a file waits to be sent. The game uses only the first byte
	long attempt_count;             // 0x10: attempts to send it that have failed
	dword expires;                  // 0x14: when an attempt counts as failed, in milliseconds, as GetTickCount counts them
};
CHECK_SIZE(s_upload_storage, 0x18);
extern s_upload_storage g_upload_storage;
extern long g_unused_upload_value;      // is between the connection and g_upload_storage; nothing else uses it

// Not defined anywhere. Calls of it keep the compiler from changing the stand-ins.
void outside(long value);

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
	outside(1);
	object->words[0] = 0;
	outside(2);
	object->words[1] = 0;
}

// Stands in for the destructor of the network objects.
// @retail 0x0816f0
void network_objects_destructor(s_object *object)
{
	outside(3);
	object->words[0] = 0;
	outside(4);
	object->words[2] = 0;
}

// Stands in for the constructor of the window manager.
// @retail 0x147645
void window_manager_constructor(s_object *object)
{
	outside(5);
	object->words[0] = 0;
	outside(6);
	object->words[3] = 0;
}

// Stands in for the function that prepares an upload.
// @retail 0x0b62b0
void http_upload_initialize(s_object *object)
{
	outside(7);
	object->words[0] = 0;
	outside(8);
	object->words[1] = 0;
}

// Stands in for the constructor of the connection.
// @retail 0x0b5cd0
void http_connection_constructor(s_object *object)
{
	http_upload_initialize(object + 2);
	object->words[0] = 0;
	outside(9);
	object->words[1] = 0;
}

// ---- the functions of the library

// Constructs the renderer's cache of vertex programs and vertex streams.
// @retail 0x3762f0
void construct_shader_cache()
{
	shader_cache_constructor(&g_shader_cache);
}

// Constructs what manages the sessions of the party and of the match, with all the states that they pass through.
// @retail 0x376a20
void construct_session_lifecycle_state()
{
	session_states_constructor(&g_session_lifecycle_state);
}

// Constructs the table of the map files that are open.
// @retail 0x377f00
void construct_cache_file_table()
{
	cache_file_table_constructor(&g_cache_file_table);
}

// Calls the game's network destructor for the link, message services, sessions and simulated world.
// @retail 0x379720
void destroy_network_runtime_objects()
{
	network_objects_destructor(&g_network_runtime_objects);
}

// Constructs the objects of the network: the link, the message services, the sessions and the simulated world.
// @retail 0x376a50
void construct_network_runtime_objects()
{
	network_objects_constructor(&g_network_runtime_objects);
	atexit(destroy_network_runtime_objects);
}

// Constructs the window manager, which owns the windows of the menus.
// @retail 0x3772f0
void construct_window_manager()
{
	window_manager_constructor(&g_window_manager);
}

// Constructs the connection that sends the results of a game, and sets the record of the file to be sent to 0: there is none yet.
// @retail 0x376bf0
void construct_online_result_upload_connection()
{
	http_connection_constructor(&g_online_result_upload_connection);
	g_unused_upload_value = 0;
	g_upload_storage.buffer = 0;
	g_upload_storage.capacity = 0;
	g_upload_storage.bytes_written = 0;
	g_upload_storage.upload_pending = 0;
	g_upload_storage.attempt_count = 0;
	g_upload_storage.expires = 0;
}
