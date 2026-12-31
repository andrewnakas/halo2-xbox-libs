// Fills the variables of the libraries in from the executable of the game. Begin with values_read, at the end; values.h says how a library lists its variables.
//
// The executable begins with a header, whose form is public. In it are the letters XBEH, the address at which it lies in memory, and a table of its
// sections: where each one lies in memory, and where in the file. Nothing here looks at anything else in the header.
//
// Anybody may have made the file. So each place is looked up in the table, and has to be in the file, before anything is read from there.
#include "values.h"
#include "open_executable.h"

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

static const char k_damaged[] = "%s is damaged, because it does not have all of %s: copy it from your own copy of the game once more.";

static s_value *g_values;                          // all lines, the last one first
static int g_values_to_read;                       // how many of these are not calculated
static int g_values_are_there;
static FILE *g_executable;
static char g_path[k_path_room];                   // of the executable, for the sentences
static s_section g_sections[k_most_sections];
static unsigned int g_section_count;
static char g_texts[k_room_for_texts];
static unsigned int g_texts_size;
static char g_what_is_wrong[k_path_room + 300];

void values_add(s_value *value)
{
	value->next = g_values;
	g_values = value;
	g_values_to_read += !value->is_calculated;
}

const s_value *values_first(void)
{
	return g_values;
}

// Keeps a sentence for the caller of values_read: with %s for the path of the file, and perhaps a second %s for the name of a variable. Returns 0, for a function
// that failed.
static int fail(const char *sentence, const char *variable)
{
	snprintf(g_what_is_wrong, sizeof(g_what_is_wrong), sentence, g_path, variable);
	return 0;
}

// ---- the file

// Reads bytes from a place in the file. Returns 0 if it does not have them.
static int read_at(unsigned int place, void *to, unsigned int size)
{
	return place <= INT_MAX && fseek(g_executable, place, SEEK_SET) == 0 && fread(to, 1, size, g_executable) == size;
}

// Tells whether the file goes on up to the end of a section.
static int has_section(const s_section *section)
{
	const unsigned int end = section->place + section->size_in_file;
	char last;

	return section->size_in_file == 0 || end > section->place && read_at(end - 1, &last, 1);
}

// Tells whether a section begins at this address.
static int section_begins_at(unsigned int address)
{
	for (unsigned int i = 0; i < g_section_count; i++)
		if (g_sections[i].address == address)
			return 1;
	return 0;
}

// Reads the table of the sections. Returns 0 with a sentence if the file is something else than the executable that the sources are from, or a part of it.
static int read_sections(void)
{
	const char *not_complete = "%s is not complete: copy it from your own copy of the game once more.";
	const char *another = "%s is the executable of another game, or of another edition of this one: the one that fits has the SHA-256 that README.md names.";
	unsigned char header[k_header_size];
	unsigned int base, sections;

	if (!read_at(0, header, 4) || memcmp(header, "XBEH", 4) != 0)
		return fail("%s is not the executable of a game for the console: name the file default.xbe from your own copy of the game, and take it out of the "
			"image of the disc first if it is still in one.", "");
	if (!read_at(0, header, sizeof(header)))
		return fail(not_complete, "");
	memcpy(&base, header + k_at_base, 4);
	memcpy(&g_section_count, header + k_at_section_count, 4);
	memcpy(&sections, header + k_at_sections, 4);
	if (base != k_base || sections < base || g_section_count == 0 || g_section_count > k_most_sections)
		return fail(another, "");
	if (!read_at(sections - base, g_sections, g_section_count * sizeof(s_section)))
		return fail(not_complete, "");
	for (unsigned int i = 0; i < sizeof(k_known_sections) / sizeof(k_known_sections[0]); i++)
		if (!section_begins_at(k_known_sections[i]))
			return fail(another, "");
	for (unsigned int i = 0; i < g_section_count; i++)
		if (!has_section(&g_sections[i]))
			return fail(not_complete, "");
	return 1;
}

// Reads bytes that lie at an address when the game runs. Returns 0 if no section has them all.
static int read_memory(unsigned int address, void *to, unsigned int size)
{
	for (unsigned int i = 0; i < g_section_count; i++)
	{
		const s_section *section = &g_sections[i];
		const unsigned int before = address - section->address;              // bytes of the section in front of these
		if (address >= section->address && before < section->size_in_file)
			return size <= section->size_in_file - before && read_at(section->place + before, to, size);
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

// ---- the variables

// Returns the next multiple of `size`.
static unsigned int round_up(unsigned int number, unsigned int size)
{
	return (number + size - 1) / size * size;
}

// Reads a member of a record, by its letter in the form: from an address of the executable to its place here. Returns 0 if the executable does not have it.
static int read_member(char kind, unsigned int from, char *to, unsigned int size)
{
	unsigned int address;
	char *text = NULL;

	if (kind == 'a')
		return 1;
	if (kind != 't')
		return read_memory(from, to, size);
	if (!read_memory(from, &address, 4) || address != 0 && (text = read_text(address)) == NULL)
		return 0;
	memcpy(to, &text, sizeof(text));                   // null for the address 0
	return 1;
}

// Fills the records of a variable in, one member after the other. If they are not packed, a member lies at a multiple of its own size, and the next record at
// one of its largest member: there with addresses of 4 bytes, here with those of this processor. Returns 0 with a sentence if that is not possible.
static int read_records(const s_value *value)
{
	const char *other_form = "%s cannot be read: the line of %s in the list of its library has another form than its records.";
	const int is_packed = *value->form == 'p';
	unsigned int from = value->address;

	for (unsigned int i = 0; i < value->count; i++)
	{
		char *record = (char *)value->variable + i * value->size;
		unsigned int to = 0, largest = 1, largest_here = 1;

		for (const char *kind = value->form + is_packed; *kind != 0; kind++)
		{
			const unsigned int size = *kind == 'b' ? 1 : *kind == 'w' ? 2 : 4;
			const unsigned int size_here = *kind == 'a' || *kind == 't' ? sizeof(void *) : size;

			from = is_packed ? from : round_up(from, size);
			to = is_packed ? to : round_up(to, size_here);
			if (to + size_here > value->size)
				return fail(other_form, value->name);
			if (!read_member(*kind, from, record + to, size))
				return fail(k_damaged, value->name);
			from += size;
			to += size_here;
			largest = size > largest ? size : largest;
			largest_here = size_here > largest_here ? size_here : largest_here;
		}
		from = is_packed ? from : round_up(from, largest);
		to = is_packed ? to : round_up(to, largest_here);
		if (to != value->size)
			return fail(other_form, value->name);
	}
	return 1;
}

// Fills one variable in. Returns 0 with a sentence if that is not possible.
static int read_value(const s_value *value)
{
	if (value->is_calculated)
		return 1;
	if (value->form != NULL)
		return read_records(value);
	return read_memory(value->address, value->variable, value->count * value->size)
		|| fail(k_damaged, value->name);
}

// ---- for a program

// Opens the executable and reads its table of sections. Returns null, or the sentence of values_read. The caller closes the file if there is one.
static const char *open_and_look(const char *path)
{
	switch (open_executable(path, &g_executable, g_path))
	{
	case _opening_good:
		setvbuf(g_executable, NULL, _IONBF, 0);        // so each value goes straight into its variable, and no copy of it is left
		return read_sections() ? NULL : g_what_is_wrong;
	case _opening_unnamed:
		return "This program takes numbers from your own copy of the game: set the variable RETAIL_XBE of the environment to the path of its file default.xbe.";
	case _opening_folder:
		fail("%s is a folder: name the file default.xbe in it.", "");
		break;
	case _opening_forbidden:
		fail("%s may not be read: give yourself the right to read it.", "");
		break;
	case _opening_missing:
		fail("There is no file %s: name the file default.xbe from your own copy of the game.", "");
	}
	return g_what_is_wrong;
}

static void close_executable(void)
{
	if (g_executable != NULL)
		fclose(g_executable);
	g_executable = NULL;
}

const char *values_check_executable(const char *path)
{
	const char *wrong = open_and_look(path);

	close_executable();
	return wrong;
}

const char *values_read(const char *path)
{
	const char *wrong;

	if (g_values_to_read == 0 || g_values_are_there)
		return NULL;
	wrong = open_and_look(path);
	g_texts_size = 0;
	for (const s_value *value = g_values; wrong == NULL && value != NULL; value = value->next)
		if (!read_value(value))
			wrong = g_what_is_wrong;
	close_executable();
	g_values_are_there = wrong == NULL;
	return wrong;
}

void values_read_or_end(void)
{
	const char *wrong = values_read(NULL);

	if (wrong != NULL)
	{
		fprintf(stderr, "%s\n", wrong);
		exit(2);
	}
}
