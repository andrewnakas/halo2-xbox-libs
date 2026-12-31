// The functions that the test calls and that are no methods of the heap: of the physics library's default filter, of the one object that the game's start
// constructs, and one that stops.
#include "console.h"
struct c_default_filter;
struct c_havok_type_descriptor;
c_default_filter *havok_create_default_filter();
c_havok_type_descriptor *havok_get_default_filter_type();
void havok_construct_default_filter_settings(void *storage);
void construct_heap_area_source();
void destroy_heap_area_source();
void stop_in_debugger();
void signature_file_give_up();
static const s_function k_functions[] = { FUNCTION(havok_create_default_filter), FUNCTION(havok_get_default_filter_type),
	FUNCTION(havok_construct_default_filter_settings), FUNCTION(construct_heap_area_source), FUNCTION(destroy_heap_area_source), FUNCTION(stop_in_debugger),
	FUNCTION(signature_file_give_up) };
KNOWN_FUNCTIONS(k_functions)

// ---- what these call of the game

void breakpoint() { ask("breakpoint"); }
void havok_no_callback() {}
extern "C" int title_atexit(void (*function)()) { return ask("atexit", function); }
extern "C" void signature_file_reset() { ask("signature_file_reset"); }

struct c_filter_settings { c_filter_settings(); };
c_filter_settings::c_filter_settings() { ask("filter_settings_construct", this); }

// One of the questions that a collision filter answers: native/other/instead/havok_default_filter.cpp.
void filter_is_asked(const char *question) { ask(question); }
