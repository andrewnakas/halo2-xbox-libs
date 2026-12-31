// Fills the variables of the libraries in from the executable of the game. Begin with values_read, at the end; values.h says how a library lists its variables.
//
// The executable begins with a header, whose form is public. In it are the letters XBEH, the address at which it lies in memory, and a table of its
// sections: where each one lies in memory, and where in the file. The rest of the program looks at nothing else in the header.
#include "values.h"

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error The numbers are copied as they are, with the lowest byte first.
#endif

enum
{
	k_header_size = 0x178,             // as much of the header as is read
	k_at_base = 0x104,                 // where in it: the address of the header in memory
	k_at_section_count = 0x11c,
	k_at_sections = 0x120,             // the address of the table
	k_base = 0x10000,                  // every game lies there
	k_most_sections = 64,
	k_room_for_texts = 0x4000,         // bytes, for all texts together
};

typedef struct s_section               // 0x38 bytes: as the file has it
{
	unsigned int flags;
	unsigned int address, size;        // in memory
	unsigned int place, size_in_file;  // what is missing in the file is 0 in memory
	unsigned int others[9];
} s_section;
_Static_assert(sizeof(s_section) == 0x38, "s_section");

// The executable that the sources of this project are from is known by the addresses at which some of its sections begin. Each is that of a function in
// config/functions.csv: the first one of the sound library, the music decoder, the online library, the network, the films and the devices.
static const unsigned int k_known_sections[] = { 0x379c60, 0x3873a0, 0x3a0620, 0x3ccfe0, 0x3e0400, 0x4086c0 };

static s_value *g_values;                          // all lines, the last one first
static int g_values_count;                         // of these the ones that are to be read
static int g_values_are_there;
static FILE *g_executable;
static s_section g_sections[k_most_sections];
static unsigned int g_section_count;
static char g_texts[k_room_for_texts];
static unsigned int g_texts_size;
static char g_what_is_wrong[600];

void values_note(s_value *value)
{
	value->next = g_values;
	g_values = value;
	g_values_count += value->form == NULL || *value->form != 0;
}

const s_value *values_first(void)
{
	return g_values;
}

// Keeps a sentence for the caller of values_read: `name`, which is a path or a variable, and what is wrong with it. Returns 0, for a function that failed.
static int fail(const char *name, const char *what)
{
	snprintf(g_what_is_wrong, sizeof(g_what_is_wrong), "%s: %s", name, what);
	return 0;
}

// Reads bytes from a place in the file. Returns 0 if it does not have them.
static int read_at(unsigned int place, void *to, unsigned int size)
{
	return place <= INT_MAX && fseek(g_executable, place, SEEK_SET) == 0 && fread(to, 1, size, g_executable) == size;
}

// Reads bytes that lie at an address when the game runs. Returns 0 if no section has them all, or if the file does not have them.
static int read_memory(unsigned int address, void *to, unsigned int size)
{
	for (unsigned int i = 0; i < g_section_count; i++)
	{
		const s_section *section = &g_sections[i];
		if (address >= section->address && address - section->address < section->size_in_file)
			return size <= section->size_in_file - (address - section->address) && read_at(section->place + (address - section->address), to, size);
	}
	return 0;
}

// Copies the text at an address into g_texts. Returns the copy, or null if there is no text or no room for it.
static char *read_text(unsigned int address)
{
	char *text = &g_texts[g_texts_size];

	do
	{
		if (g_texts_size == k_room_for_texts || !read_memory(address++, &g_texts[g_texts_size], 1))
			return NULL;
	} while (g_texts[g_texts_size++] != 0);
	return text;
}

// Reads the table of the sections. Returns 0 with a sentence if the file is something else than the executable that the sources are from.
static int read_sections(const char *path)
{
	unsigned char header[k_header_size];
	unsigned int base, sections;

	if (!read_at(0, header, sizeof(header)) || memcmp(header, "XBEH", 4) != 0)
		return fail(path, "this is not the executable of a game for the console. It has to be the file default.xbe from your own copy of the game.");
	memcpy(&base, header + k_at_base, 4);
	memcpy(&g_section_count, header + k_at_section_count, 4);
	memcpy(&sections, header + k_at_sections, 4);
	if (base != k_base || sections < base || g_section_count == 0 || g_section_count > k_most_sections)
		return fail(path, "this is the executable of another game.");
	if (!read_at(sections - base, g_sections, g_section_count * sizeof(s_section)))
		return fail(path, "this file is not complete.");
	for (unsigned int known = 0; known < sizeof(k_known_sections) / sizeof(k_known_sections[0]); known++)
	{
		unsigned int i = 0;
		while (i < g_section_count && g_sections[i].address != k_known_sections[known])
			i++;
		if (i == g_section_count)
			return fail(path, "this is the executable of another game, or of another edition of this one. The libraries need the one that README.md names.");
	}
	return 1;
}

// Returns the next multiple of `size`.
static unsigned int round_up(unsigned int number, unsigned int size)
{
	return (number + size - 1) / size * size;
}

// Fills one variable in. A member lies at a multiple of its own size, there as here, if the records are not packed. Returns 0 with a sentence if the line is
// wrong or the file not complete.
static int read_value(const s_value *value)
{
	const char *missing = "the executable does not have it where its line says, or is not complete.";
	unsigned int from = value->address;

	if (value->form == NULL)
		return read_memory(from, value->variable, value->count * value->size) || fail(value->name, missing);
	if (*value->form == 0)
		return 1;
	for (unsigned int i = 0; i < value->count; i++)
	{
		char *record = (char *)value->variable + i * value->size;
		unsigned int at = 0, largest = 1, largest_here = 1;
		const int packed = *value->form == 'p';
		for (const char *kind = value->form + packed; *kind != 0; kind++)
		{
			unsigned int size = *kind == 'b' ? 1 : *kind == 'w' ? 2 : 4;
			unsigned int size_here = *kind == 'a' || *kind == 't' ? sizeof(void *) : size;
			from = packed ? from : round_up(from, size);
			at = packed ? at : round_up(at, size_here);
			if (at + size_here > value->size)
				return fail(value->name, "its line has another form than its records.");
			if (*kind == 't')
			{
				unsigned int address;
				if (!read_memory(from, &address, 4))
					return fail(value->name, missing);
				char *text = address == 0 ? NULL : read_text(address);
				if (address != 0 && text == NULL)
					return fail(value->name, "it has an address in it that is not that of a text.");
				memcpy(record + at, &text, sizeof(text));
			}
			else if (*kind != 'a' && !read_memory(from, record + at, size))
				return fail(value->name, missing);
			from += size;
			at += size_here;
			largest = size > largest ? size : largest;
			largest_here = size_here > largest_here ? size_here : largest_here;
		}
		from = packed ? from : round_up(from, largest);
		if ((packed ? at : round_up(at, largest_here)) != value->size)
			return fail(value->name, "its line has another form than its records.");
	}
	return 1;
}

const char *values_read(const char *path)
{
	int good;

	if (g_values_count == 0 || g_values_are_there)
		return NULL;
	if (path == NULL)
		path = getenv("RETAIL_XBE");
	if (path == NULL || *path == 0)
		return "This program takes numbers from your own copy of the game: the variable RETAIL_XBE of the environment has to say where its default.xbe is.";
	g_executable = fopen(path, "rb");
	if (g_executable == NULL)
	{
		fail(path, "this file is not there, or may not be read. It has to be the default.xbe from your own copy of the game.");
		return g_what_is_wrong;
	}
	setvbuf(g_executable, NULL, _IONBF, 0);        // so each value goes straight into its variable, and no copy of it is left
	g_texts_size = 0;
	good = read_sections(path);
	for (const s_value *value = g_values; good && value != NULL; value = value->next)
		good = read_value(value);
	fclose(g_executable);
	g_values_are_there = good;
	return good ? NULL : g_what_is_wrong;
}

void values_need(void)
{
	const char *wrong = values_read(NULL);

	if (wrong != NULL)
	{
		fprintf(stderr, "%s\n", wrong);
		exit(2);
	}
}
