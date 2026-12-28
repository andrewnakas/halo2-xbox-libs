// Security part of the online library: the state of the network cable, and the writer of content signature files (magic "XCSF"). Such a file
// says what the other files of a folder have to look like. A caller begins with XcsCreateSignatureFile, sets title and flags with
// XcsSetSignatureFileInformationEx, enters each file, or each part of one, with XcsRegisterSignatureWithData, and ends with
// XcsWriteSignatureFile, which writes everything (storage_upload.cpp does so). There is one signature file at a time, in the globals below.
//
// In memory: a table of signatures with a number, another one of those that have none yet, and a table of the files with their parts.
// On the disk: the head, then, if it is signed, its signature, then two sections: the information of the title, and s_body with the
// signatures and the tree of the files, sorted by name. Each section has its hash in the head.
//
// All functions return 1 if they succeed and 0 if they fail, if nothing else is said. The last error is only set for some of the failures.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	unsigned int __cdecl strlen(const char *);
	int __cdecl sprintf(char *, const char *, ...);
	void __cdecl qsort(void *, unsigned int, unsigned int, int (__cdecl *)(const void *, const void *));
	void __stdcall SetLastError(dword);
	int __stdcall CloseHandle(void *);
	void *__stdcall CreateFileA(const char *, dword access, dword share, void *, dword disposition, dword flags, void *);
	dword __stdcall GetFileSize(void *, dword *);
	dword __stdcall SetFilePointer(void *, long, long *, dword);
	int __stdcall SetEndOfFile(void *);
	int __stdcall ReadFile(void *, void *, dword size, dword *read, void *);
	int __stdcall WriteFile(void *, const void *, dword size, dword *written, void *);
	void *__stdcall LocalAlloc(dword flags, dword size);
	void *__stdcall LocalFree(void *);
	void *__stdcall XCalculateSignatureBegin(dword flags);
	dword __stdcall XCalculateSignatureUpdate(void *, const void *, dword);
	dword __stdcall XCalculateSignatureEnd(void *, void *);
}

struct s_table                    // a growing array of pointers
{
	void **entries;
	dword count;                  // 0x4
	dword capacity;               // 0x8
};
CHECK_SIZE(s_table, 0xc);

struct s_signature                // the hash follows
{
	long index;                   // below 0: without a number yet, -1 - its place in the second table
	dword references;             // 0x4: how many of the two tables have it
	dword size;                   // 0x8
	dword flags;                  // 0xc: k_signature_..
	byte hash[1];                 // 0x10
};
CHECK_SIZE(s_signature, 0x14);

struct s_part                     // 0xc bytes: a signed piece of a file
{
	dword offset;
	dword size;                   // 0x4
	long index;                   // 0x8: of its signature
};
CHECK_SIZE(s_part, 0xc);

struct s_file                     // 0x20 bytes, the name follows
{
	const char *name;
	dword name_length;            // 0x4
	dword size;                   // 0x8
	dword offset;                 // 0xc: of its entry from the start of the tree
	dword entry_size;             // 0x10
	s_table parts;                // 0x14
};
CHECK_SIZE(s_file, 0x20);

// a piece of the file. The first one has in `offset` the address of its memory until the file is written
struct s_section { dword offset; dword size; byte hash[20]; };
CHECK_SIZE(s_section, 0x1c);

struct s_file_head                // 0x88 bytes: the head of a signature file
{
	byte unknown_00[0x14];
	dword magic;                  // 0x14
	dword size;                   // 0x18: of this head
	dword version;                // 0x1c
	dword flags;                  // 0x20: k_head_is_signed
	dword information[4];         // 0x24: from the caller; the first is the number of the title
	s_section sections[3];        // 0x34: information of the title, the signatures, the signature of the head
};
CHECK_SIZE(s_file_head, 0x88);

struct s_head_signature           // 0x70 bytes
{
	word size;
	word version;                 // 0x2
	dword unknown_4;
	dword unknown_8;
	byte signature[0x64];         // 0xc
};
CHECK_SIZE(s_head_signature, 0x70);

struct s_tree_entry               // a file in the tree; behind the parts the numbers of their signatures (words), then the name
{
	word left, right;             // offsets of the subtrees from the start of the tree, 0 = none
	word part_count;              // 0x4
	word name_length;             // 0x6
	dword size;                   // 0x8
	struct { dword offset, size; } parts[1]; // 0xc
};
CHECK_SIZE(s_tree_entry, 0x14);

struct s_body                     // the second section
{
	dword plain_count;            // hashes made here: 20 bytes each, without a row
	dword row_count;              // 0x4: signatures of the caller
	dword tree;                   // 0x8: offset of the tree from here; a multiple of 4
	byte data[1];                 // 0xc: the hashes, the rows, the signatures of the caller
};
CHECK_SIZE(s_body, 0x10);

struct s_row { dword size, offset; };   // of a signature of the caller; the offset counts from the first row
CHECK_SIZE(s_row, 0x8);

extern "C"
{
	void __stdcall signature_file_clean_table(s_table *table, int (__stdcall *clean)(void *));
	int __stdcall signature_file_clean_file(void *file);
	int __stdcall signature_file_clean_signature(void *signature);
	void __stdcall signature_file_reset();
	int __stdcall signature_file_grow_table(s_table *table, dword count);
	s_signature *__stdcall signature_file_add_signature(long index, dword flags, dword size);
	void __stdcall signature_file_remove_signature(s_signature *signature);
	int __cdecl signature_file_compare_files(const void *, const void *);
	s_file *__stdcall signature_file_find_or_add_file(const char *name, dword size);
	int __stdcall signature_file_give_numbers();
	byte *__stdcall signature_file_write_entry(dword index, dword offset, s_tree_entry *entry);
	word __stdcall signature_file_link_tree(byte *tree, dword first, dword end);
	void __stdcall signature_file_hash_section(s_section *section, const void *data);
	int __stdcall signature_file_write_section(s_section *section, const void *data);
}

void __stdcall XcSHAFinal_2d6f84(void *context, void *digest);                       // XcSHAFinal
void __stdcall XcSHAUpdate_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate
void __stdcall XcSHAInit_2d6f90(void *context);                                     // XcSHAInit

extern const byte g_signature_file_upper_case[];       // letters folded to upper case
extern void *g_network_stack;                          // the network stack
extern dword g_signature_file_first_hash;              // the lowest number with a hash made here
extern void *g_signature_file_handle;                  // the file
extern dword g_signature_file_next_number;             // the next number for the others
extern s_file_head g_signature_file_head;
extern s_table g_signature_file_files;                 // files
extern s_table g_signature_file_unnumbered;            // signatures without a number
extern s_head_signature g_signature_file_head_signature;
extern dword g_5636b0;
extern char g_signature_file_folder[0x104];            // the folder of the files
extern dword g_5637c4;
extern dword g_signature_file_given_count;             // signatures given by the caller
extern s_table g_signature_file_signatures;            // signatures by number

#define k_signature_of_part 1              // of a part of a file; else the caller only gives a number and the signature
#define k_signature_made_here 2            // the SHA-1 of the part
#define k_hash_size 20
#define k_hash_context_size 0x74           // bytes in which the kernel keeps a hash that is being made
#define k_table_step 32                    // entries by which a table grows
#define k_part_size 10                     // bytes of a part in the tree: offset, size and the number of its signature
#define k_head_is_signed 0x80000000        // a signature follows the head
#define k_sign_with_logon_key 8            // the kind of signature, see online_signature_install
#define k_no_index 0xffffffff
#define k_no_file (void *)-1
#define ERROR_INVALID_PARAMETER 0x57
#define k_error_other 0xffffffff
#define GENERIC_READ 0x80000000
#define k_generic_read_write 0xc0000000
#define k_share_read 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define k_memory_zeroed 0x40               // LMEM_ZEROINIT

struct s_processor { byte unknown_00[0x24c]; dword in_dpc; };
CHECK_SIZE(s_processor, 0x250);
__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

// The state of the network cable: speed and duplex, 0 without a link. Starts the hardware if the network is not started yet.
// @retail 0x36c47d
extern "C" dword __stdcall XNetGetEthernetLinkStatus()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (g_network_stack == 0 && current_processor()->in_dpc == 0)
		PhyInitialize(FALSE, 0);
	dword state = PhyGetLinkState(FALSE);
	KfLowerIrql(irql);
	return state & XNET_ETHERNET_LINK_ACTIVE ? state : 0;
}

// Empties a table; its own memory stays. `clean`, or 0, says for each entry whether its memory is freed.
// @retail 0x36c4c5
void __stdcall signature_file_clean_table(s_table *table, int (__stdcall *clean)(void *))
{
	for (dword i = 0; i < table->count; i++)
	{
		if (table->entries[i] != 0)
		{
			if (clean == 0 || clean(table->entries[i]))
				LocalFree(table->entries[i]);
			table->entries[i] = 0;
		}
	}
	table->count = 0;
}

// Frees the parts of a file, for signature_file_clean_table; always true.
// @retail 0x36c50a
int __stdcall signature_file_clean_file(void *item)
{
	s_file *file = (s_file *)item;
	signature_file_clean_table(&file->parts, 0);
	LocalFree(file->parts.entries);
	return 1;
}

// For signature_file_clean_table: one table less has the signature; true if it was the last one.
// @retail 0x36c528
int __stdcall signature_file_clean_signature(void *item)
{
	return --((s_signature *)item)->references == 0;
}

// Gives up everything that was entered. A signature file that is still open is emptied and closed. The information of the title is not
// freed, as in the original.
// @retail 0x36c538
void __stdcall signature_file_reset()
{
	if (g_signature_file_handle != k_no_file)
	{
		SetFilePointer(g_signature_file_handle, 0, 0, 0);
		SetEndOfFile(g_signature_file_handle);
		CloseHandle(g_signature_file_handle);
		g_signature_file_handle = k_no_file;
	}
	signature_file_clean_table(&g_signature_file_files, signature_file_clean_file);
	signature_file_clean_table(&g_signature_file_signatures, signature_file_clean_signature);
	signature_file_clean_table(&g_signature_file_unnumbered, signature_file_clean_signature);
	g_signature_file_first_hash = k_no_index;
	g_signature_file_next_number = 0;
	g_signature_file_given_count = 0;
	g_5637c4 = 0;
	memset(&g_signature_file_head, 0, sizeof(g_signature_file_head));
	memset(&g_signature_file_head_signature, 0, sizeof(g_signature_file_head_signature));
	g_5636b0 = 0;
}

// Sets the length of a table and makes it larger if needed. Without memory the table stays as it was.
// @retail 0x36c5d0
int __stdcall signature_file_grow_table(s_table *table, dword count)
{
	dword capacity = table->capacity;
	if (count > capacity)
	{
		void **old = table->entries;
		table->capacity = (count + k_table_step - 1) & ~(k_table_step - 1);
		table->entries = (void **)LocalAlloc(0, table->capacity * sizeof(void *));
		if (table->entries == 0)
		{
			table->entries = old;
			table->capacity = capacity;
			return 0;
		}
		if (old != 0)
		{
			memcpy(table->entries, old, capacity * sizeof(void *));
			LocalFree(old);
		}
		memset(table->entries + capacity, 0, (table->capacity - capacity) * sizeof(void *));
	}
	table->count = count;
	return 1;
}

// Makes a signature with a number from the caller, or without one yet (index -1), and room for `size` bytes. The caller's signatures have
// the low numbers, hashes made here the high ones. Returns 0 if the number does not keep to this, if it is taken, or without memory.
// @retail 0x36c651
s_signature *__stdcall signature_file_add_signature(long index, dword flags, dword size)
{
	s_table *table;
	dword place;
	if (index == -1)
	{
		table = &g_signature_file_unnumbered;
		place = g_signature_file_unnumbered.count;
		index = -1 - place;
		if (!(flags & k_signature_made_here) && g_signature_file_given_count >= g_signature_file_first_hash)
		{
			SetLastError(k_error_other);
			return 0;
		}
	}
	else
	{
		table = &g_signature_file_signatures;     // retail gives `place` no value here
		if (flags & k_signature_made_here)
		{
			if ((dword)index < g_signature_file_next_number)
			{
				SetLastError(k_error_other);
				return 0;
			}
			g_signature_file_first_hash = index;
		}
		else
		{
			if ((dword)index >= g_signature_file_first_hash)
			{
				SetLastError(k_error_other);
				return 0;
			}
			g_signature_file_next_number = index + 1;
		}
	}
	if (!signature_file_grow_table(table, place + 1))
		return 0;
	s_signature **entry = (s_signature **)&table->entries[place];
	if (*entry != 0)
	{
		SetLastError(k_error_other);
		return 0;
	}
	*entry = (s_signature *)LocalAlloc(0, size + 0x10);                  // up to the hash
	if (*entry == 0)
		return 0;
	(*entry)->references = 1;
	(*entry)->index = index;
	(*entry)->size = size;
	(*entry)->flags = flags;
	if (!(flags & k_signature_made_here))
	{
		g_signature_file_given_count++;
		if (g_signature_file_given_count > g_signature_file_next_number)
			g_signature_file_next_number = g_signature_file_given_count;
	}
	return *entry;
}

// Takes a signature out again and shortens its table to the last entry that is in use, but, as in the original, never below one.
// @retail 0x36c733
void __stdcall signature_file_remove_signature(s_signature *signature)
{
	s_table *table;
	dword place;
	if (signature->index < 0)
	{
		place = -1 - signature->index;
		table = &g_signature_file_unnumbered;
	}
	else
	{
		place = signature->index;
		table = &g_signature_file_signatures;
	}
	if (!(signature->flags & k_signature_made_here))
		g_signature_file_given_count--;
	LocalFree(table->entries[place]);
	table->entries[place] = 0;
	while (place > 0 && table->entries[place] == 0)
		place--;
	table->count = place + 1;
}

// Order of the files by name, for qsort; upper and lower case are the same. As in the original it compares up to the length of the longer
// name, so it may read what stands behind the shorter one.
// @retail 0x36c793
int __cdecl signature_file_compare_files(const void *a, const void *b)
{
	const s_file *left = *(const s_file *const *)a;
	const s_file *right = *(const s_file *const *)b;
	dword length = left->name_length < right->name_length ? right->name_length : left->name_length;
	for (dword i = 0; i < length; i++)
	{
		byte left_letter = g_signature_file_upper_case[left->name[i]];
		byte right_letter = g_signature_file_upper_case[right->name[i]];
		if (left_letter != right_letter)
			return left_letter - right_letter;
	}
	return left->name_length - right->name_length;
}

// puts the name behind the record; only for the compiler the length is a reference
__forceinline void set_name(s_file *file, const char *name, const dword &length)
{
	dword *to = &file->name_length;
	file->name = (char *)(file + 1);
	*to = length;
	memcpy((char *)file->name, name, length);
}

// The file with this name; makes it with this size, in bytes, if there is none. 0 without memory.
// @retail 0x36c7f3
s_file *__stdcall signature_file_find_or_add_file(const char *name, dword size)
{
	s_file wanted;
	s_file *key = &wanted;
	wanted.name = name;
	key->name_length = strlen(name);
	dword i;
	for (i = 0; i < g_signature_file_files.count; i++)
	{
		s_file *file = (s_file *)g_signature_file_files.entries[i];
		if (signature_file_compare_files(&file, &key) == 0)
			return file;
	}
	if (!signature_file_grow_table(&g_signature_file_files, i + 1))
		return 0;
	s_file *file = (s_file *)LocalAlloc(k_memory_zeroed, wanted.name_length + sizeof(s_file));
	if (file == 0)
	{
		g_signature_file_files.count--;
		return 0;
	}
	g_signature_file_files.entries[i] = file;
	set_name(file, name, wanted.name_length);
	file->size = size;
	return file;
}

// Adds a signature, and with k_signature_of_part the part of the file `name` that it is for: `size` bytes from `offset` on, size 0 = up to the
// end. With k_signature_made_here the signature is the SHA-1 of the part, else the `hash_size` bytes of the caller. `data` is the whole file in
// memory with its size, or 0: then the file is opened, in a folder whose name nothing sets. `index` is the number of the signature, or -1
// for any. If something fails the signature and the part are taken out again; the memory of a part that was in its table is lost, as in the
// original.
// @retail 0x36c8af
extern "C" int __stdcall XcsRegisterSignatureWithData(long index, dword flags, const void *hash, dword hash_size, const char *name, dword offset, dword size, const byte *data, dword data_size)
{
	void *handle = k_no_file;
	s_part *part = 0;
	int added = 0;
	dword read;
	if (((flags & k_signature_of_part) && name == 0)
		|| (!(flags & k_signature_made_here) && hash_size == 0)
		|| (hash_size != 0 && hash == 0)
		|| (index == -1 && !(flags & k_signature_of_part)))
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (flags & k_signature_made_here)
		hash_size = k_hash_size;
	s_signature *signature = signature_file_add_signature(index, flags, hash_size);
	if (signature == 0)
		return 0;
	s_file *file;
	if (flags & k_signature_of_part)
	{
		if (data == 0)
		{
			char path[0x104];
			sprintf(path, "%s\\%s", g_signature_file_folder, name);
			handle = CreateFileA(path, GENERIC_READ, k_share_read, 0, OPEN_EXISTING, 0, 0);
			if (handle == k_no_file)
				goto no_file;
			data_size = GetFileSize(handle, 0);
			if (data_size == 0xffffffff)               // an error
				goto failed;
		}
		file = signature_file_find_or_add_file(name, data_size);
		if (file == 0)
			goto failed;
		if (size == 0)
			size = file->size - offset;         // as in the original: an `offset` behind the end is not noticed then
		if (offset + size > file->size)
			goto failed;
		part = (s_part *)LocalAlloc(0, sizeof(s_part));
		if (part == 0)
			goto failed;
		part->offset = offset;
		part->size = size;
		part->index = signature->index;
		dword count = file->parts.count;
		if (!signature_file_grow_table(&file->parts, count + 1))
			goto failed;
		file->parts.entries[count] = part;
		part = 0;
		added = 1;
	}
	if (flags & k_signature_made_here)
	{
		byte context[k_hash_context_size];
		XcSHAInit_2d6f90(context);
		if (data == 0)
		{
			byte buffer[0x2000];
			if (SetFilePointer(handle, offset, 0, 0) == 0xffffffff)
				goto failed;
			while (size != 0)
			{
				dword block = size >= sizeof(buffer) ? sizeof(buffer) : size;
				if (!ReadFile(handle, buffer, block, &read, 0) || read != block)
					goto failed;
				XcSHAUpdate_2d6f8a(context, buffer, block);
				size -= block;
			}
		}
		else
			XcSHAUpdate_2d6f8a(context, data + offset, size);
		XcSHAFinal_2d6f84(context, signature->hash);
	}
	else
		memcpy(signature->hash, hash, hash_size);
	if (handle != k_no_file)
		CloseHandle(handle);
	return 1;
failed:
	if (handle != k_no_file)
		CloseHandle(handle);
	if (part != 0)
		LocalFree(part);
	if (added)
		file->parts.count--;
no_file:
	signature_file_remove_signature(signature);
	return 0;
}

// Begins a signature file: gives up an earlier one and creates the file. The folder must not be empty text; otherwise it is not used.
// @retail 0x36cb17
extern "C" int __stdcall XcsCreateSignatureFile(const char *path, const char *folder)
{
	signature_file_reset();
	dword length = strlen(folder);
	if (length == 0)
		return 0;
	g_signature_file_handle = CreateFileA(path, k_generic_read_write, 0, 0, CREATE_ALWAYS, 0, 0);
	return g_signature_file_handle != k_no_file;
}

// Sets the number of the title, three more numbers, the flags (k_head_is_signed) and the block of information, of which it keeps a copy;
// `size` in bytes. 0 without memory.
// @retail 0x36cb61
extern "C" int __stdcall XcsSetSignatureFileInformationEx(dword title_id, dword second, dword third, dword fourth, dword flags, const void *information, dword size)
{
	g_signature_file_head.information[0] = title_id;
	g_signature_file_head.information[1] = second;
	g_signature_file_head.information[2] = third;
	g_signature_file_head.information[3] = fourth;
	g_signature_file_head.flags = flags;
	g_signature_file_head.sections[0].size = size;
	void *copy = LocalAlloc(0, size);
	g_signature_file_head.sections[0].offset = (dword)copy;
	if (copy == 0)
		return 0;
	memcpy(copy, information, size);
	return 1;
}

// Gives the signatures without a number the free ones: those of the caller the lowest, the hashes made here the ones behind all of these. 0
// if the two ranges meet, or without memory.
// @retail 0x36cbc6
int __stdcall signature_file_give_numbers()
{
	dword low = 0;
	dword high = g_signature_file_next_number;
	for (dword i = 0; i < g_signature_file_unnumbered.count; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_unnumbered.entries[i];
		if (signature != 0 && signature->references <= 1)
		{
			dword *place = signature->flags & k_signature_made_here ? &high : &low;
			while (*place < g_signature_file_signatures.count && g_signature_file_signatures.entries[*place] != 0)
				(*place)++;
			if (high < low)
				return 0;
			dword index = *place;
			if (!signature_file_grow_table(&g_signature_file_signatures, index + 1))
				return 0;
			signature->index = index;
			g_signature_file_signatures.entries[index] = signature;
			signature->references++;
			if (high < g_signature_file_first_hash)
				g_signature_file_first_hash = high;
			*place = index + 1;
		}
	}
	return 1;
}

// Writes a file into the tree, `offset` bytes from its start: size, parts, numbers of their signatures, name. Returns the place behind it.
// @retail 0x36cc88
byte *__stdcall signature_file_write_entry(dword index, dword offset, s_tree_entry *entry)
{
	s_file *file = (s_file *)g_signature_file_files.entries[index];
	file->offset = offset;
	entry->size = file->size;
	entry->part_count = (word)file->parts.count;
	entry->name_length = (word)file->name_length;
	memcpy((byte *)entry->parts + entry->part_count * k_part_size, file->name, file->name_length);
	for (dword i = 0; i < file->parts.count; i++)
	{
		s_part *part = (s_part *)file->parts.entries[i];
		if (part->index < 0)
			part->index = ((s_signature *)g_signature_file_unnumbered.entries[-1 - part->index])->index;
		entry->parts[i].offset = part->offset;
		entry->parts[i].size = part->size;
		((word *)&entry->parts[entry->part_count])[i] = (word)part->index;
	}
	return (byte *)entry + file->entry_size;
}

// Links the sorted files from `first` up to, not with, `end` as a tree. The root is the middle one. Returns its offset, 0 if there are none.
// @retail 0x36cd3c
word __stdcall signature_file_link_tree(byte *tree, dword first, dword end)
{
	if (first >= end)
		return 0;
	dword middle = (first + end) >> 1;
	s_file *file = (s_file *)g_signature_file_files.entries[middle];
	s_tree_entry *entry = (s_tree_entry *)(file->offset + tree);
	entry->left = signature_file_link_tree(tree, first, middle);
	entry->right = signature_file_link_tree(tree, middle + 1, end);
	return (word)file->offset;
}

// Fills in the hash of a section: the SHA-1 of its data.
// @retail 0x36cd8e
void __stdcall signature_file_hash_section(s_section *section, const void *data)
{
	byte context[k_hash_context_size];
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, data, section->size);
	XcSHAFinal_2d6f84(context, section->hash);
}

// Writes a section, or without one the head and, if its flags ask for it, its signature. The signature takes room behind the head, so the
// offsets of the two sections grow then. 0 if writing fails or if there can be no signature.
// @retail 0x36cdc2
int __stdcall signature_file_write_section(s_section *section, const void *data)
{
	s_section head;
	dword written;
	dword with_signature = 0;
	if (section == 0)
	{
		with_signature = g_signature_file_head.flags >> 31;
		section = &head;
		head.size = g_signature_file_head.size;
		head.offset = 0;
		data = &g_signature_file_head;
		if (with_signature)
		{
			g_signature_file_head.sections[2].offset = g_signature_file_head.size;
			g_signature_file_head.sections[2].size = sizeof(s_head_signature);
			memset(g_signature_file_head.sections[2].hash, 0, sizeof(g_signature_file_head.sections[2].hash));
			g_signature_file_head.sections[0].offset += sizeof(s_head_signature);
			g_signature_file_head.sections[1].offset += sizeof(s_head_signature);
		}
		else
			memset(&g_signature_file_head.sections[2], 0, sizeof(s_head_signature));   // too much, as in the original: runs over the end of the head
	}
	if (SetFilePointer(g_signature_file_handle, section->offset, 0, 0) != 0xffffffff
		&& WriteFile(g_signature_file_handle, data, section->size, &written, 0)
		&& written == section->size)
	{
		int result = 1;
		if (with_signature)
		{
			g_signature_file_head_signature.size = sizeof(s_head_signature);
			g_signature_file_head_signature.version = 1;
			g_signature_file_head_signature.unknown_8 = 0;
			g_signature_file_head_signature.unknown_4 = 0;
			void *signature = XCalculateSignatureBegin(k_sign_with_logon_key);
			if (signature == (void *)-1)
				return 0;
			XCalculateSignatureUpdate(signature, g_signature_file_head.information, g_signature_file_head.size - 0x24);          // from there to the end of the head
			XCalculateSignatureUpdate(signature, &g_signature_file_head_signature, 0xc);           // what stands in front of the signature
			XCalculateSignatureEnd(signature, g_signature_file_head_signature.signature);
			result = WriteFile(g_signature_file_handle, &g_signature_file_head_signature, sizeof(g_signature_file_head_signature), &written, 0) && written == sizeof(g_signature_file_head_signature);
		}
		return result;
	}
	return 0;
}

// Gives out the numbers, puts signatures and files together, writes the file, closes it and gives up everything. If it fails before the
// writing, because the entries of the files take more than 64 KB or without memory, the file stays open; if the writing
// fails it is left empty. The memory for the second section is not freed, as in the original. Also as in the original: there must be at
// least one signature without a number of its own or one hash made here; otherwise g_signature_file_first_hash is still k_no_index, and the
// first loop runs far behind the table.
// @retail 0x36cef2
extern "C" int __stdcall XcsWriteSignatureFile()
{
	if (!signature_file_give_numbers())
		return 0;
	dword i;
	dword start = (g_signature_file_signatures.count - g_signature_file_first_hash) * k_hash_size + sizeof(s_body) - 4;
	for (i = 0; i < g_signature_file_first_hash; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		start += sizeof(s_row);
		if (signature != 0)
			start += signature->size;
	}
	start = (start + 3) & ~3;
	dword total = 0;
	for (i = 0; i < g_signature_file_files.count; i++)
	{
		if ((word)total != total)          // offsets in the tree are words
		{
			SetLastError(k_error_other);
			return 0;
		}
		s_file *file = (s_file *)g_signature_file_files.entries[i];
		file->entry_size = (file->name_length + file->parts.count * k_part_size + 0xf) & ~3;     // 12 bytes in front of the parts; a multiple of 4
		total += file->entry_size;
	}
	total += start;
	s_body *body = (s_body *)LocalAlloc(k_memory_zeroed, total);
	if (body == 0)
		return 0;
	body->row_count = g_signature_file_first_hash;
	body->plain_count = g_signature_file_signatures.count - g_signature_file_first_hash;
	body->tree = start;
	byte *to = body->data;
	for (i = g_signature_file_first_hash; i < g_signature_file_signatures.count; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		if (signature != 0)
		{
			memcpy(to, signature->hash, signature->size);
			to += k_hash_size;
		}
	}
	dword offset = g_signature_file_first_hash * sizeof(s_row);
	byte *rows = body->data + body->plain_count * k_hash_size;
	for (i = 0; i < g_signature_file_first_hash; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		if (signature != 0)
		{
			((s_row *)(body->data + body->plain_count * k_hash_size))[i].size = signature->size;
			((s_row *)(body->data + body->plain_count * k_hash_size))[i].offset = offset;
			memcpy(rows + offset, signature->hash, signature->size);
			offset += signature->size;
		}
	}
	qsort(g_signature_file_files.entries, g_signature_file_files.count, sizeof(void *), signature_file_compare_files);
	dword middle = g_signature_file_files.count >> 1;
	byte *tree = (byte *)body + start;
	byte *next = signature_file_write_entry(middle, 0, (s_tree_entry *)tree);
	for (i = 0; i < g_signature_file_files.count; i++)
		if (i != middle)
			next = signature_file_write_entry(i, next - tree, (s_tree_entry *)next);
	((s_tree_entry *)tree)->left = signature_file_link_tree(tree, 0, middle);
	((s_tree_entry *)tree)->right = signature_file_link_tree(tree, middle + 1, g_signature_file_files.count);
	g_signature_file_head.size = sizeof(s_file_head);
	g_signature_file_head.magic = 'FSCX';
	g_signature_file_head.version = 1;
	void *information = (void *)g_signature_file_head.sections[0].offset;
	g_signature_file_head.sections[0].offset = sizeof(s_file_head);
	signature_file_hash_section(&g_signature_file_head.sections[0], information);
	g_signature_file_head.sections[1].offset = (g_signature_file_head.sections[0].offset + g_signature_file_head.sections[0].size + 0x1f) & ~0x1f;
	g_signature_file_head.sections[1].size = total;
	signature_file_hash_section(&g_signature_file_head.sections[1], body);
	int result = 0;
	if (signature_file_write_section(0, 0)
		&& signature_file_write_section(&g_signature_file_head.sections[0], information)
		&& signature_file_write_section(&g_signature_file_head.sections[1], body))
		result = 1;
	else
	{
		SetFilePointer(g_signature_file_handle, 0, 0, 0);
		SetEndOfFile(g_signature_file_handle);
	}
	CloseHandle(g_signature_file_handle);
	g_signature_file_handle = k_no_file;
	g_signature_file_head.sections[0].offset = (dword)information;
	signature_file_reset();
	return result;
}
