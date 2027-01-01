// Online library: folders of downloaded content: their paths (online_content_get_folder, online_content_get_path), the room on the disk, and
// the server's list of servers for a package (package_read_server_list), with which the installation in package.cpp begins. Between them
// a small helper that sets the size of a file.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern "C"
{
	int __stdcall XGetContentInstallLocationFromIDs(dword title_id, qword offering, char *path);
}

#define k_new_folder_clusters 20           // are added for a package that is not on the disk yet

// The places of online_content_get_folder besides k_place_given, by the path that they stand for. Drives: t: storage of the title, u: storage
// of the user, d: the disc of the title, y: the partition of the dashboard, z: the utility drive; f: is not used elsewhere. In the folder $c
// lies downloaded content, in $u an update of a title
#define k_place_t_content  0               // t:\$c\<package>
#define k_place_u_content  1               // u:\$c\<package>
#define k_place_d_content  2               // d:\$c\<title>\<package>
#define k_place_t_update   3               // t:\$u
#define k_place_y_4        4               // y: for this one, the next and k_place_y_8; why there are three is not visible here
#define k_place_y_5        5
#define k_place_z_t        6               // z:\$t
#define k_place_z_update   7               // z:\$u
#define k_place_y_8        8
#define k_place_d          9               // d:
#define k_place_f_update   10              // f:\$u
#define k_place_f_content  11              // f:\$c\<package>

#pragma pack(push, 4)
struct s_mirror_list              // the answer to a question for servers
{
	word unknown_0;               // nothing here looks at it
	word count;                   // 0x2
	dword size;                   // 0x4: of the package
	dword needed;                 // 0x8: room on the disk, in clusters
	dword folder_id;              // 0xc
	byte key[16];                 // 0x10
	byte public_key[0x11c];       // 0x20
	s_mirror first;               // 0x13c: more follow, each as long as its text
};
CHECK_SIZE(s_mirror_list, 0x334);
#pragma pack(pop)

#define k_mirrors_offset 0x13c             // of s_mirror_list.first
#define k_mirror_head_size 4               // of s_mirror, in front of the text
#define k_most_mirrors 16                  // the others are not looked at

// Writes a path that is always the same, for online_content_get_folder; goes to too_small if there is too little room.
#define PUT_PATH(path) \
	length = sizeof(path) - 1; \
	if (*size <= length) \
		goto too_small; \
	lstrcpynA(out, path, *size); \
	*size = length

// The same for a path with numbers in it. `needed` is its length; for the first three such paths below the zero at the end counts, too.
// `print` is the call that writes it.
#define PRINT_PATH(needed, print) \
	length = needed; \
	if (*size <= length) \
		goto too_small; \
	printed = print; \
	if (printed < 0) \
		goto too_small; \
	*size = printed

// Writes the path of the folder of a package or of an update, chosen by a number for the place (s_package.place); this library itself uses only
// k_place_given. Of the drives in the paths t: and u: are the storage of the title and of the user, d: the disc. *size is the room in bytes,
// then the length of the path without its zero. If there is too little the result is k_e_insufficient_buffer and *size the length. As in the
// original too much room is asked for with the places 0, 1, 2, 4 and 5: the length is one too many there, and a buffer that is just large
// enough is refused; the library never uses these places. Else the result is 0, also for an unknown place, and then nothing is written and
// *size stays.
// @retail 0x3c7d1d
HRESULT __stdcall online_content_get_folder(dword title_id, qword id, const char *given, dword place, dword *size, char *out)
{
	dword length;
	int printed;
	switch (place)
	{
	case k_place_t_content:
	case k_place_u_content:
		// the drive 'd' never comes here
		PRINT_PATH(sizeof("t:\\$c\\0123456789abcdef\\"), online_print(out, *size, "%c:\\$c\\%016I64x\\",
			(char)(place == k_place_u_content ? 'u' : place == k_place_t_content ? 't' : 'd'), id));
		goto done;
	case k_place_d_content:
		PRINT_PATH(sizeof("d:\\$c\\01234567\\0123456789abcdef\\"), online_print(out, *size, "d:\\$c\\%08x\\%016I64x\\", title_id, id));
		goto done;
	case k_place_t_update:
		PUT_PATH("t:\\$u\\");
		break;
	case k_place_f_update:
		PUT_PATH("f:\\$u\\");
		break;
	case k_place_y_4:
	case k_place_y_5:
		PRINT_PATH(sizeof("y:\\"), online_print(out, *size, "y:\\"));
		goto done;
	case k_place_z_t:
		PUT_PATH("z:\\$t\\");
		break;
	case k_place_z_update:
		PUT_PATH("z:\\$u\\");
		break;
	case k_place_y_8:
		PUT_PATH("y:\\");
		break;
	case k_place_d:
		PUT_PATH("d:\\");
		break;
	case k_place_f_content:
		PRINT_PATH(sizeof("f:\\$c\\0123456789abcdef\\") - 1, online_print(out, *size, "f:\\$c\\%016I64x\\", id));
		goto done;
	case k_place_given:
		length = strlen(given);
		if (length >= *size)
			goto too_small;
		strcpy(out, given);
		*size = length;
		break;
	}
done:
	return 0;
too_small:
	*size = length;
	return k_e_insufficient_buffer;
}

// Writes the path of a file in the folder of a package or of an update, found as online_content_get_folder does. With k_place_given
// `folder` has to end with a backslash. *size is the room in bytes and becomes the length of the whole path without its zero, also if there
// is too little room (it can be one more then, as above). An unknown place gives k_e_insufficient_buffer, and then *size says nothing.
// @retail 0x3c7ef2
HRESULT __stdcall online_content_get_path(dword title_id, qword id, const char *folder, const char *name, dword place, dword *size, char *out)
{
	dword used = *size;
	dword length = strlen(name);
	HRESULT result = online_content_get_folder(title_id, id, folder, place, &used, out);
	if (SUCCEEDED(result))
	{
		*size -= used;
		if (*size <= length)
			result = k_e_insufficient_buffer;
		else
			lstrcpynA(out + used, name, *size);
	}
	*size = length + used;
	return result;
}

// Counts how many clusters a folder takes: one for itself and those of its files; with `deep` those of the folders in it, too, except those
// whose name begins with a point. Returns 0 if nothing is found in it or there is no such folder.
// @retail 0x3c7f64
dword __stdcall online_content_count_clusters(const char *path, dword cluster_size, long deep)
{
	char pattern[0x208];
	s_find_data found;
	dword count = 1;
	if (online_print(pattern, sizeof(pattern), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(pattern, &found);
	if (handle == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		if (!(found.attributes & k_file_is_folder))
			count += (found.size + cluster_size - 1) / cluster_size;
		else if (deep && found.name[0] != '.' && online_print(pattern, sizeof(pattern), "%s\\%s", path, found.name) > 0)
			count += online_content_count_clusters(pattern, cluster_size, 1);
	}
	while (FindNextFileA(handle, &found));
	CloseHandle(handle);
	return count;
}

// Checks whether the disk has room for a package of `needed` clusters. Counts the space occupied by an older version as free,
// except for the folder itself and the cache file. If online_content_count_clusters returns 0 there is no older version, or the search of
// its folder has failed; then k_new_folder_clusters are needed besides.
// Returns 0 if there is enough room or the free space is unknown. Returns k_e_disk_full if space runs short and writes the
// shortage in clusters to *missing if supplied. Returns the system error if it cannot get the package path.
// @retail 0x3c8036
HRESULT __stdcall online_content_check_space(dword title_id, qword id, dword needed, dword *missing)
{
	HRESULT result = 0;
	char path[MAX_PATH];
	s_file_attributes attributes;
	if (!XGetContentInstallLocationFromIDs(title_id, id, path))
		return LAST_ERROR();
	s_large total;
	qword space;
	dword used = online_content_count_clusters(path, CLUSTER_SIZE, 1);
	if (used > 0)
	{
		dword length = strlen(path);
		if (length != 0 && path[length - 1] != '\\')
		{
			path[length] = '\\';
			path[length + 1] = 0;
		}
		strcat(path, k_cache_file);
		if (GetFileAttributesExA(path, 0, &attributes))
		{
			total.high = attributes.size_high;
			total.low = attributes.size;
			total.value = (total.value + k_cluster_mask) >> k_cluster_shift;      // from here on in clusters
			used -= total.low;
		}
		used--;                       // the folder
	}
	else
		needed += k_new_folder_clusters;
	if (GetDiskFreeSpaceExA("T:\\", &space, &total.value, 0))
	{
		qword left = (space >> k_cluster_shift) + used;
		if (left < needed)
		{
			result = k_e_disk_full;
			if (missing != 0)
				*missing = needed - (dword)left;
		}
	}
	return result;
}

// Sets the size of an open file in bytes. Returns 0 or the error of the system.
// @retail 0x3c817c
HRESULT c_client::file_set_size(void *file, dword size)
{
	IO_STATUS_BLOCK status_block;
	FILE_END_OF_FILE_INFORMATION information;
	information.EndOfFile.QuadPart = size;
	NTSTATUS status = NtSetInformationFile(file, &status_block, &information, sizeof(information), FileEndOfFileInformation);
	if (status < 0)
		return HRESULT_FROM_WIN32(RtlNtStatusToDosError(status));
	return 0;
}

// Reads the list of servers for a package: its keys, sizes, the first server that can be used, and the others for later (s_package.mirrors).
// Checks the room on the disk before it looks at the links. Only the first 16 links count, and the number in the answer itself is lowered to
// that. A damaged link ends it: one of length 0, one longer than the answer or than its room, or one without a zero at its end. A whole link
// that is not an address with a path is only skipped. Returns k_e_invalid_data for an empty list, then an error of online_content_check_space,
// then k_e_invalid_data for a damaged link or if no server is left.
// @retail 0x3c8296
HRESULT c_client::package_read_server_list(s_install *task, const byte *data, dword size)
{
	HRESULT result;
	long found = 0;
	s_package *package = &task->package;
	s_mirror_list *list = (s_mirror_list *)data;
	if (list->count == 0)
		goto bad;
	memcpy(package->key, list->key, sizeof(package->key));
	memcpy(package->public_key, list->public_key, sizeof(package->public_key));
	package->folder_id = list->folder_id;
	package->total = list->size;
	package->needed_clusters = task->needed = list->needed;
	result = online_content_check_space(package->title_id, package->id, list->needed, &task->missing);
	if (FAILED(result))
		goto done;
	if (list->count > k_most_mirrors)
		list->count = k_most_mirrors;
	{
		// the links: the first good one becomes the server, the others are kept for later
		s_mirror *out;
		out = package->mirrors;
		package->mirror_count = 0;
		package->next_mirror = 0;
		dword offset;
		offset = k_mirrors_offset;
		for (dword i = 0; i < list->count; i++)
		{
			s_mirror *mirror = (s_mirror *)(data + offset);
			dword length = mirror->length;
			offset += length + k_mirror_head_size;
			if (offset > size || mirror->length == 0 || mirror->length > sizeof(mirror->url) || data[offset - 1] != 0)
				goto bad;
			const char *path;
			dword path_length;
			dword address;
			word port;
			const char *url = mirror->url;
			length--;
			if (SUCCEEDED(web_url_find_path(url, length, &path, &path_length)) && path != url && path_length != 0)
			{
				length -= path_length;
				if (SUCCEEDED(web_url_read_address(url, length, &address, &port)))
				{
					if (!found)
					{
						memcpy(package->url, path, path_length);
						package->url[path_length] = 0;
						task->address.service = 0;
						task->address.zero = 0;
						task->address.address = address;
						task->address.port = port;
						found = 1;
					}
					else
					{
						out->field_0 = mirror->field_0;
						out->length = mirror->length;
						strncpy(out->url, url, mirror->length + 1);
						out++;
						package->mirror_count++;
					}
				}
			}
		}
		if (!found)
			goto bad;
		result = 0;
	}
	goto done;
bad:
	result = k_e_invalid_data;
done:
	return result;
}
