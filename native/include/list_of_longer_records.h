// How a library says which of its records may be longer with 64 bits than on the console: its longer_records.h reads this, and then has a line LONGER(s_name) for
// each. layout_checks.h asks with IS_LONGER, and stops the compiler at any other record that grows.
#pragma once

template <class t_record> struct s_longer { enum { yes = 0 }; };
#define LONGER(record) struct record; template <> struct s_longer<record> { enum { yes = 1 }; }
#define IS_LONGER(type) s_longer<type>::yes
