// Stands for native/include/longer_records.h in the library for signature files: its records that are longer with 64 bits, because they keep whole addresses,
// after those of the base library, which it uses. At any other record that grows layout_checks.h stops the compiler: it is one of the file.
#pragma once
#include "longer_base_records.h"

LONGER(s_table);
LONGER(s_file);
