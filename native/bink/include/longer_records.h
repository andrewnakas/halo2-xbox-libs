// Stands for native/include/longer_records.h in the film player. With 64 bits each of its records may be longer, but for the head of a film: that comes from a
// file. The list is written in C, as this library is.
#pragma once
#define IS_LONGER(type) (__builtin_strcmp(#type, "s_file_header") != 0)
