// Start-up and exit code of the game's file-scope objects and constants (src/initializers).
//
// For each global object that a constructor fills, and for each constant that is not finished at compile time, the compiler makes
#include "layout_checks.h"
// a function without parameters. The C library calls them all, in the order of the table g_cpp_initializers, before the title's main
// function runs. If the object has a destructor, the function also hands a second one to atexit, which runs at the exit.
// In the original nobody wrote these functions. Here each is written out, with a name:
//   construct_<object>, destroy_<object>    the two functions of an object
//   set_<constant>                          stores a number, or copies one
//   register_<record>                       puts a record into a list
//
// The objects are the game's. Their names, and those of their constructors and records, are the ones of halo2-decompiled; where it has
// none, the name is ours and says what this code shows. "Copy 3" of a constant: a header defines the constant for each source that
// includes it, so the executable has it many times. The copies are counted by their addresses. Hardly any of them is ever read.
#pragma once
#include "xl.h"

// `function` runs when the title ends; the last one that was registered runs first. The results are ignored, as in the original.
extern "C" int __cdecl atexit(void (__cdecl *function)());

#define k_pi 3.14159265f
#define DEGREES(x) ((x) * 0.0174532925f)     // in radians
#define k_none (-1)

// An object of which only the pointer to its table of virtual functions matters here: a destructor sets it to the table of its own class.
typedef const void *t_method;
struct s_virtual_object { const t_method *methods; };
CHECK_SIZE(s_virtual_object, 0x4);
