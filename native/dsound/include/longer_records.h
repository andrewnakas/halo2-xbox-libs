// Stands for native/include/longer_records.h in the sound library. Its objects are longer with 64 bits, and so are the descriptions that a program gives it.
// Only the table of a game's effects must not be: it comes from a file.
#pragma once

#ifdef __cplusplus
struct s_effect_entry;
struct s_effects_layout;
template <class t_record> struct s_longer { enum { yes = 1 }; };
template <> struct s_longer<s_effect_entry> { enum { yes = 0 }; };
template <> struct s_longer<s_effects_layout> { enum { yes = 0 }; };
#define IS_LONGER(type) s_longer<type>::yes
#else
#define IS_LONGER(type) 1              // the one source in C only has such descriptions
#endif
