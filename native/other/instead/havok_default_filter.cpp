//== line: // @symbol ??_7c_default_filter@@6Bc_ray_filter@@@ 0x4138c8
// The answers to the four questions are functions of the game, two of them the same one. Here each only says that it was asked.
void filter_is_asked(const char *question);          // native/other/console/single_functions.cpp
c_referenced::~c_referenced() {}
void c_default_filter::accept_body_pair(bool *, const void *, const void *) { filter_is_asked("accepts_two"); }
void c_default_filter::accept_child(bool *, const void *, const void *, const void *, const void *, long) { filter_is_asked("accepts_child"); }
void c_default_filter::accept_ray_child(bool *, const void *, const void *, long) { filter_is_asked("accepts_ray_child"); }
void c_default_filter::accept_ray(bool *, const void *, const void *) { filter_is_asked("accepts_two"); }
