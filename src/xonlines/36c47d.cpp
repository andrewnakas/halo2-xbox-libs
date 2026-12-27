// Security part of the online library: the state of the network cable, and the writer of content signature files (magic "XCSF"): two
// tables of signatures (with a number given by the caller, or without), a table of the signed files with their signed parts,
// kept sorted in the file as a tree, and three sections, each with its hash.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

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

struct s_signature                // the hash follows
{
	long index;                   // below 0: without a number yet, -1 - its place in the second table
	dword references;             // 0x4: how many of the two tables have it
	dword size;                   // 0x8
	dword flags;                  // 0xc: SIGNATURE_..
	byte hash[1];                 // 0x10
};

struct s_part                     // 0xc bytes: a signed piece of a file
{
	dword offset;
	dword size;                   // 0x4
	long index;                   // 0x8: of its signature
};

struct s_file                     // 0x20 bytes, the name follows
{
	const char *name;
	dword name_length;            // 0x4
	dword size;                   // 0x8
	dword offset;                 // 0xc: of its entry from the start of the tree
	dword entry_size;             // 0x10
	s_table parts;                // 0x14
};

struct s_section { dword offset; dword size; byte hash[20]; };   // offset: of the first one the address of its memory until the file is written

struct s_file_head                // 0x88 bytes: the head of a signature file
{
	byte unknown_00[0x14];
	dword magic;                  // 0x14
	dword size;                   // 0x18: of this head
	dword version;                // 0x1c
	dword flags;                  // 0x20: HEAD_IS_SIGNED
	dword information[4];         // 0x24: from the caller; the first is the number of the title
	s_section sections[3];        // 0x34: information of the title, the signatures, the signature of the head
};

struct s_head_signature           // 0x70 bytes
{
	word size;
	word version;                 // 0x2
	dword unknown_4;
	dword unknown_8;
	byte signature[0x64];         // 0xc
};

struct s_tree_entry               // a file in the tree; behind the parts their signatures' numbers (words), then the name
{
	word left, right;             // offsets of the subtrees
	word part_count;              // 0x4
	word name_length;             // 0x6
	dword size;                   // 0x8
	struct { dword offset, size; } parts[1]; // 0xc
};

struct s_body                     // the second section
{
	dword plain_count;            // hashes made here: 20 bytes each, without a row
	dword row_count;              // 0x4: signatures of the caller
	dword tree;                   // 0x8: offset of the tree
	byte data[1];                 // 0xc: the hashes, the rows, the signatures of the caller
};

struct s_row { dword size, offset; };

extern "C"
{
	void __stdcall XcspCleanTable(s_table *table, int (__stdcall *clean)(void *));
	int __stdcall XcspCleanFile(void *file);
	int __stdcall XcspCleanSignature(void *signature);
	void __stdcall XcspFreeEverything();
	int __stdcall XcspGrowTable(s_table *table, dword count);
	s_signature *__stdcall XcspAllocateSignature(long index, dword flags, dword size);
	void __stdcall XcspDeleteSignature(s_signature *signature);
	int __cdecl XcspCompareFiles(const void *, const void *);
	s_file *__stdcall XcspLookupFile(const char *name, dword size);
	int __stdcall XcspFixSignatureIndices();
	byte *__stdcall XcspFillFileTableEntry(dword index, dword offset, s_tree_entry *entry);
	word __stdcall XcspBuildFileTree(byte *tree, dword first, dword end);
	void __stdcall XcspComputeSectionDigest(s_section *section, const void *data);
	int __stdcall XcspWriteFileSection(s_section *section, const void *data);
}

void __stdcall function_2d6f84(void *context, void *digest);                       // XcSHAFinal
void __stdcall function_2d6f8a(void *context, const void *data, dword size);       // XcSHAUpdate
void __stdcall function_2d6f90(void *context);                                     // XcSHAInit

extern const byte data_43b900[];           // letters folded to upper case
extern void *data_48481c;                  // the network stack
extern dword data_466d50;                  // the lowest number with a hash made here
extern void *data_466d54;                  // the file
extern dword data_4848c0;                  // the next number for the others
extern s_file_head data_563580;
extern s_table data_563610;                // files
extern s_table data_563620;                // signatures without a number
extern s_head_signature data_563640;
extern dword data_5636b0;
extern char data_5636c0[0x104];            // the folder of the files
extern dword data_5637c4;
extern dword data_5637c8;                  // signatures given by the caller
extern s_table data_5637d0;                // signatures by number

#define SIGNATURE_OF_PART 1              // of a part of a file; else the caller only gives a number and the signature
#define SIGNATURE_MADE_HERE 2            // the SHA-1 of the part
#define HASH_SIZE 20
#define HEAD_IS_SIGNED 0x80000000        // a signature follows the head
#define SIGN_WITH_LOGON_KEY 8            // the kind of signature, see online_signature_install
#define NO_INDEX 0xffffffff
#define NO_FILE (void *)-1
#define ERROR_INVALID_PARAMETER 0x57
#define ERROR_OTHER 0xffffffff
#define GENERIC_READ 0x80000000
#define GENERIC_READ_WRITE 0xc0000000
#define SHARE_READ 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define MEMORY_ZEROED 0x40               // LMEM_ZEROINIT

struct s_processor { byte unknown_00[0x24c]; dword in_dpc; };
__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

extern "C" dword __stdcall XNetGetEthernetLinkStatus()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (data_48481c == 0 && current_processor()->in_dpc == 0)
		PhyInitialize(FALSE, 0);
	dword state = PhyGetLinkState(FALSE);
	KfLowerIrql(irql);
	return state & XNET_ETHERNET_LINK_ACTIVE ? state : 0;
}

void __stdcall XcspCleanTable(s_table *table, int (__stdcall *clean)(void *))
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

int __stdcall XcspCleanFile(void *item)
{
	s_file *file = (s_file *)item;
	XcspCleanTable(&file->parts, 0);
	LocalFree(file->parts.entries);
	return 1;
}

int __stdcall XcspCleanSignature(void *item)
{
	return --((s_signature *)item)->references == 0;
}

void __stdcall XcspFreeEverything()
{
	if (data_466d54 != NO_FILE)
	{
		SetFilePointer(data_466d54, 0, 0, 0);
		SetEndOfFile(data_466d54);
		CloseHandle(data_466d54);
		data_466d54 = NO_FILE;
	}
	XcspCleanTable(&data_563610, XcspCleanFile);
	XcspCleanTable(&data_5637d0, XcspCleanSignature);
	XcspCleanTable(&data_563620, XcspCleanSignature);
	data_466d50 = NO_INDEX;
	data_4848c0 = 0;
	data_5637c8 = 0;
	data_5637c4 = 0;
	memset(&data_563580, 0, sizeof(data_563580));
	memset(&data_563640, 0, sizeof(data_563640));
	data_5636b0 = 0;
}

int __stdcall XcspGrowTable(s_table *table, dword count)
{
	dword capacity = table->capacity;
	if (count > capacity)
	{
		void **old = table->entries;
		table->capacity = (count + 0x1f) & ~0x1f;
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

s_signature *__stdcall XcspAllocateSignature(long index, dword flags, dword size)
{
	s_table *table;
	dword place;
	if (index == -1)
	{
		table = &data_563620;
		place = data_563620.count;
		index = -1 - place;
		if (!(flags & SIGNATURE_MADE_HERE) && data_5637c8 >= data_466d50)
		{
			SetLastError(ERROR_OTHER);
			return 0;
		}
	}
	else
	{
		table = &data_5637d0;     // retail gives `place` no value here
		if (flags & SIGNATURE_MADE_HERE)
		{
			if ((dword)index < data_4848c0)
			{
				SetLastError(ERROR_OTHER);
				return 0;
			}
			data_466d50 = index;
		}
		else
		{
			if ((dword)index >= data_466d50)
			{
				SetLastError(ERROR_OTHER);
				return 0;
			}
			data_4848c0 = index + 1;
		}
	}
	if (!XcspGrowTable(table, place + 1))
		return 0;
	s_signature **entry = (s_signature **)&table->entries[place];
	if (*entry != 0)
	{
		SetLastError(ERROR_OTHER);
		return 0;
	}
	*entry = (s_signature *)LocalAlloc(0, size + 0x10);
	if (*entry == 0)
		return 0;
	(*entry)->references = 1;
	(*entry)->index = index;
	(*entry)->size = size;
	(*entry)->flags = flags;
	if (!(flags & SIGNATURE_MADE_HERE))
	{
		data_5637c8++;
		if (data_5637c8 > data_4848c0)
			data_4848c0 = data_5637c8;
	}
	return *entry;
}

void __stdcall XcspDeleteSignature(s_signature *signature)
{
	s_table *table;
	dword place;
	if (signature->index < 0)
	{
		place = -1 - signature->index;
		table = &data_563620;
	}
	else
	{
		place = signature->index;
		table = &data_5637d0;
	}
	if (!(signature->flags & SIGNATURE_MADE_HERE))
		data_5637c8--;
	LocalFree(table->entries[place]);
	table->entries[place] = 0;
	while (place > 0 && table->entries[place] == 0)
		place--;
	table->count = place + 1;
}

int __cdecl XcspCompareFiles(const void *a, const void *b)
{
	const s_file *left = *(const s_file *const *)a;
	const s_file *right = *(const s_file *const *)b;
	dword length = left->name_length < right->name_length ? right->name_length : left->name_length;
	for (dword i = 0; i < length; i++)
	{
		byte left_letter = data_43b900[left->name[i]];
		byte right_letter = data_43b900[right->name[i]];
		if (left_letter != right_letter)
			return left_letter - right_letter;
	}
	return left->name_length - right->name_length;
}

__forceinline void set_name(s_file *file, const char *name, const dword &length)
{
	dword *to = &file->name_length;
	file->name = (char *)(file + 1);
	*to = length;
	memcpy((char *)file->name, name, length);
}

s_file *__stdcall XcspLookupFile(const char *name, dword size)
{
	s_file wanted;
	s_file *key = &wanted;
	wanted.name = name;
	key->name_length = strlen(name);
	dword i;
	for (i = 0; i < data_563610.count; i++)
	{
		s_file *file = (s_file *)data_563610.entries[i];
		if (XcspCompareFiles(&file, &key) == 0)
			return file;
	}
	if (!XcspGrowTable(&data_563610, i + 1))
		return 0;
	s_file *file = (s_file *)LocalAlloc(MEMORY_ZEROED, wanted.name_length + sizeof(s_file));
	if (file == 0)
	{
		data_563610.count--;
		return 0;
	}
	data_563610.entries[i] = file;
	set_name(file, name, wanted.name_length);
	file->size = size;
	return file;
}

extern "C" int __stdcall XcsRegisterSignatureWithData(long index, dword flags, const void *hash, dword hash_size, const char *name, dword offset, dword size, const byte *data, dword data_size)
{
	void *handle = NO_FILE;
	s_part *part = 0;
	int added = 0;
	dword read;
	if (((flags & SIGNATURE_OF_PART) && name == 0)
		|| (!(flags & SIGNATURE_MADE_HERE) && hash_size == 0)
		|| (hash_size != 0 && hash == 0)
		|| (index == -1 && !(flags & SIGNATURE_OF_PART)))
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (flags & SIGNATURE_MADE_HERE)
		hash_size = HASH_SIZE;
	s_signature *signature = XcspAllocateSignature(index, flags, hash_size);
	if (signature == 0)
		return 0;
	s_file *file;
	if (flags & SIGNATURE_OF_PART)
	{
		if (data == 0)
		{
			char path[0x104];
			sprintf(path, "%s\\%s", data_5636c0, name);
			handle = CreateFileA(path, GENERIC_READ, SHARE_READ, 0, OPEN_EXISTING, 0, 0);
			if (handle == NO_FILE)
				goto no_file;
			data_size = GetFileSize(handle, 0);
			if (data_size == 0xffffffff)
				goto failed;
		}
		file = XcspLookupFile(name, data_size);
		if (file == 0)
			goto failed;
		if (size == 0)
			size = file->size - offset;
		if (offset + size > file->size)
			goto failed;
		part = (s_part *)LocalAlloc(0, sizeof(s_part));
		if (part == 0)
			goto failed;
		part->offset = offset;
		part->size = size;
		part->index = signature->index;
		dword count = file->parts.count;
		if (!XcspGrowTable(&file->parts, count + 1))
			goto failed;
		file->parts.entries[count] = part;
		part = 0;
		added = 1;
	}
	if (flags & SIGNATURE_MADE_HERE)
	{
		byte context[0x74];
		function_2d6f90(context);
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
				function_2d6f8a(context, buffer, block);
				size -= block;
			}
		}
		else
			function_2d6f8a(context, data + offset, size);
		function_2d6f84(context, signature->hash);
	}
	else
		memcpy(signature->hash, hash, hash_size);
	if (handle != NO_FILE)
		CloseHandle(handle);
	return 1;
failed:
	if (handle != NO_FILE)
		CloseHandle(handle);
	if (part != 0)
		LocalFree(part);
	if (added)
		file->parts.count--;
no_file:
	XcspDeleteSignature(signature);
	return 0;
}

extern "C" int __stdcall XcsCreateSignatureFile(const char *path, const char *folder)
{
	XcspFreeEverything();
	dword length = strlen(folder);
	if (length == 0)
		return 0;
	data_466d54 = CreateFileA(path, GENERIC_READ_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
	return data_466d54 != NO_FILE;
}

extern "C" int __stdcall XcsSetSignatureFileInformationEx(dword title_id, dword second, dword third, dword fourth, dword flags, const void *information, dword size)
{
	data_563580.information[0] = title_id;
	data_563580.information[1] = second;
	data_563580.information[2] = third;
	data_563580.information[3] = fourth;
	data_563580.flags = flags;
	data_563580.sections[0].size = size;
	void *copy = LocalAlloc(0, size);
	data_563580.sections[0].offset = (dword)copy;
	if (copy == 0)
		return 0;
	memcpy(copy, information, size);
	return 1;
}

int __stdcall XcspFixSignatureIndices()
{
	dword low = 0;
	dword high = data_4848c0;
	for (dword i = 0; i < data_563620.count; i++)
	{
		s_signature *signature = (s_signature *)data_563620.entries[i];
		if (signature != 0 && signature->references <= 1)
		{
			dword *place = signature->flags & SIGNATURE_MADE_HERE ? &high : &low;
			while (*place < data_5637d0.count && data_5637d0.entries[*place] != 0)
				(*place)++;
			if (high < low)
				return 0;
			dword index = *place;
			if (!XcspGrowTable(&data_5637d0, index + 1))
				return 0;
			signature->index = index;
			data_5637d0.entries[index] = signature;
			signature->references++;
			if (high < data_466d50)
				data_466d50 = high;
			*place = index + 1;
		}
	}
	return 1;
}

byte *__stdcall XcspFillFileTableEntry(dword index, dword offset, s_tree_entry *entry)
{
	s_file *file = (s_file *)data_563610.entries[index];
	file->offset = offset;
	entry->size = file->size;
	entry->part_count = (word)file->parts.count;
	entry->name_length = (word)file->name_length;
	memcpy((byte *)entry->parts + entry->part_count * 10, file->name, file->name_length);
	for (dword i = 0; i < file->parts.count; i++)
	{
		s_part *part = (s_part *)file->parts.entries[i];
		if (part->index < 0)
			part->index = ((s_signature *)data_563620.entries[-1 - part->index])->index;
		entry->parts[i].offset = part->offset;
		entry->parts[i].size = part->size;
		((word *)&entry->parts[entry->part_count])[i] = (word)part->index;
	}
	return (byte *)entry + file->entry_size;
}

word __stdcall XcspBuildFileTree(byte *tree, dword first, dword end)
{
	if (first >= end)
		return 0;
	dword middle = (first + end) >> 1;
	s_file *file = (s_file *)data_563610.entries[middle];
	s_tree_entry *entry = (s_tree_entry *)(file->offset + tree);
	entry->left = XcspBuildFileTree(tree, first, middle);
	entry->right = XcspBuildFileTree(tree, middle + 1, end);
	return (word)file->offset;
}

void __stdcall XcspComputeSectionDigest(s_section *section, const void *data)
{
	byte context[0x74];
	function_2d6f90(context);
	function_2d6f8a(context, data, section->size);
	function_2d6f84(context, section->hash);
}

int __stdcall XcspWriteFileSection(s_section *section, const void *data)
{
	s_section head;
	dword written;
	dword with_signature = 0;
	if (section == 0)
	{
		with_signature = data_563580.flags >> 31;
		section = &head;
		head.size = data_563580.size;
		head.offset = 0;
		data = &data_563580;
		if (with_signature)
		{
			data_563580.sections[2].offset = data_563580.size;
			data_563580.sections[2].size = sizeof(s_head_signature);
			memset(data_563580.sections[2].hash, 0, sizeof(data_563580.sections[2].hash));
			data_563580.sections[0].offset += sizeof(s_head_signature);
			data_563580.sections[1].offset += sizeof(s_head_signature);
		}
		else
			memset(&data_563580.sections[2], 0, sizeof(s_head_signature));
	}
	if (SetFilePointer(data_466d54, section->offset, 0, 0) != 0xffffffff
		&& WriteFile(data_466d54, data, section->size, &written, 0)
		&& written == section->size)
	{
		int result = 1;
		if (with_signature)
		{
			data_563640.size = sizeof(s_head_signature);
			data_563640.version = 1;
			data_563640.unknown_8 = 0;
			data_563640.unknown_4 = 0;
			void *signature = XCalculateSignatureBegin(SIGN_WITH_LOGON_KEY);
			if (signature == (void *)-1)
				return 0;
			XCalculateSignatureUpdate(signature, data_563580.information, data_563580.size - 0x24);
			XCalculateSignatureUpdate(signature, &data_563640, 0xc);
			XCalculateSignatureEnd(signature, data_563640.signature);
			result = WriteFile(data_466d54, &data_563640, sizeof(data_563640), &written, 0) && written == sizeof(data_563640);
		}
		return result;
	}
	return 0;
}

extern "C" int __stdcall XcsWriteSignatureFile()
{
	if (!XcspFixSignatureIndices())
		return 0;
	dword i;
	dword start = (data_5637d0.count - data_466d50) * HASH_SIZE + 0xc;
	for (i = 0; i < data_466d50; i++)
	{
		s_signature *signature = (s_signature *)data_5637d0.entries[i];
		start += sizeof(s_row);
		if (signature != 0)
			start += signature->size;
	}
	start = (start + 3) & ~3;
	dword total = 0;
	for (i = 0; i < data_563610.count; i++)
	{
		if ((word)total != total)
		{
			SetLastError(ERROR_OTHER);
			return 0;
		}
		s_file *file = (s_file *)data_563610.entries[i];
		file->entry_size = (file->name_length + file->parts.count * 10 + 0xf) & ~3;
		total += file->entry_size;
	}
	total += start;
	s_body *body = (s_body *)LocalAlloc(MEMORY_ZEROED, total);
	if (body == 0)
		return 0;
	body->row_count = data_466d50;
	body->plain_count = data_5637d0.count - data_466d50;
	body->tree = start;
	byte *to = body->data;
	for (i = data_466d50; i < data_5637d0.count; i++)
	{
		s_signature *signature = (s_signature *)data_5637d0.entries[i];
		if (signature != 0)
		{
			memcpy(to, signature->hash, signature->size);
			to += HASH_SIZE;
		}
	}
	dword offset = data_466d50 * sizeof(s_row);
	byte *rows = body->data + body->plain_count * HASH_SIZE;
	for (i = 0; i < data_466d50; i++)
	{
		s_signature *signature = (s_signature *)data_5637d0.entries[i];
		if (signature != 0)
		{
			((s_row *)(body->data + body->plain_count * HASH_SIZE))[i].size = signature->size;
			((s_row *)(body->data + body->plain_count * HASH_SIZE))[i].offset = offset;
			memcpy(rows + offset, signature->hash, signature->size);
			offset += signature->size;
		}
	}
	qsort(data_563610.entries, data_563610.count, sizeof(void *), XcspCompareFiles);
	dword middle = data_563610.count >> 1;
	byte *tree = (byte *)body + start;
	byte *next = XcspFillFileTableEntry(middle, 0, (s_tree_entry *)tree);
	for (i = 0; i < data_563610.count; i++)
		if (i != middle)
			next = XcspFillFileTableEntry(i, next - tree, (s_tree_entry *)next);
	((s_tree_entry *)tree)->left = XcspBuildFileTree(tree, 0, middle);
	((s_tree_entry *)tree)->right = XcspBuildFileTree(tree, middle + 1, data_563610.count);
	data_563580.size = sizeof(s_file_head);
	data_563580.magic = 'FSCX';
	data_563580.version = 1;
	void *information = (void *)data_563580.sections[0].offset;
	data_563580.sections[0].offset = sizeof(s_file_head);
	XcspComputeSectionDigest(&data_563580.sections[0], information);
	data_563580.sections[1].offset = (data_563580.sections[0].offset + data_563580.sections[0].size + 0x1f) & ~0x1f;
	data_563580.sections[1].size = total;
	XcspComputeSectionDigest(&data_563580.sections[1], body);
	int result = 0;
	if (XcspWriteFileSection(0, 0)
		&& XcspWriteFileSection(&data_563580.sections[0], information)
		&& XcspWriteFileSection(&data_563580.sections[1], body))
		result = 1;
	else
	{
		SetFilePointer(data_466d54, 0, 0, 0);
		SetEndOfFile(data_466d54);
	}
	CloseHandle(data_466d54);
	data_466d54 = NO_FILE;
	data_563580.sections[0].offset = (dword)information;
	XcspFreeEverything();
	return result;
}
