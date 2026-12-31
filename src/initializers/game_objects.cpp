// Constructs objects of the game itself when the title starts: the player slots and the rows of the screen after a game. For three hash
// tables, and for five objects of which nothing is left but an empty destructor, it only registers the function that destroys them at exit.
// Begin with the hash tables: they show how such a pair of functions belongs together.
// More objects of the game: simulation_entities.cpp, online_requests.cpp (compiled for size), register_objects.cpp (constructors that
// get the object in a register).
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// ---- arrays of players

struct s_player_slots;                  // four players: sign-in, profile, settings
extern s_player_slots g_player_slots;
void __stdcall player_slots_construct(s_player_slots *slots);
// @symbol ?player_slots_construct@@YGXPAUs_player_slots@@@Z 0x18f548

// Constructs the four player slots, one for each controller: who has signed in there, with profile and settings.
// @retail 0x3778a1
void construct_player_slots()
{
	player_slots_construct(&g_player_slots);
}

struct s_postgame_player { byte unknown_0[0x114]; };   // a row: name, place, score, kills and medals of a player
CHECK_SIZE(s_postgame_player, 0x114);
struct s_postgame_team { byte unknown_0[0x84]; };      // a row: name, score, place and color of a team
CHECK_SIZE(s_postgame_team, 0x84);
extern s_postgame_player g_postgame_players[16];
extern s_postgame_team g_postgame_teams[16];

// Calls `constructor` for each of the `count` elements of `size` bytes, with the element in ecx, as methods get their object. It is
// declared here without the element, because this file only hands its address on.
void __stdcall vector_constructor_iterator(void *array, long size, long count, void (*constructor)());
// @symbol ?vector_constructor_iterator@@YGXPAXJJP6AXXZ@Z 0x20670
// These two make the texts of one row empty.
void postgame_player_constructor();
void postgame_team_constructor();
// @symbol ?postgame_player_constructor@@YAXXZ 0x232d54
// @symbol ?postgame_team_constructor@@YAXXZ 0x232d67

// Constructs the rows of the 16 players on the screen after a game.
// @retail 0x3781d1
void construct_postgame_players()
{
	vector_constructor_iterator(g_postgame_players, sizeof(g_postgame_players[0]), COUNT(g_postgame_players), postgame_player_constructor);
}

// Constructs the rows of the 16 teams on the same screen.
// @retail 0x3781e8
void construct_postgame_teams()
{
	vector_constructor_iterator(g_postgame_teams, sizeof(g_postgame_teams[0]), COUNT(g_postgame_teams), postgame_team_constructor);
}

// ---- hash tables. The global is a pointer that is 0 until the game makes the table, so there is nothing to construct. The
// function for the end of the title, which never runs, would give the memory back to the allocator that it came from

// Gives out memory and takes it back.
struct c_data_allocator
{
	virtual void *allocate(long size) = 0;
	virtual void deallocate(void *block) = 0;
};
CHECK_SIZE(c_data_allocator, 0x4);
struct s_hash_table
{
	byte unknown_0[0x34];           // its name, its sizes, and the functions that hash and compare keys
	c_data_allocator *allocator;    // 0x34: where its memory came from
};
CHECK_SIZE(s_hash_table, 0x38);
extern s_hash_table *g_transparent_plane_table, *g_font_glyph_lookup_table, *g_firing_position_owners;

// Gives the memory of a table back, if there is one.
inline void free_table(s_hash_table *table)
{
	if (table)
		table->allocator->deallocate(table);
}

// Frees the table of the planes, if there is one.
// @retail 0x3796d0
void destroy_transparent_plane_table()
{
	free_table(g_transparent_plane_table);
}

// Registers the function that frees the table of the planes by which transparent parts of a level are sorted.
// @retail 0x376300
void construct_transparent_plane_table()
{
	atexit(destroy_transparent_plane_table);
}

// Frees the table of the characters, if there is one.
// @retail 0x379880
void destroy_font_glyph_lookup_table()
{
	free_table(g_font_glyph_lookup_table);
}

// Registers the function that frees the table of the characters that are loaded, by font and character code.
// @retail 0x377260
void construct_font_glyph_lookup_table()
{
	atexit(destroy_font_glyph_lookup_table);
}

// Frees the table of the owners, if there is one.
// @retail 0x3798c0
void destroy_firing_position_owners()
{
	free_table(g_firing_position_owners);
}

// Registers the function that frees the table of the actors that have claimed a firing position, by position.
// @retail 0x377ec0
void construct_firing_position_owners()
{
	atexit(destroy_firing_position_owners);
}

// ---- unknown objects. The constructors of these five left no code and their destructors are empty, so in each pair
// construct_.. only registers destroy_.., which does nothing. Neither refers to its object, so nothing tells which globals they were

// Does nothing.
// @retail 0x3796c0
void destroy_unknown_object_1()
{
}

// Registers destroy_unknown_object_1, which does nothing.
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

// Registers destroy_unknown_object_2, which does nothing.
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

// Registers destroy_unknown_object_3, which does nothing.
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

// Registers destroy_unknown_object_4, which does nothing.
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

// Registers destroy_unknown_object_5, which does nothing.
// @retail 0x377140
void construct_unknown_object_5()
{
	atexit(destroy_unknown_object_5);
}
