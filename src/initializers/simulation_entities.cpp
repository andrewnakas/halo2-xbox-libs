// The definitions of the simulation entities: one object for each kind of thing that a network game keeps equal on all consoles. An object
// is only a pointer to its virtual functions, so nothing is left to construct; at the exit the destructor sets the pointer once more.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

extern s_virtual_object g_simulation_entity_slayer_globals, g_simulation_entity_ctf_globals,
	g_simulation_entity_oddball_globals, g_simulation_entity_king_globals, g_simulation_entity_territories_globals,
	g_simulation_entity_juggernaut_globals, g_simulation_entity_game_engine_player, g_simulation_entity_statborg,
	g_simulation_entity_breakable_surface_group, g_simulation_entity_unit, g_simulation_entity_item,
	g_simulation_entity_generic, g_simulation_entity_vehicle, g_simulation_entity_projectile, g_simulation_entity_weapon,
	g_simulation_entity_turret, g_simulation_entity_device;

// the entities' virtual functions; items and weapons share theirs
extern const t_method g_simulation_entity_slayer_globals_methods[], g_simulation_entity_ctf_globals_methods[],
	g_simulation_entity_oddball_globals_methods[], g_simulation_entity_king_globals_methods[],
	g_simulation_entity_territories_globals_methods[], g_simulation_entity_juggernaut_globals_methods[],
	g_simulation_entity_game_engine_player_methods[], g_simulation_entity_statborg_methods[],
	g_simulation_entity_breakable_surface_group_methods[], g_simulation_entity_unit_methods[],
	g_simulation_entity_item_methods[], g_simulation_entity_generic_methods[], g_simulation_entity_vehicle_methods[],
	g_simulation_entity_projectile_methods[], g_simulation_entity_turret_methods[], g_simulation_entity_device_methods[];

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379750
void destroy_simulation_entity_slayer_globals()
{
	g_simulation_entity_slayer_globals.methods = g_simulation_entity_slayer_globals_methods;
}

// The entity of Slayer game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376ab0
void construct_simulation_entity_slayer_globals()
{
	atexit(destroy_simulation_entity_slayer_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379760
void destroy_simulation_entity_ctf_globals()
{
	g_simulation_entity_ctf_globals.methods = g_simulation_entity_ctf_globals_methods;
}

// The entity of CTF game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376ac0
void construct_simulation_entity_ctf_globals()
{
	atexit(destroy_simulation_entity_ctf_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379770
void destroy_simulation_entity_oddball_globals()
{
	g_simulation_entity_oddball_globals.methods = g_simulation_entity_oddball_globals_methods;
}

// The entity of Oddball game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376ad0
void construct_simulation_entity_oddball_globals()
{
	atexit(destroy_simulation_entity_oddball_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379780
void destroy_simulation_entity_king_globals()
{
	g_simulation_entity_king_globals.methods = g_simulation_entity_king_globals_methods;
}

// The entity of King game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376ae0
void construct_simulation_entity_king_globals()
{
	atexit(destroy_simulation_entity_king_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379790
void destroy_simulation_entity_territories_globals()
{
	g_simulation_entity_territories_globals.methods = g_simulation_entity_territories_globals_methods;
}

// The entity of Territories game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376af0
void construct_simulation_entity_territories_globals()
{
	atexit(destroy_simulation_entity_territories_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797a0
void destroy_simulation_entity_juggernaut_globals()
{
	g_simulation_entity_juggernaut_globals.methods = g_simulation_entity_juggernaut_globals_methods;
}

// The entity of Juggernaut game engine globals. It is finished at compile time; only its destructor is registered.
// @retail 0x376b00
void construct_simulation_entity_juggernaut_globals()
{
	atexit(destroy_simulation_entity_juggernaut_globals);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797b0
void destroy_simulation_entity_game_engine_player()
{
	g_simulation_entity_game_engine_player.methods = g_simulation_entity_game_engine_player_methods;
}

// The entity of a game engine player. It is finished at compile time; only its destructor is registered.
// @retail 0x376b10
void construct_simulation_entity_game_engine_player()
{
	atexit(destroy_simulation_entity_game_engine_player);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797c0
void destroy_simulation_entity_statborg()
{
	g_simulation_entity_statborg.methods = g_simulation_entity_statborg_methods;
}

// The entity of game engine statborg scores. It is finished at compile time; only its destructor is registered.
// @retail 0x376b20
void construct_simulation_entity_statborg()
{
	atexit(destroy_simulation_entity_statborg);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797d0
void destroy_simulation_entity_breakable_surface_group()
{
	g_simulation_entity_breakable_surface_group.methods = g_simulation_entity_breakable_surface_group_methods;
}

// The entity of a breakable surface group. It is finished at compile time; only its destructor is registered.
// @retail 0x376b30
void construct_simulation_entity_breakable_surface_group()
{
	atexit(destroy_simulation_entity_breakable_surface_group);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797e0
void destroy_simulation_entity_unit()
{
	g_simulation_entity_unit.methods = g_simulation_entity_unit_methods;
}

// The entity of a unit object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b40
void construct_simulation_entity_unit()
{
	atexit(destroy_simulation_entity_unit);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x3797f0
void destroy_simulation_entity_item()
{
	g_simulation_entity_item.methods = g_simulation_entity_item_methods;
}

// The entity of an item object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b50
void construct_simulation_entity_item()
{
	atexit(destroy_simulation_entity_item);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379800
void destroy_simulation_entity_generic()
{
	g_simulation_entity_generic.methods = g_simulation_entity_generic_methods;
}

// The entity of a generic object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b60
void construct_simulation_entity_generic()
{
	atexit(destroy_simulation_entity_generic);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379810
void destroy_simulation_entity_vehicle()
{
	g_simulation_entity_vehicle.methods = g_simulation_entity_vehicle_methods;
}

// The entity of a vehicle object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b70
void construct_simulation_entity_vehicle()
{
	atexit(destroy_simulation_entity_vehicle);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379820
void destroy_simulation_entity_projectile()
{
	g_simulation_entity_projectile.methods = g_simulation_entity_projectile_methods;
}

// The entity of a projectile object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b80
void construct_simulation_entity_projectile()
{
	atexit(destroy_simulation_entity_projectile);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379830
void destroy_simulation_entity_weapon()
{
	g_simulation_entity_weapon.methods = g_simulation_entity_item_methods;
}

// The entity of a weapon object. It is finished at compile time; only its destructor is registered.
// @retail 0x376b90
void construct_simulation_entity_weapon()
{
	atexit(destroy_simulation_entity_weapon);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379840
void destroy_simulation_entity_turret()
{
	g_simulation_entity_turret.methods = g_simulation_entity_turret_methods;
}

// The entity of a turret object. It is finished at compile time; only its destructor is registered.
// @retail 0x376ba0
void construct_simulation_entity_turret()
{
	atexit(destroy_simulation_entity_turret);
}

// Destroys it: that only sets the pointer to its methods again.
// @retail 0x379850
void destroy_simulation_entity_device()
{
	g_simulation_entity_device.methods = g_simulation_entity_device_methods;
}

// The entity of a device object. It is finished at compile time; only its destructor is registered.
// @retail 0x376bb0
void construct_simulation_entity_device()
{
	atexit(destroy_simulation_entity_device);
}
