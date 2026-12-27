// Objects of the game itself: arrays of players, hash tables, and some whose destructors do nothing.
// More of them: simulation_entities.cpp, online_requests.cpp (compiled for size), register_objects.cpp (constructors that get the object
// in a register).
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// ---- arrays of players

struct s_player_slots;                  // four players: sign-in, profile, settings
extern s_player_slots g_player_slots;
void __stdcall player_slots_construct(s_player_slots *slots);
// @symbol ?player_slots_construct@@YGXPAUs_player_slots@@@Z 0x18f548

// The four player slots, one for each controller.
// @retail 0x3778a1
void construct_player_slots()
{
	player_slots_construct(&g_player_slots);
}

struct s_postgame_player { byte unknown_0[0x114]; };
CHECK_SIZE(s_postgame_player, 0x114);
struct s_postgame_team { byte unknown_0[0x84]; };
CHECK_SIZE(s_postgame_team, 0x84);
extern s_postgame_player g_postgame_players[16];
extern s_postgame_team g_postgame_teams[16];

// Calls `constructor` for each of the elements, with the element in ecx. The type of the constructor does not matter here.
void __stdcall vector_constructor_iterator(void *array, long size, long count, void (*constructor)());
// @symbol ?vector_constructor_iterator@@YGXPAXJJP6AXXZ@Z 0x20670
void postgame_player_constructor();     // each empties the texts of one row
void postgame_team_constructor();
// @symbol ?postgame_player_constructor@@YAXXZ 0x232d54
// @symbol ?postgame_team_constructor@@YAXXZ 0x232d67

#define k_count(array) (sizeof(array) / sizeof(array[0]))

// The rows of the players on the screen after a game.
// @retail 0x3781d1
void construct_postgame_players()
{
	vector_constructor_iterator(g_postgame_players, sizeof(g_postgame_players[0]), k_count(g_postgame_players), postgame_player_constructor);
}

// The rows of the teams on the same screen.
// @retail 0x3781e8
void construct_postgame_teams()
{
	vector_constructor_iterator(g_postgame_teams, sizeof(g_postgame_teams[0]), k_count(g_postgame_teams), postgame_team_constructor);
}

// ---- hash tables: the global is a pointer, empty at the start; at the exit the memory goes back to where it came from

struct c_data_allocator
{
	virtual void *allocate(long size) = 0;
	virtual void deallocate(void *block) = 0;
};
CHECK_SIZE(c_data_allocator, 0x4);
struct s_hash_table
{
	byte unknown_0[0x34];           // name, sizes, functions
	c_data_allocator *allocator;    // 0x34
};
CHECK_SIZE(s_hash_table, 0x38);
extern s_hash_table *g_transparent_plane_table, *g_font_glyph_lookup_table, *g_firing_position_owners;

// Frees the table, if there is one.
// @retail 0x3796d0
void destroy_transparent_plane_table()
{
	if (g_transparent_plane_table)
		g_transparent_plane_table->allocator->deallocate(g_transparent_plane_table);
}

// The table of the planes that sort transparent geometry. Only its end is registered.
// @retail 0x376300
void construct_transparent_plane_table()
{
	atexit(destroy_transparent_plane_table);
}

// Frees the table, if there is one.
// @retail 0x379880
void destroy_font_glyph_lookup_table()
{
	if (g_font_glyph_lookup_table)
		g_font_glyph_lookup_table->allocator->deallocate(g_font_glyph_lookup_table);
}

// The table of the characters that are loaded, by font and code. Only its end is registered.
// @retail 0x377260
void construct_font_glyph_lookup_table()
{
	atexit(destroy_font_glyph_lookup_table);
}

// Frees the table, if there is one.
// @retail 0x3798c0
void destroy_firing_position_owners()
{
	if (g_firing_position_owners)
		g_firing_position_owners->allocator->deallocate(g_firing_position_owners);
}

// The table of the actors that have claimed a firing position. Only its end is registered.
// @retail 0x377ec0
void construct_firing_position_owners()
{
	atexit(destroy_firing_position_owners);
}

// ---- unknown objects: these pairs of functions are all that is left of them. The destructors come to nothing, and the constructors left
// no code either, so nothing tells which globals they were

// Does nothing.
// @retail 0x3796c0
void destroy_unknown_object_1()
{
}

// Registers the empty destructor above.
// @retail 0x3762e0
void construct_unknown_object_1()
{
	atexit(destroy_unknown_object_1);
}

// Does nothing.
// @retail 0x3796f0
void destroy_unknown_object_2()
{
}

// Registers the empty destructor above.
// @retail 0x376410
void construct_unknown_object_2()
{
	atexit(destroy_unknown_object_2);
}

// Does nothing.
// @retail 0x379700
void destroy_unknown_object_3()
{
}

// Registers the empty destructor above.
// @retail 0x376420
void construct_unknown_object_3()
{
	atexit(destroy_unknown_object_3);
}

// Does nothing.
// @retail 0x379860
void destroy_unknown_object_4()
{
}

// Registers the empty destructor above.
// @retail 0x377130
void construct_unknown_object_4()
{
	atexit(destroy_unknown_object_4);
}

// Does nothing.
// @retail 0x379870
void destroy_unknown_object_5()
{
}

// Registers the empty destructor above.
// @retail 0x377140
void construct_unknown_object_5()
{
	atexit(destroy_unknown_object_5);
}
