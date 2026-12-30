// The functions of Linux itself, for the few files of the consoles that need them: signals, files and pages of memory. Its headers need the
// `long` of the compiler, for which port.h has another meaning with 64 bits.
#pragma once
#pragma push_macro("long")
#undef long
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/personality.h>
#include <ucontext.h>
#include <unistd.h>
#pragma pop_macro("long")

// How a console puts the registers and the memory of its chips at their addresses: never over anything else. Only the address sanitizer has something there with
// 64 bits: a gap in its own memory, which it does not use and leaves to others if it is asked with the first option. The second one has it leave local variables
// on the stack of the thread, where the test knows them.
#ifdef __clang__
#define HAS_ADDRESS_SANITIZER __has_feature(address_sanitizer)
#elif defined(__SANITIZE_ADDRESS__)
#define HAS_ADDRESS_SANITIZER 1
#else
#define HAS_ADDRESS_SANITIZER 0
#endif
#if __SIZEOF_POINTER__ == 8 && HAS_ADDRESS_SANITIZER
#define k_place_of_a_chip MAP_FIXED
#define k_sanitizer_options "protect_shadow_gap=0:detect_stack_use_after_return=0"
#else
#define k_place_of_a_chip MAP_FIXED_NOREPLACE
#endif
