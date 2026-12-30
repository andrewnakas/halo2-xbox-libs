// Read in front of the sources that make lists with the help of the linker, or have variables of which each thread has its own. These say so with
// __declspec, and here each of its words gets its meaning; those without one are left out.
#pragma once

#undef __declspec
#define __declspec(what) declspec_##what
// The linker makes lists of these sections: lists.ld of the library. In front of their names stands `list.`, because MinGW has lists with some of the same names
#define declspec_allocate(section_name) __attribute__((section("list." section_name)))
#define declspec_align(size) __attribute__((aligned(size)))
#define declspec_thread __thread
#define declspec_dllimport
#define declspec_noreturn
#define declspec_noinline
#define declspec_novtable
