// Start-up and exit code of the game's global objects and constants (src/initializers).
//
// The compiler makes a function without parameters for each global object that a constructor fills, and for each constant that is not
// finished at compile time. The base library calls them in the order of the table g_cpp_initializers (_cinit in
// src/xapilib/startup.cpp), before the main function of the title, that is, of the game, runs. If the object has a destructor, the
// function also hands a second function to atexit, which would call the destructor at the end of the title. It never gets that far: the
// only call of exit_program (src/libcmt/program_end.cpp) leaves the functions of atexit out, and if the main function comes back, the
// base library asks for a restart into the dashboard without them.
// Nine entries of the table belong to the sound, graphics, USB and heap libraries and are in their folders; all others are here.
// In the original the compiler has made these functions. Here each is written out, with a name, but for the two of
// g_havok_callbacks_type (havok_classes.cpp), which the compiler makes here as well:
//   construct_<object>, destroy_<object>    the two functions of an object. Often the constructor leaves no code, because the compiler
//                                           has filled in the object: then the first function only registers the second one
//   set_<constant>                          stores a number, or copies one
//   register_<record>                       puts a record into a list
//
// Begin with game_constants.cpp for the constants and with game_objects.cpp for the objects.
//
// The objects belong to the game and to the libraries in it. Their names, and those of their constructors and records, are the ones of
// halo2-decompiled, the sister project that has the code of the game itself. Where it has no name, or one that misleads, the name is ours
// and says what the code shows.
//
// "Copy 3" of a constant: the third of several copies in the executable. A definition in a header can give each source its own
// copy. The copies are counted by their addresses. Hardly any of them is ever read.
#pragma once
#include "xl.h"
#include "layout_checks.h"

// Registers `function` to be called by exit; the one that was registered last is called first. Returns 0, or -1 if there is no memory for
// the entry. The functions here ignore that, as in the original.
extern "C" int __cdecl atexit(void (__cdecl *function)());

#define k_pi 3.14159265f
#define DEGREES(x) ((x) * 0.0174532925f)     // an angle of x degrees, in radians
#define k_none (-1)                          // no index, no tag, no input
#define COUNT(array) (sizeof(array) / sizeof(array[0]))

// An object of which only the pointer to its table of virtual functions matters here: a destructor sets it to the table of its own class.
typedef const void *t_method;
struct s_virtual_object { const t_method *methods; };
CHECK_SIZE(s_virtual_object, 0x4);
