// The files on the made-up hard disk, for the programs that put some there or look at them.
#pragma once
#include "xonline_lib.h"
#include "basics.h"

void disk_put_file(const char *path, const void *data, dword size);
void disk_make_folder(const char *path);
void disk_note_files();                                // two notes per file, its path and size, then its digest
