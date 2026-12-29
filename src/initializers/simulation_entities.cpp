// Registers and runs the destructors of the 17 definitions of simulation entities. An entity is a thing that a network game keeps equal on
// all consoles; the definition of its kind has the functions that send and receive it. Such a definition is only a pointer to its virtual
// functions, which the compiler has set, so nothing is left to construct. When the title ends, the destructor sets the pointer once more.
// Begin with the first pair of functions, for Slayer. The others are the same; items and weapons share their virtual functions.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

extern s_virtual_object g_simulation_entity_slayer_globals, g_simulation_entity_ctf_globals,
	g_simulation_entity_oddball_globals, g_simulation_entity_king_globals, g_simulation_entity_territories_globals,
	g_simulation_entity_juggernaut_globals, g_simulation_entity_game_engine_player, g_simulation_entity_statborg,
	g_simulation_entity_breakable_surface_group, g_simulation_entity_unit, g_simulation_entity_item,
	g_simulation_entity_generic, g_simulation_entity_vehicle, g_simulation_entity_projectile, g_simulation_entity_weapon,
	g_simulation_entity_turret, g_simulation_entity_device;

// the virtual functions of the definitions
extern const t_method g_simulation_entity_slayer_globals_methods[], g_simulation_entity_ctf_globals_methods[],
	g_simulation_entity_oddball_globals_methods[], g_simulation_entity_king_globals_methods[],
	g_simulation_entity_territories_globals_methods[], g_simulation_entity_juggernaut_globals_methods[],
	g_simulation_entity_game_engine_player_methods[], g_simulation_entity_statborg_methods[],
	g_simulation_entity_breakable_surface_group_methods[], g_simulation_entity_unit_methods[],
	g_simulation_entity_item_methods[], g_simulation_entity_generic_methods[], g_simulation_entity_vehicle_methods[],
	g_simulation_entity_projectile_methods[], g_simulation_entity_turret_methods[], g_simulation_entity_device_methods[];

// Destroys the definition for the state of a Slayer game: sets its pointer once more.
// @retail 0x379750
void destroy_simulation_entity_slayer_globals()
{
	g_simulation_entity_slayer_globals.methods = g_simulation_entity_slayer_globals_methods;
}

// Registers the destructor of the definition for the state of a Slayer game.
// @retail 0x376ab0
void construct_simulation_entity_slayer_globals()
{
	atexit(destroy_simulation_entity_slayer_globals);
}

// Destroys the definition for the state of a game of Capture the Flag or Assault: sets its pointer once more.
// @retail 0x379760
void destroy_simulation_entity_ctf_globals()
{
	g_simulation_entity_ctf_globals.methods = g_simulation_entity_ctf_globals_methods;
}

// Registers the destructor of the definition for the state of a game of Capture the Flag or Assault.
// @retail 0x376ac0
void construct_simulation_entity_ctf_globals()
{
	atexit(destroy_simulation_entity_ctf_globals);
}

// Destroys the definition for the state of an Oddball game: sets its pointer once more.
// @retail 0x379770
void destroy_simulation_entity_oddball_globals()
{
	g_simulation_entity_oddball_globals.methods = g_simulation_entity_oddball_globals_methods;
}

// Registers the destructor of the definition for the state of an Oddball game.
// @retail 0x376ad0
void construct_simulation_entity_oddball_globals()
{
	atexit(destroy_simulation_entity_oddball_globals);
}

// Destroys the definition for the state of a King of the Hill game: sets its pointer once more.
// @retail 0x379780
void destroy_simulation_entity_king_globals()
{
	g_simulation_entity_king_globals.methods = g_simulation_entity_king_globals_methods;
}

// Registers the destructor of the definition for the state of a King of the Hill game.
// @retail 0x376ae0
void construct_simulation_entity_king_globals()
{
	atexit(destroy_simulation_entity_king_globals);
}

// Destroys the definition for the state of a Territories game: sets its pointer once more.
// @retail 0x379790
void destroy_simulation_entity_territories_globals()
{
	g_simulation_entity_territories_globals.methods = g_simulation_entity_territories_globals_methods;
}

// Registers the destructor of the definition for the state of a Territories game.
// @retail 0x376af0
void construct_simulation_entity_territories_globals()
{
	atexit(destroy_simulation_entity_territories_globals);
}

// Destroys the definition for the state of a Juggernaut game: sets its pointer once more.
// @retail 0x3797a0
void destroy_simulation_entity_juggernaut_globals()
{
	g_simulation_entity_juggernaut_globals.methods = g_simulation_entity_juggernaut_globals_methods;
}

// Registers the destructor of the definition for the state of a Juggernaut game.
// @retail 0x376b00
void construct_simulation_entity_juggernaut_globals()
{
	atexit(destroy_simulation_entity_juggernaut_globals);
}

// Destroys the definition for a player in a multiplayer game: sets its pointer once more.
// @retail 0x3797b0
void destroy_simulation_entity_game_engine_player()
{
	g_simulation_entity_game_engine_player.methods = g_simulation_entity_game_engine_player_methods;
}

// Registers the destructor of the definition for a player in a multiplayer game.
// @retail 0x376b10
void construct_simulation_entity_game_engine_player()
{
	atexit(destroy_simulation_entity_game_engine_player);
}

// Destroys the definition for the table with the scores and statistics of the players and teams, called the statborg: sets its pointer once
// more.
// @retail 0x3797c0
void destroy_simulation_entity_statborg()
{
	g_simulation_entity_statborg.methods = g_simulation_entity_statborg_methods;
}

// Registers the destructor of the definition for the table with the scores and statistics of the players and teams, called the statborg.
// @retail 0x376b20
void construct_simulation_entity_statborg()
{
	atexit(destroy_simulation_entity_statborg);
}

// Destroys the definition for a group of surfaces that can break: sets its pointer once more.
// @retail 0x3797d0
void destroy_simulation_entity_breakable_surface_group()
{
	g_simulation_entity_breakable_surface_group.methods = g_simulation_entity_breakable_surface_group_methods;
}

// Registers the destructor of the definition for a group of surfaces that can break.
// @retail 0x376b30
void construct_simulation_entity_breakable_surface_group()
{
	atexit(destroy_simulation_entity_breakable_surface_group);
}

// Destroys the definition for a unit, which here is a character: sets its pointer once more.
// @retail 0x3797e0
void destroy_simulation_entity_unit()
{
	g_simulation_entity_unit.methods = g_simulation_entity_unit_methods;
}

// Registers the destructor of the definition for a unit, which here is a character.
// @retail 0x376b40
void construct_simulation_entity_unit()
{
	atexit(destroy_simulation_entity_unit);
}

// Destroys the definition for an item that is not a weapon: sets its pointer once more.
// @retail 0x3797f0
void destroy_simulation_entity_item()
{
	g_simulation_entity_item.methods = g_simulation_entity_item_methods;
}

// Registers the destructor of the definition for an item that is not a weapon.
// @retail 0x376b50
void construct_simulation_entity_item()
{
	atexit(destroy_simulation_entity_item);
}

// Destroys the definition for other objects: crates and movable scenery: sets its pointer once more.
// @retail 0x379800
void destroy_simulation_entity_generic()
{
	g_simulation_entity_generic.methods = g_simulation_entity_generic_methods;
}

// Registers the destructor of the definition for other objects: crates and movable scenery.
// @retail 0x376b60
void construct_simulation_entity_generic()
{
	atexit(destroy_simulation_entity_generic);
}

// Destroys the definition for a vehicle: sets its pointer once more.
// @retail 0x379810
void destroy_simulation_entity_vehicle()
{
	g_simulation_entity_vehicle.methods = g_simulation_entity_vehicle_methods;
}

// Registers the destructor of the definition for a vehicle.
// @retail 0x376b70
void construct_simulation_entity_vehicle()
{
	atexit(destroy_simulation_entity_vehicle);
}

// Destroys the definition for a projectile: sets its pointer once more.
// @retail 0x379820
void destroy_simulation_entity_projectile()
{
	g_simulation_entity_projectile.methods = g_simulation_entity_projectile_methods;
}

// Registers the destructor of the definition for a projectile.
// @retail 0x376b80
void construct_simulation_entity_projectile()
{
	atexit(destroy_simulation_entity_projectile);
}

// Destroys the definition for a weapon: sets its pointer once more.
// @retail 0x379830
void destroy_simulation_entity_weapon()
{
	g_simulation_entity_weapon.methods = g_simulation_entity_item_methods;
}

// Registers the destructor of the definition for a weapon.
// @retail 0x376b90
void construct_simulation_entity_weapon()
{
	atexit(destroy_simulation_entity_weapon);
}

// Destroys the definition for a turret: sets its pointer once more.
// @retail 0x379840
void destroy_simulation_entity_turret()
{
	g_simulation_entity_turret.methods = g_simulation_entity_turret_methods;
}

// Registers the destructor of the definition for a turret.
// @retail 0x376ba0
void construct_simulation_entity_turret()
{
	atexit(destroy_simulation_entity_turret);
}

// Destroys the definition for a device (a machine, a switch or a light): sets its pointer once more.
// @retail 0x379850
void destroy_simulation_entity_device()
{
	g_simulation_entity_device.methods = g_simulation_entity_device_methods;
}

// Registers the destructor of the definition for a device (a machine, a switch or a light).
// @retail 0x376bb0
void construct_simulation_entity_device()
{
	atexit(destroy_simulation_entity_device);
}
