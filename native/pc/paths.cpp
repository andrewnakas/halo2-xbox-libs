// Which path of the PC a path of the console stands for. Begin with find_place.
//
// A path of the console begins with a partition, `\Device\Harddisk0\partition1\data of titles\12340064\notes.txt`, or with a drive letter, `\??\T:\notes.txt`.
// A drive letter is a link: a name that stands for another path, here for `\Device\Harddisk0\partition1\data of titles\12340064`, with the number of the
// program at its end (program_start.cpp). On the PC each partition has a folder in the one that the program was started with:
//
//   cdrom0        \Device\CdRom0, the disc: drive D:. Nothing can be written there
//   partition1    \Device\Harddisk0\partition1, what titles keep: `data of titles\number` is drive T:, `saved games\number` drive U:. On the console these two
//                 folders have other names
//   partition2    what belongs to the console itself, such as its menu
//   partition3    and two more: for temporary files
//
// Without anything behind its name a partition is not its root folder but its bytes. These are in files such as `partition0.bytes`; partition 0 is the whole
// disk, where the settings of the network are.
//
// The names in a path are taken as they are. A name that would mean more to the PC, such as `..`, or one with a `/`, is refused. So no path leads out of the
// folder, unless whoever owns the PC has put a link there.
#include "parts.h"

struct s_link { LIST_ENTRY all; char name[k_path_size], target[k_path_size]; };
static LIST_ENTRY g_links = { &g_links, &g_links };
static char g_folder[k_path_size];                      // of the PC, with all drives
const dword k_most_links = 8;                           // in one path: a link can lead to another, but not in a circle

static const char k_devices[] = "\\Device\\", k_disk[] = "Harddisk0\\", k_letters[] = "\\??\\";

static bool begins_with(const char *text, const char *begin) { return strncasecmp(text, begin, strlen(begin)) == 0; }

// Makes a text with a 0 at its end of a counted string. Returns false if it is too long.
static bool copy_name(char *to, const ANSI_STRING *name)
{
	if (name->Length >= k_path_size)
		return false;
	memcpy(to, name->Buffer, name->Length);
	to[name->Length] = 0;
	return true;
}

// ---- links

static s_link *find_link(const char *name)
{
	for (LIST_ENTRY *entry = g_links.Flink; entry != &g_links; entry = entry->Flink)
		if (strcasecmp(CONTAINING_RECORD(entry, s_link, all)->name, name) == 0)
			return CONTAINING_RECORD(entry, s_link, all);
	return 0;
}

// Puts what a drive letter stands for in its place, as long as the path begins with one: a link can lead to another.
static NTSTATUS follow_links(char *path)
{
	const dword k_letter = sizeof("\\??\\T:") - 1;       // characters
	char name[k_letter + 1], rest[k_path_size];

	for (dword i = 0; i < k_most_links && begins_with(path, k_letters) && strlen(path) >= k_letter; i++)
	{
		memcpy(name, path, k_letter);
		name[k_letter] = 0;
		const s_link *link = find_link(name);
		if (link == 0)
			return STATUS_OBJECT_PATH_NOT_FOUND;
		strcpy(rest, path + k_letter);
		if (snprintf(path, k_path_size, "%s%s", link->target, rest) >= (int)k_path_size)
			return STATUS_OBJECT_NAME_INVALID;
	}
	return STATUS_SUCCESS;
}

extern "C"
{
	// Makes a name, such as `\??\T:`, stand for a path. Fails if it stands for one already.
	NTSTATUS NTAPI IoCreateSymbolicLink(POBJECT_STRING name, POBJECT_STRING target)
	{
		s_link *link = (s_link *)calloc(1, sizeof(*link));
		if (!copy_name(link->name, name) || !copy_name(link->target, target) || find_link(link->name) != 0)
		{
			free(link);
			return STATUS_OBJECT_NAME_COLLISION;
		}
		dword length = strlen(link->target);
		if (length != 0 && link->target[length - 1] == '\\')
			link->target[length - 1] = 0;
		InsertTailList(&g_links, &link->all)
		return STATUS_SUCCESS;
	}

	// Takes such a name away.
	NTSTATUS NTAPI IoDeleteSymbolicLink(POBJECT_STRING name)
	{
		char text[k_path_size];
		s_link *link = copy_name(text, name) ? find_link(text) : 0;
		if (link == 0)
			return STATUS_OBJECT_NAME_NOT_FOUND;
		RemoveEntryList(&link->all)
		free(link);
		return STATUS_SUCCESS;
	}
}

struct s_open_link { DISPATCHER_HEADER header; char target[k_path_size]; };       // what a handle for a link stands for

// The whole path of the console that a record names, with drive letters.
static NTSTATUS full_path(const OBJECT_ATTRIBUTES *attributes, char *path)
{
	const HANDLE root = attributes->RootDirectory;
	const char *folder = root == 0 ? "" : root == ObDosDevicesDirectory() ? k_letters : place_behind(root) != 0 ? place_behind(root)->console_path : 0;
	char name[k_path_size];

	if (folder == 0)
		return STATUS_INVALID_HANDLE;
	if (!copy_name(name, attributes->ObjectName))
		return STATUS_OBJECT_NAME_INVALID;
	const char *between = root == 0 || folder[strlen(folder) - 1] == '\\' ? "" : "\\";
	return snprintf(path, k_path_size, "%s%s%s", folder, between, name) < (int)k_path_size ? STATUS_SUCCESS : STATUS_OBJECT_NAME_INVALID;
}

extern "C"
{
	// Opens such a name, to ask what it stands for.
	NTSTATUS NTAPI NtOpenSymbolicLinkObject(PHANDLE handle, POBJECT_ATTRIBUTES attributes)
	{
		char name[k_path_size];
		NTSTATUS status = full_path(attributes, name);
		const s_link *link = NT_SUCCESS(status) ? find_link(name) : 0;
		if (link == 0)
			return NT_SUCCESS(status) ? (NTSTATUS)STATUS_OBJECT_NAME_NOT_FOUND : status;
		s_open_link *opened = (s_open_link *)object_make(_kind_link, NotificationEvent, 1, sizeof(s_open_link));
		strcpy(opened->target, link->target);
		return give_handle(opened, handle);
	}

	// Tells what the name stands for. `length`, which may be 0, gets how many characters that has.
	NTSTATUS NTAPI NtQuerySymbolicLinkObject(HANDLE handle, POBJECT_STRING target, PULONG length)
	{
		const s_open_link *opened = (const s_open_link *)object_behind(handle, _kind_link);
		if (opened == 0)
			return STATUS_INVALID_HANDLE;
		const dword size = strlen(opened->target);
		if (size > target->MaximumLength)
			return STATUS_BUFFER_TOO_SMALL;
		memcpy(target->Buffer, opened->target, size);
		target->Length = (USHORT)size;
		if (length != 0)
			*length = size;
		return STATUS_SUCCESS;
	}
}

// ---- from the console to the PC

// Whether the PC takes a name for no more than a name.
static bool is_plain_name(const char *name)
{
	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || name[strcspn(name, "\"*/:<>?|")] != 0)
		return false;
	for (; *name != 0; name++)
		if ((byte)*name < ' ')
			return false;
	return true;
}

// Adds a name to a path of the PC, which has to be shorter than k_path_size.
static bool add_name(char *path, const char *name)
{
	const dword length = strlen(path);
	return snprintf(path + length, k_path_size - length, "/%s", name) < (int)(k_path_size - length);
}

// Takes the next name out of a path of the console. Returns false at the end.
static bool next_name(const char **path, char *name)
{
	while (**path == '\\')
		++*path;
	const dword length = strcspn(*path, "\\");
	memcpy(name, *path, length);
	name[length] = 0;
	*path += length;
	return length != 0;
}

// Begins a path of the PC with the folder of a partition. `rest` is what stands behind `\Device\`, and goes on to what stands behind the name of the partition.
static bool begin_with_partition(const char **rest, char *path)
{
	char name[k_path_size];

	if (begins_with(*rest, k_disk))
		*rest += strlen(k_disk);
	if (!next_name(rest, name) || !is_plain_name(name))
		return false;
	for (char *at = name; *at != 0; at++)
		*at = (char)tolower((byte)*at);
	strcpy(path, g_folder);
	return add_name(path, name);
}

bool partition_folder(const char *partition, char *path)
{
	const char *rest = partition + strlen(k_devices);
	return begins_with(partition, k_devices) && begin_with_partition(&rest, path);
}

bool partition_file(const char *partition, char *path)
{
	return partition_folder(partition, path) && strlen(path) + sizeof(".bytes") <= k_path_size && strcat(path, ".bytes") != 0;
}

// Finds where a path of the console leads. The last name need not be there, all others have to. Returns the status with which opening it fails, or 0.
NTSTATUS find_place(const OBJECT_ATTRIBUTES *attributes, s_place *place)
{
	char name[k_path_size];
	s_entry entry;

	memset(place, 0, sizeof(*place));
	NTSTATUS status = full_path(attributes, place->console_path);
	if (NT_SUCCESS(status))
		status = follow_links(place->console_path);
	if (!NT_SUCCESS(status))
		return status;
	const char *rest = place->console_path + strlen(k_devices);
	if (!begins_with(place->console_path, k_devices) || !begin_with_partition(&rest, place->path))
		return STATUS_OBJECT_PATH_NOT_FOUND;
	place->is_disc = begins_with(place->console_path + strlen(k_devices), "CdRom0");
	if (*rest == 0)
	{
		place->is_partition = true;
		return partition_file(place->console_path, place->path) ? STATUS_SUCCESS : STATUS_OBJECT_NAME_INVALID;
	}
	while (next_name(&rest, name))
	{
		if (!system_look(place->path, &entry) || !(entry.attributes & FILE_ATTRIBUTE_DIRECTORY))
			return STATUS_OBJECT_PATH_NOT_FOUND;        // what stands in front of this name is no folder
		if (!is_plain_name(name))
			return STATUS_OBJECT_NAME_INVALID;
		system_find_name(place->path, name);
		if (!add_name(place->path, name))
			return STATUS_OBJECT_NAME_INVALID;
	}
	// a partition that this console does not have
	return strrchr(place->path, '/') == place->path + strlen(g_folder) && !system_look(place->path, &entry) ? STATUS_OBJECT_PATH_NOT_FOUND : STATUS_SUCCESS;
}

// Makes the folders that are missing, as they are on a new console.
bool drives_start(const char *folder)
{
	static const char *const k_folders[] = { "", "/cdrom0", "/partition1", "/partition1/data of titles", "/partition1/saved games", "/partition2", "/partition3", "/partition4",
		"/partition5" };
	s_entry entry;

	system_whole_path(folder, g_folder, sizeof(g_folder));
	for (char *at = g_folder; *at != 0; at++)
		*at = *at == '\\' ? '/' : *at;                  // Windows takes both
	const dword length = strlen(g_folder);
	if (length > 1 && g_folder[length - 1] == '/')
		g_folder[length - 1] = 0;
	for (const char *name : k_folders)
	{
		char path[k_path_size + 32];
		snprintf(path, sizeof(path), "%s%s", g_folder, name);
		if (!system_look(path, &entry) && system_folder_make(path) != _answer_good)
			return false;
	}
	return true;
}
