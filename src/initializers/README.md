# initializers: what runs before the game

A C++ program may have global objects with constructors, and constants that must be calculated when the program starts. For each of them the
compiler makes a small function without parameters, and this folder has these functions of the game and of the physics library in it,
*Havok*. The game never calls them: `_cinit` in the [base library](../xapilib/README.md) calls them all, one after the other, before the
game's main function. Nine more belong to the sound, graphics and USB libraries and to the [heap for the network code](../other/README.md),
and are in their folders.

## Start here

1. `set_near_detail_distance` ([game_constants.cpp](game_constants.cpp)) is the simplest kind: it stores one number. A few functions
   further, `set_placement_fade_scale_table` calculates with such numbers.
2. `construct_font_glyph_lookup_table` ([game_objects.cpp](game_objects.cpp)) and the function above it are a pair: one for the start of the
   program, one for its end.
3. `construct_havok_world_type` ([havok_classes.cpp](havok_classes.cpp)) fills a whole object. It uses all that the description of a class
   can have.

The head of [initializers_lib.h](../../include/initializers_lib.h) says how the functions are named.

## How it works

**A global object, from the start of the program to its end.** The object is `g_havok_world_type`, which describes the class of physics
worlds: its name, its parent class and its settings.

1. `mainXapiStartup` ([startup.cpp](../xapilib/startup.cpp)), the first thread, calls `_cinit`. After the start-up functions of the C
   library this goes through the table `g_cpp_initializers` and calls each function in it.
2. One of them is `construct_havok_world_type` ([havok_classes.cpp](havok_classes.cpp)). It calls the constructor for memory that is there
   already, as the object is a global. The constructor puts its arguments into the fields.
3. Then it hands `destroy_havok_world_type` to `atexit` ([program_end.cpp](../libcmt/program_end.cpp)), a function of the [C
   library](../libcmt/README.md). That adds it to the *exit list*, the functions to be called when the program ends.
4. After the last entry of the table `mainXapiStartup` calls the game's main function.
5. `exit_program` ([program_end.cpp](../libcmt/program_end.cpp)) would go through the exit list, the last entry first. So what was
   registered last would be destroyed first.
6. `destroy_havok_world_type` would call the destructor. It takes the object out of a registry of names, if it is there.

Steps 5 and 6 do not happen, see below.

**A constant.** Things that a level repeats in many places are drawn up to a certain distance and fade out before it.
`set_far_detail_distance` ([game_constants.cpp](game_constants.cpp)) stores the distance and `set_far_detail_fade_start` where the fading
begins. Later `set_placement_fade_scale_table` divides one by the difference of the two.

**Why there are so many.** If a header of the game defines such a constant, each source that includes it gets a copy of its own, and with it a function. The
header with the angles of a camera is included 40 times: 120 functions for three numbers, of which the game reads six
([field_of_view.cpp](field_of_view.cpp)). An object with a destructor has two functions, and the second one never runs.

**The order counts.** `set_placement_fade_scale_table` reads the two numbers from memory, so its place in the table must be behind theirs.
The description of a class, though, needs only the address of its parent. That is known before the program runs, so there the order does not
matter. The order is that of the table, not that of the files here: who builds the program anew must keep it.
[globals.csv](../../config/globals.csv) says where the table lies.

**A record for a list.** `register_service` ([havok_objects.cpp](havok_objects.cpp)) constructs nothing. It puts a record in front of a
list, with a function that will make a part of the physics library. The game goes through the list later, when it starts that library.

## The files

| File | What it does |
| --- | --- |
| **Constants** | |
| [game_constants.cpp](game_constants.cpp) | Numbers that one source of the game defines: distances, speeds, angles, cosines. |
| [game_tables.cpp](game_tables.cpp) | Tables and records. Which engine runs which kind of multiplayer game? |
| [behavior_masks.cpp](behavior_masks.cpp) | In which states a character that the game controls may take which behavior. |
| [header_constants.cpp](header_constants.cpp) | Numbers that the program has many times, because a header or several sources define them. |
| [field_of_view.cpp](field_of_view.cpp) | The same for the angle that a camera sees. |
| **Objects of the game** | |
| [game_objects.cpp](game_objects.cpp) | The slots of the players, the rows of the screen after a game. Three hash tables, which the game itself makes later. |
| [simulation_entities.cpp](simulation_entities.cpp) | The kinds of things that a network game keeps equal on all consoles. Only registers their destructors. |
| [online_requests.cpp](online_requests.cpp) | The files that the game asks its online service for. Marks each request as ready for use. |
| [register_objects.cpp](register_objects.cpp) | Six objects whose constructors get the object in a register, among them those of the network and the menus. |
| **Objects of libraries** | |
| [havok_classes.cpp](havok_classes.cpp) | Describes 46 classes of the physics library: name, parent, names of the settings. |
| [havok_objects.cpp](havok_objects.cpp) | The parts that the physics library makes at its start, its allocator, and objects that all bodies share. |
| [library_objects.cpp](library_objects.cpp) | One object of the [heap for the network code](../other/README.md), a source of memory that nothing uses. |

## Good to know

- No `destroy_` function ever runs, as far as the calls show. The only call of `exit_program` is in `exit_program_at_once`, for fatal
  errors, and it leaves the exit list out. If the game's main function returns, the console restarts into its menu, also without the list.
- Many `construct_` functions construct nothing: only the call of `atexit` is left. The compiler has filled in the object, or the game does
  it later.
- What a setting of a physics class is at first does not stand here. The description of most classes has a table of callbacks, and one of
  them fills in the usual values. These functions are in halo2-decompiled, but for two in
  [havok_default_filter.cpp](../other/havok_default_filter.cpp).
- Of the constants in [header_constants.cpp](header_constants.cpp) and [field_of_view.cpp](field_of_view.cpp) hardly any copy is ever read.
  A copy that the game reads has a name that says what for.
- Angles stand in degrees in the source, and the compiler turns them into radians (`DEGREES`). A few cosines are calculated when the program
  starts.
- The first eight functions of [register_objects.cpp](register_objects.cpp) are made up. They stand in for functions of the game that are in
  halo2-decompiled, so that the compiler passes the object in the same register. The checker calls them "near", as it should.
- There is no assembly in this folder, so `in_c/` has nothing for it.
