// Online library: writing a signature file. Such a file, "contentmeta.xbx", lies in a folder of content: files that a title, the game, got in
// addition to those on its disc. It says for each file of the folder, or for parts of one, what the bytes have to be.
// src/xapilib/content.cpp reads it. The signature of a part is either a SHA-1 that is computed here, called a hash below, or whatever bytes
// the caller gives for the part, called a given signature.
//
// Begin with XcsCreateSignatureFile. XcsSetSignatureFileInformationEx takes title and flags, XcsRegisterSignatureWithData each file or part,
// and XcsWriteSignatureFile writes everything. The state is in the globals below: there is one signature file at a time.
//
// src/xonline/storage_upload.cpp does this twice when it sends a folder to the storage server: first with zeros as the signatures, to learn
// how large the file becomes, then with the SHA-1 of each file, which it has computed by itself. So all of its signatures are given ones.
//
// Each part refers to its signature by number. Given signatures have the numbers from 0 on. Hashes have the numbers after them.
// With k_number_later a signature stays in g_signature_file_unnumbered alone until the writer assigns it a number. A caller can also
// supply a number, but that puts the signature in the wrong place. See signature_file_add_signature.
//
// The file on the disk (the first two records and the last one are in include/xapi_lib.h):
//   s_content_header    title, number of the offer, flags, and for each section after it the place and the size, for the last two also the
//                       SHA-1. The signature in front stays 0: src/xapilib/content.cpp makes it when a console installs the content
//   s_content_options   only with k_content_has_options: a signature of the head from the title id on and of the 12 bytes in front of the
//                       signature, with the key that the server gave at the logon of the user
//   the description     a block of bytes from the caller
//   s_content_files     the hashes, the given signatures, and the files with their parts as a binary search tree by name
//
// Functions that return an int return 1 on success and 0 on failure, unless they say otherwise. Only some failures set the last error.
// @flags /O1 /Oi
#include "xapi_lib.h"
#include "short_addresses.h"

extern "C"
{
	void __cdecl qsort(void *, size_t, size_t, int (__cdecl *)(const void *, const void *));
	HANDLE WINAPI XCalculateSignatureBegin(DWORD kind);               // INVALID_HANDLE_VALUE on failure
	DWORD WINAPI XCalculateSignatureUpdate(HANDLE signature, const void *data, DWORD size);
	DWORD WINAPI XCalculateSignatureEnd(HANDLE signature, BYTE *out);
}

#define k_error_other 0xffffffff           // no error code of Win32: only says that something failed

#define k_first_hash_unknown 0xffffffff    // g_signature_file_first_hash does not yet say where the numbers for hashes begin

#define k_table_step 32                    // the memory of a table grows by this many entries

#define k_content_type 1                   // s_content_header.content_type; nothing in the libraries looks at it
#define k_files_alignment 32               // the offset of s_content_files is a multiple of this, until the options move it
#define k_tree_part_size 10                // bytes of a part in s_tree_entry: offset, size and the number of its signature

// ---- in memory

struct s_table                    // a growing array of pointers
{
	void **entries;
	dword count;                  // 0x4: entries in use, some of which may be 0
	dword capacity;               // 0x8: entries that there is memory for
};
CHECK_SIZE(s_table, 0xc);

struct s_signature
{
	long number;                  // below 0 = it has none yet; then this is -1 - its place in g_signature_file_unnumbered
	dword references;             // 0x4: in how many of the two tables it is
	dword size;                   // 0x8: bytes of `value`
	dword flags;                  // 0xc: k_signature_of_part, k_signature_made_here
	byte value[1];                // 0x10: the hash, or the bytes of the caller
};
CHECK_SIZE(s_signature, 0x14);

struct s_part                     // a part of a file, in bytes
{
	dword offset;
	dword size;                   // 0x4
	long signature_number;        // 0x8: s_signature.number; if below 0, that from the time when the part was entered, until the entry is written
};
CHECK_SIZE(s_part, 0xc);

struct s_file
{
	const char *name;             // after this record, without a 0 at its end
	dword name_length;            // 0x4
	dword size;                   // 0x8: bytes
	dword entry_offset;           // 0xc: from the start of the tree to its s_tree_entry
	dword entry_size;             // 0x10: bytes of that entry with parts and name
	s_table parts;                // 0x14: s_part
};
CHECK_SIZE(s_file, 0x20);

// ---- in the file

struct s_given_signature          // where in s_content_files the value of a given signature is
{
	dword size;                   // bytes
	dword offset;                 // 0x4: from the first of these records
};
CHECK_SIZE(s_given_signature, 0x8);

struct s_tree_entry               // a file in the tree
{
	word left;                    // offsets of the two subtrees from the start of the tree. 0 = none: only the root is there
	word right;                   // 0x2
	word part_count;              // 0x4
	word name_length;             // 0x6
	dword size;                   // 0x8: bytes of the file
	struct { dword offset, size; } parts[1];   // 0xc: after all parts the numbers of their signatures (words), then the name without a 0
};
CHECK_SIZE(s_tree_entry, 0x14);

// ---- the signature file that is being made

extern const byte g_signature_file_upper_case[256];    // each letter of Latin-1 as a capital, all other characters as they are
extern s_content_header g_signature_file_head;         // until the file is written, description.offset is the address of a copy in memory
extern s_content_options g_signature_file_options;
extern s_table g_signature_file_files;                 // s_file
extern s_table g_signature_file_signatures;            // s_signature by number
extern s_table g_signature_file_unnumbered;            // s_signature that were entered without a number, also after they got one
extern dword g_signature_file_given_count;             // how many given signatures there are
extern dword g_signature_file_given_end;               // the numbers below this one are for given signatures
extern dword g_signature_file_first_hash;              // the first number for hashes, also if there are none; or k_first_hash_unknown
extern char g_signature_file_folder[k_path_size];      // where files are opened that come without their data; nothing sets it
extern dword g_signature_file_unused_1;                // these two are only set to 0
extern dword g_signature_file_unused_2;

// ---- tables

// Empties a table, which keeps its array of pointers. `clean` is called for each entry and returns whether the entry is to be freed; if
// `clean` is 0, all are.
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

// Frees the parts of a file and their table: the `clean` for the table of files. Always returns 1, so the file itself is freed as well.
// @retail 0x36c50a
int __stdcall signature_file_clean_file(void *item)
{
	s_file *file = (s_file *)item;
	signature_file_clean_table(&file->parts, 0);
	LocalFree(file->parts.entries);
	return 1;
}

// Takes one reference off the count of a signature: the `clean` for the two tables of signatures. Returns 1 if it was the last one, so a
// signature that is in both tables is freed with the second.
// @retail 0x36c528
int __stdcall signature_file_clean_signature(void *item)
{
	return --((s_signature *)item)->references == 0;
}

// Forgets everything that was entered. A signature file that is still open is emptied and closed, but not deleted. As in the original the
// copy of the description is not freed: each signature file leaves it behind, an empty block if there was none.
// @retail 0x36c538
extern "C" void __stdcall signature_file_reset()
{
	if (g_signature_file_handle != INVALID_HANDLE_VALUE)
	{
		SetFilePointer(g_signature_file_handle, 0, 0, FILE_BEGIN);
		SetEndOfFile(g_signature_file_handle);
		CloseHandle(g_signature_file_handle);
		g_signature_file_handle = INVALID_HANDLE_VALUE;
	}
	signature_file_clean_table(&g_signature_file_files, signature_file_clean_file);
	signature_file_clean_table(&g_signature_file_signatures, signature_file_clean_signature);
	signature_file_clean_table(&g_signature_file_unnumbered, signature_file_clean_signature);
	g_signature_file_first_hash = k_first_hash_unknown;
	g_signature_file_given_end = 0;
	g_signature_file_given_count = 0;
	g_signature_file_unused_2 = 0;
	memset(&g_signature_file_head, 0, sizeof(g_signature_file_head));
	memset(&g_signature_file_options, 0, sizeof(g_signature_file_options));
	g_signature_file_unused_1 = 0;
}

// Sets the count of a table, which may also become smaller, and gets more memory if there is too little; the new memory is filled with 0.
// Returns 0 if there is no memory; the table then stays as it was.
// @retail 0x36c5d0
int __stdcall signature_file_set_table_count(s_table *table, dword count)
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

// ---- entering signatures and files

// Makes a signature with room for a value of `size` bytes, which the caller fills in, and puts it into the table of signatures without a
// number (`number` is k_number_later) or into the one by number. Returns 0 if there is no memory, if the place in the table is taken, or if
// the number does not fit: given signatures have to stay below the hashes.
//
// Numbers of the caller's own do not work. As in the original `place` gets no value for a number that the caller gives, and in the
// executable it shares its memory with `flags`, which are then taken for the place in the table; besides, the last such number decides
// where the hashes begin and the given signatures end, not the lowest or the highest one. Nothing in this program gives a number.
// @retail 0x36c651
s_signature *__stdcall signature_file_add_signature(long number, dword flags, dword size)
{
	s_table *table;
	dword place;
	if (number == k_number_later)
	{
		// without a number: after the others without one, given signatures and hashes alike. The given ones must not get as many as to reach
		// the hashes
		table = &g_signature_file_unnumbered;
		place = g_signature_file_unnumbered.count;
		number = -1 - place;
		if (!(flags & k_signature_made_here) && g_signature_file_given_count >= g_signature_file_first_hash)
		{
			SetLastError(k_error_other);         // the given signatures have used up all numbers below the hashes
			return 0;
		}
	}
	else
	{
		// with a number: does it lie on the right side of the border between the two kinds?
		table = &g_signature_file_signatures;
		if (flags & k_signature_made_here)
		{
			if ((dword)number < g_signature_file_given_end)
			{
				SetLastError(k_error_other);
				return 0;
			}
			g_signature_file_first_hash = number;       // the last number counts here, not the lowest: see above
		}
		else
		{
			if ((dword)number >= g_signature_file_first_hash)
			{
				SetLastError(k_error_other);
				return 0;
			}
			g_signature_file_given_end = number + 1;    // the last number counts here, not the highest
		}
	}
	if (!signature_file_set_table_count(table, place + 1))
		return 0;
	// the place must be free
	s_signature **entry = (s_signature **)&table->entries[place];
	if (*entry != 0)
	{
		SetLastError(k_error_other);
		return 0;
	}
	*entry = (s_signature *)LocalAlloc(0, size + offsetof(s_signature, value));
	if (*entry == 0)
		return 0;
	(*entry)->references = 1;
	(*entry)->number = number;
	(*entry)->size = size;
	(*entry)->flags = flags;
	if (!(flags & k_signature_made_here))
	{
		// there have to be as many numbers for given signatures as there are given signatures
		g_signature_file_given_count++;
		if (g_signature_file_given_count > g_signature_file_given_end)
			g_signature_file_given_end = g_signature_file_given_count;
	}
	return *entry;
}

// Takes out and frees the signature that was added last. Its table then ends with the last entry in front of it that is in use, but never
// gets shorter than one entry.
//
// One number is forgotten. As in the original g_signature_file_given_end is not set back: if the last given signature has failed, there are no
// hashes, and the file is written all the same, XcsWriteSignatureFile counts -1 hashes and writes in front of its memory.
// src/xonline/storage_upload.cpp gives the file up then.
// @retail 0x36c733
void __stdcall signature_file_remove_signature(s_signature *signature)
{
	s_table *table;
	dword place;
	if (signature->number < 0)
	{
		place = -1 - signature->number;
		table = &g_signature_file_unnumbered;
	}
	else
	{
		place = signature->number;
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

// Compares two files by name, for qsort: below 0, 0 or above 0. Capitals and small letters are equal.
//
// It has two flaws. As in the original it compares as many letters as the longer name has: if one name begins with the other, the bytes in
// memory after the shorter one decide the order, and with that its place in the tree. And a letter above 0x7f counts, as in the original, as
// a negative number and is looked up in front of g_signature_file_upper_case.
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

// Returns the file with this name. If there is none it is added, with `size` as the number of its bytes; one that is there keeps the size
// that it has. Returns 0 if there is no memory for a new one.
// @retail 0x36c7f3
s_file *__stdcall signature_file_find_or_add_file(const char *name, dword size)
{
	s_file wanted;
	s_file *key = &wanted;               // the comparison takes the addresses of two pointers, as they are in the table
	key->name = name;
	key->name_length = strlen(name);
	dword i;
	s_file *file;
	for (i = 0; i < g_signature_file_files.count; i++)
	{
		file = (s_file *)g_signature_file_files.entries[i];
		if (signature_file_compare_files(&file, &key) == 0)
			return file;
	}
	if (!signature_file_set_table_count(&g_signature_file_files, i + 1))
		return 0;
	file = (s_file *)LocalAlloc(LMEM_ZEROINIT, key->name_length + sizeof(s_file));
	if (file == 0)
	{
		g_signature_file_files.count--;
		return 0;
	}
	g_signature_file_files.entries[i] = file;
	file->name = (char *)(file + 1);     // the name stands after the record
	file->name_length = key->name_length;
	memcpy((char *)file->name, name, file->name_length);
	file->size = size;
	return file;
}

// Enters a signature. With k_signature_of_part it records a part of the file `name` that starts at `offset` and covers `size` bytes.
// Only with this flag does a size of 0 mean all the bytes from `offset` to the end of the file.
// With k_signature_made_here it computes the SHA-1 of the bytes at `offset`. Otherwise it copies `value_size` bytes from `value`.
// `number` is the number of the signature. Only k_number_later puts it in the right place, and that requires k_signature_of_part.
// See signature_file_add_signature.
//
// `data` is the file in memory, and `file_size` the number of its bytes. Only a hash reads the bytes, so for a given signature `data` may
// be any address but 0, as in src/xonline/storage_upload.cpp. If it is 0 and k_signature_of_part is set, the file is opened on the disk, in the
// folder g_signature_file_folder, which nothing sets.
//
// If it fails, signature and part are taken out again, but a file that was new stays in the table. Two cases go wrong that this program
// does not have. As in the original the memory of a part that was in its table already is not freed after a failure; and an `offset` past
// the end of the file is not noticed if `size` is 0.
// @retail 0x36c8af
extern "C" int __stdcall XcsRegisterSignatureWithData(long number, dword flags, const void *value, dword value_size,
	const char *name, dword offset, dword size, const byte *data, dword file_size)
{
	HANDLE handle = INVALID_HANDLE_VALUE;
	s_part *part = 0;                    // the new part, until it is in the table of its file
	int added = 0;                       // 1 when it is there
	dword read;
	if (((flags & k_signature_of_part) && name == 0)
		|| (!(flags & k_signature_made_here) && value_size == 0)
		|| (value_size != 0 && value == 0)
		|| (number == k_number_later && !(flags & k_signature_of_part)))
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (flags & k_signature_made_here)
		value_size = k_digest_size;
	s_signature *signature = signature_file_add_signature(number, flags, value_size);
	if (signature == 0)
		return 0;

	// the part goes into the table of its file
	s_file *file;
	if (flags & k_signature_of_part)
	{
		// the file: in the memory of the caller, or opened here
		if (data == 0)
		{
			char path[k_path_size];
			sprintf(path, "%s\\%s", g_signature_file_folder, name);
			handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
			if (handle == INVALID_HANDLE_VALUE)
				goto no_file;
			file_size = GetFileSize(handle, 0);
			if (file_size == INVALID_FILE_SIZE)
				goto failed;
		}
		file = signature_file_find_or_add_file(name, file_size);
		if (file == 0)
			goto failed;
		if (size == 0)
			size = file->size - offset;         // an `offset` past the end is noticed neither here nor by the next test
		if (offset + size > file->size)
			goto failed;
		// the part goes to the end of the file's table
		part = (s_part *)LocalAlloc(0, sizeof(s_part));
		if (part == 0)
			goto failed;
		part->offset = offset;
		part->size = size;
		part->signature_number = signature->number;
		dword count = file->parts.count;
		if (!signature_file_set_table_count(&file->parts, count + 1))
			goto failed;
		file->parts.entries[count] = part;
		part = 0;
		added = 1;
	}

	// the value: the SHA-1 of the bytes in the file or in memory, or what the caller gives
	if (flags & k_signature_made_here)
	{
		sha_context context;
		XcSHAInit_2d6f90(context);
		if (data == 0)
		{
			byte buffer[0x2000];
			if (SetFilePointer(handle, offset, 0, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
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
		XcSHAFinal_2d6f84(context, signature->value);
	}
	else
		memcpy(signature->value, value, value_size);
	if (handle != INVALID_HANDLE_VALUE)
		CloseHandle(handle);
	return 1;

failed:
	if (handle != INVALID_HANDLE_VALUE)
		CloseHandle(handle);
	if (part != 0)
		LocalFree(part);
	if (added)
		file->parts.count--;
no_file:
	signature_file_remove_signature(signature);
	return 0;
}

// ---- the file

// Begins a signature file: forgets what was entered before and creates the file at `path`. Returns 0 if that is not possible, or
// if `folder` is an empty string. As in the original this is all that `folder` is used for: g_signature_file_folder does not get
// it, so that files on the disk would be looked for in no folder at all.
// @retail 0x36cb17
extern "C" int __stdcall XcsCreateSignatureFile(const char *path, const char *folder)
{
	signature_file_reset();
	if (strlen(folder) == 0)
		return 0;
	g_signature_file_handle = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
	return g_signature_file_handle != INVALID_HANDLE_VALUE;
}

// Sets what the caller decides about the head of the file (s_content_header): title, number of the offer, kind bits and k_content_ flags.
// With k_content_has_options the file gets an s_content_options. Keeps a copy of the description, `size` bytes, which may be 0. Returns 0 if there is
// no memory for the copy. Must be called after XcsCreateSignatureFile, because that clears the head.
// @retail 0x36cb61
extern "C" int __stdcall XcsSetSignatureFileInformationEx(dword title_id, dword offering_low, dword offering_high, dword kind_bits,
	dword flags, const void *description, dword size)
{
	g_signature_file_head.title_id = title_id;
	g_signature_file_head.offering_low = offering_low;
	g_signature_file_head.offering_high = offering_high;
	g_signature_file_head.kind_bits = kind_bits;
	g_signature_file_head.flags = flags;
	g_signature_file_head.description.size = size;
	void *copy = LocalAlloc(0, size);
	g_signature_file_head.description.offset = SHORT_ADDRESS(copy);
	if (copy == 0)
		return 0;
	memcpy(copy, description, size);
	return 1;
}

// Gives numbers to the signatures that have none and puts them into the table by number, too. Given signatures get the lowest free numbers,
// hashes the free ones from g_signature_file_given_end on. Returns 0 if there is no memory, or if the numbers of the given signatures have
// gone past the next one for a hash.
//
// Hashes and given signatures do not mix well. As in the original the table by number always ends after the signature that got its number
// last: if that is a given one, the hashes, which have higher numbers, do not get into the file. In this program all are given ones.
// @retail 0x36cbc6
int __stdcall signature_file_assign_numbers()
{
	dword next_given = 0;
	dword next_hash = g_signature_file_given_end;
	for (dword i = 0; i < g_signature_file_unnumbered.count; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_unnumbered.entries[i];
		if (signature != 0 && signature->references <= 1)        // it is in this table only
		{
			dword *next = signature->flags & k_signature_made_here ? &next_hash : &next_given;
			while (*next < g_signature_file_signatures.count && g_signature_file_signatures.entries[*next] != 0)
				(*next)++;
			if (next_hash < next_given)
				return 0;
			dword number = *next;
			if (!signature_file_set_table_count(&g_signature_file_signatures, number + 1))
				return 0;
			signature->number = number;
			g_signature_file_signatures.entries[number] = signature;
			signature->references++;
			if (next_hash < g_signature_file_first_hash)         // so the first signature sets it, a given one as well
				g_signature_file_first_hash = next_hash;
			*next = number + 1;
		}
	}
	return 1;
}

// Writes the entry of a file, with its parts and its name, into the tree in memory. `index` is the place of the file in its table, `offset`
// that of the entry in the tree, in bytes. Returns the address after the entry.
// @retail 0x36cc88
byte *__stdcall signature_file_write_entry(dword index, dword offset, s_tree_entry *entry)
{
	s_file *file = (s_file *)g_signature_file_files.entries[index];
	file->entry_offset = offset;
	entry->size = file->size;
	entry->part_count = (word)file->parts.count;
	entry->name_length = (word)file->name_length;
	memcpy((byte *)entry->parts + entry->part_count * k_tree_part_size, file->name, file->name_length);
	for (dword i = 0; i < file->parts.count; i++)
	{
		s_part *part = (s_part *)file->parts.entries[i];
		if (part->signature_number < 0)          // the signature had no number when the part was entered; it has one now
			part->signature_number = ((s_signature *)g_signature_file_unnumbered.entries[-1 - part->signature_number])->number;
		entry->parts[i].offset = part->offset;
		entry->parts[i].size = part->size;
		((word *)&entry->parts[entry->part_count])[i] = (word)part->signature_number;
	}
	return (byte *)entry + file->entry_size;
}

// Links the entries of the files from `first` up to, but not including, `end` as a binary search tree. The files are sorted by name: the
// middle one is the root, those in front of it are on its left, those after it on its right. Returns the offset of the root in the tree, 0
// if there are no files.
// @retail 0x36cd3c
word __stdcall signature_file_link_tree(byte *tree, dword first, dword end)
{
	if (first >= end)
		return 0;
	dword middle = (first + end) >> 1;
	s_file *file = (s_file *)g_signature_file_files.entries[middle];
	s_tree_entry *entry = (s_tree_entry *)(file->entry_offset + tree);
	entry->left = signature_file_link_tree(tree, first, middle);
	entry->right = signature_file_link_tree(tree, middle + 1, end);
	return (word)file->entry_offset;
}

// Fills in the digest of a section: the SHA-1 of its data.
// @retail 0x36cd8e
void __stdcall signature_file_compute_digest(s_content_section *section, const void *data)
{
	sha_context context;
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, data, section->size);
	XcSHAFinal_2d6f84(context, section->digest);
}

// Writes the data of a section to its place in the file. If `section` is 0 it writes the head and, if the flags ask for them, the options
// after it, which hold the signature of the head. The two other sections move toward the end by the size of the options, so the head has to
// be written before them.
//
// Returns 0 if a write fails, or if no signature can be begun, for example because nobody is logged on. As in the original it is not
// noticed if a later step of the signature fails: the file then has a wrong one, or one that is all 0 if the key is gone when it is
// ended.
// @retail 0x36cdc2
int __stdcall signature_file_write_section(s_content_section *section, const void *data)
{
	s_content_section head;
	dword written;
	dword with_options = 0;
	if (section == 0)
	{
		// the head; the options go after it as the third section
		with_options = (g_signature_file_head.flags & k_content_has_options) != 0;
		section = &head;
		head.size = g_signature_file_head.header_size;
		head.offset = 0;
		data = &g_signature_file_head;
		if (with_options)
		{
			g_signature_file_head.options.offset = g_signature_file_head.header_size;
			g_signature_file_head.options.size = sizeof(s_content_options);
			memset(g_signature_file_head.options.digest, 0, sizeof(g_signature_file_head.options.digest));
			g_signature_file_head.description.offset += sizeof(s_content_options);
			g_signature_file_head.files.offset += sizeof(s_content_options);
		}
		else
		{
			// Clears the record of the section. As in the original too much is cleared, the size of the options themselves and
			// not that of their record: the globals after the head are cleared, too, among them the tables of the files and of
			// the signatures without a number, whose memory is lost with all that they hold. This signature file does not need
			// them anymore, and this program always asks for the options.
			memset(&g_signature_file_head.options, 0, sizeof(s_content_options));
		}
	}
	if (SetFilePointer(g_signature_file_handle, section->offset, 0, FILE_BEGIN) != INVALID_SET_FILE_POINTER
		&& WriteFile(g_signature_file_handle, data, section->size, &written, 0)
		&& written == section->size)
	{
		int result = 1;
		if (with_options)
		{
			// what is signed: the head from the title id on, and the fields of the options in front of the signature
			g_signature_file_options.size = sizeof(s_content_options);
			g_signature_file_options.version = k_content_options_version;
			g_signature_file_options.field_8 = 0;
			g_signature_file_options.field_4 = 0;
			HANDLE signature = XCalculateSignatureBegin(k_signature_online);
			if (signature == INVALID_HANDLE_VALUE)
				return 0;
			XCalculateSignatureUpdate(signature, &g_signature_file_head.title_id,
				g_signature_file_head.header_size - offsetof(s_content_header, title_id));
			XCalculateSignatureUpdate(signature, &g_signature_file_options, offsetof(s_content_options, signature));
			XCalculateSignatureEnd(signature, g_signature_file_options.signature);
			result = WriteFile(g_signature_file_handle, &g_signature_file_options, sizeof(g_signature_file_options), &written, 0)
				&& written == sizeof(g_signature_file_options);
		}
		return result;
	}
	return 0;
}

// Returns the records of the given signatures, which are after the hashes.
inline s_given_signature *given_signatures(s_content_files *files)
{
	return (s_given_signature *)(files->data + files->hash_count * k_digest_size);
}

// Writes everything that was entered into the signature file, closes the file and forgets it all. Returns 1, or 0 if it fails. At least one
// signature must be entered before: without one g_signature_file_first_hash is k_first_hash_unknown, and the loop over the given signatures runs
// far past their table.
//
// If writing fails, the file is left empty. If it fails before that, because there is no memory or no number for a signature, or because the
// entries of the files take too much room (the offset of an entry in the tree has to stay below 64 KB), the file stays open and nothing is
// forgotten: signature_file_reset does that.
//
// Two things are wrong here. As in the original the test of these offsets takes the files in the order in which they were entered, not in
// that of the tree: an entry that lies at 64 KB or beyond can still get through, and the upper half of its offset is lost. And the memory
// for the s_content_files, as large as that part of the file, is not freed, as in the original.
// @retail 0x36cef2
extern "C" int __stdcall XcsWriteSignatureFile()
{
	if (!signature_file_assign_numbers())
		return 0;

	// the size of the s_content_files up to the tree: its first fields, the hashes, and a record and the value for each given signature
	dword i;
	dword tree_offset = (g_signature_file_signatures.count - g_signature_file_first_hash) * k_digest_size + offsetof(s_content_files, data);
	for (i = 0; i < g_signature_file_first_hash; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		tree_offset += sizeof(s_given_signature);
		if (signature != 0)
			tree_offset += signature->size;
	}
	tree_offset = (tree_offset + 3) & ~3;

	// the size of the tree; an entry takes a multiple of 4 bytes
	dword size = 0;
	for (i = 0; i < g_signature_file_files.count; i++)
	{
		if ((word)size != size)            // `size` is the offset of this entry by the order of entering, and offsets are words
		{
			SetLastError(k_error_other);
			return 0;
		}
		s_file *file = (s_file *)g_signature_file_files.entries[i];
		file->entry_size = (file->name_length + file->parts.count * k_tree_part_size + offsetof(s_tree_entry, parts) + 3) & ~3;
		size += file->entry_size;
	}

	size += tree_offset;                   // from here on that of the whole s_content_files
	s_content_files *files = (s_content_files *)LocalAlloc(LMEM_ZEROINIT, size);
	if (files == 0)
		return 0;
	files->given_count = g_signature_file_first_hash;
	files->hash_count = g_signature_file_signatures.count - g_signature_file_first_hash;
	files->tree_offset = tree_offset;

	// the hashes
	byte *to = files->data;
	for (i = g_signature_file_first_hash; i < g_signature_file_signatures.count; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		if (signature != 0)
		{
			memcpy(to, signature->value, signature->size);
			to += k_digest_size;
		}
	}

	// The given signatures: their records, and after all of these the values. The record of a number that no signature has stays 0
	dword offset = g_signature_file_first_hash * sizeof(s_given_signature);
	byte *given = (byte *)given_signatures(files);
	for (i = 0; i < g_signature_file_first_hash; i++)
	{
		s_signature *signature = (s_signature *)g_signature_file_signatures.entries[i];
		if (signature != 0)
		{
			given_signatures(files)[i].size = signature->size;
			given_signatures(files)[i].offset = offset;
			memcpy(given + offset, signature->value, signature->size);
			offset += signature->size;
		}
	}

	// The tree. Its root is the middle file by name and is in front, so that the offset 0 can mean "no subtree". The others follow
	// by name. They can be linked only when each has its place
	qsort(g_signature_file_files.entries, g_signature_file_files.count, sizeof(void *), signature_file_compare_files);
	dword middle = g_signature_file_files.count >> 1;
	byte *tree = (byte *)files + tree_offset;
	byte *next = signature_file_write_entry(middle, 0, (s_tree_entry *)tree);
	for (i = 0; i < g_signature_file_files.count; i++)
		if (i != middle)
			next = signature_file_write_entry(i, next - tree, (s_tree_entry *)next);
	((s_tree_entry *)tree)->left = signature_file_link_tree(tree, 0, middle);
	((s_tree_entry *)tree)->right = signature_file_link_tree(tree, middle + 1, g_signature_file_files.count);

	// The head. The offset of the description has been the address of its copy up to here; now it becomes the place in the file
	g_signature_file_head.header_size = sizeof(s_content_header);
	g_signature_file_head.magic = k_content_file_magic;
	g_signature_file_head.content_type = k_content_type;
	void *description = FROM_SHORT_ADDRESS(void, g_signature_file_head.description.offset);
	g_signature_file_head.description.offset = sizeof(s_content_header);
	signature_file_compute_digest(&g_signature_file_head.description, description);
	g_signature_file_head.files.offset =
		(g_signature_file_head.description.offset + g_signature_file_head.description.size + k_files_alignment - 1)
		& ~(k_files_alignment - 1);
	g_signature_file_head.files.size = size;
	signature_file_compute_digest(&g_signature_file_head.files, files);

	// the head goes first, because the options after it move the other sections
	int result = 0;
	if (signature_file_write_section(0, 0)
		&& signature_file_write_section(&g_signature_file_head.description, description)
		&& signature_file_write_section(&g_signature_file_head.files, files))
		result = 1;
	else
	{
		SetFilePointer(g_signature_file_handle, 0, 0, FILE_BEGIN);
		SetEndOfFile(g_signature_file_handle);
	}
	CloseHandle(g_signature_file_handle);
	g_signature_file_handle = INVALID_HANDLE_VALUE;
	g_signature_file_head.description.offset = SHORT_ADDRESS(description);      // the address again; signature_file_reset does not free it
	signature_file_reset();
	return result;
}
