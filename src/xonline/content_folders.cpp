// Online library: folders of downloaded content: their paths (online_content_get_folder, online_content_get_path), the room on the disk, and
// the server's list of servers for a package (package_read_server_list), with which the installation in package.cpp begins. Between them
// two small helpers, for the size of a file and for hexadecimal numbers.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern "C"
{
	int __stdcall XGetContentInstallLocationFromIDs(dword title_id, qword id, char *path);
}

#define k_new_folder_clusters 20           // are added for a package that is not on the disk yet

#pragma pack(push, 4)
struct s_mirror_list              // the answer to a question for servers
{
	word unknown_0;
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

// The folder of a package or of an update, by a number for the place (s_package.place); this library itself uses only k_place_given. Of the
// drives in the paths t: and u: are the storage of the title and of the user, d: the disc. *size is the room in bytes, then the length of
// the path without its zero. If there is too little the result is k_e_buffer_too_small and *size the length; as in the original it is one
// more then for the places 0, 1, 2, 4 and 5. Else 0, also for an unknown place, and then nothing is written and *size stays.
// @retail 0x3c7d1d
HRESULT __stdcall online_content_get_folder(dword title_id, qword id, const char *given, dword place, dword *size, char *out)
{
	dword length;
	int printed;
	switch (place)
	{
	case 0:
	case 1:          // downloaded content
		length = 24;
		if (*size <= length)
			goto too_small;
		printed = online_print(out, *size, "%c:\\$c\\%016I64x\\", (char)(place == 1 ? 'u' : place == 0 ? 't' : 'd'), id);   // never 'd'
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 2:          // content on the disc of the title
		length = 33;
		if (*size <= length)
			goto too_small;
		printed = online_print(out, *size, "d:\\$c\\%08x\\%016I64x\\", title_id, id);
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 3:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "t:\\$u\\", *size);
		*size = length;
		break;
	case 10:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "f:\\$u\\", *size);
		*size = length;
		break;
	case 4:
	case 5:
		length = 4;
		if (*size <= length)
			goto too_small;
		printed = online_print(out, *size, "y:\\");
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case 6:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "z:\\$t\\", *size);
		*size = length;
		break;
	case 7:
		length = 6;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "z:\\$u\\", *size);
		*size = length;
		break;
	case 8:
		length = 3;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "y:\\", *size);
		*size = length;
		break;
	case 9:
		length = 3;
		if (*size <= length)
			goto too_small;
		lstrcpynA(out, "d:\\", *size);
		*size = length;
		break;
	case 11:
		length = 23;
		if (*size <= length)
			goto too_small;
		printed = online_print(out, *size, "f:\\$c\\%016I64x\\", id);
		if (printed < 0)
			goto too_small;
		*size = printed;
		goto done;
	case k_place_given:
		length = strlen(given);
		if (length >= *size)
		{
too_small:
			*size = length;
			return k_e_buffer_too_small;
		}
		strcpy(out, given);
		*size = length;
		break;
	}
done:
	return 0;
}

// The path of a file in such a folder. *size is the room in bytes and becomes the length of the whole path without its zero, also if there is
// too little room (it can be one more then, as above). An unknown place gives k_e_buffer_too_small, and then *size says nothing.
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
			result = k_e_buffer_too_small;
		else
			lstrcpynA(out + used, name, *size);
	}
	*size = length + used;
	return result;
}

// How many clusters a folder takes: one for itself and those of its files; with `deep` those of the folders in it, too, except those whose
// name begins with a point. 0 if nothing is found in it or there is no such folder.
// @retail 0x3c7f64
dword __stdcall online_content_count_clusters(const char *path, dword cluster_size, long deep)
{
	char pattern[0x208];
	s_find_data found;
	dword count = 1;
	if (online_print(pattern, sizeof(pattern), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(pattern, &found);
	if (handle == k_invalid_handle)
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

// Is there room for a package, if what an older version of it takes now becomes free? `needed` is in clusters. Returns 0, also if the disk
// does not tell its room, or k_e_disk_full and in *missing how many clusters are too few, or the error of the system if there is no path for
// the package. The cache file does not count as room that becomes free.
// @retail 0x3c8036
HRESULT __stdcall online_content_check_space(dword title_id, qword id, dword needed, dword *missing)
{
	HRESULT result = 0;
	char path[0x104];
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
			total.value = (total.value + k_cluster_mask) >> k_cluster_shift;
			used -= total.low;
		}
		used--;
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

// Reads a number in hexadecimal digits, at most 16. `length` 0 = up to the zero of the text. k_e_invalid_data if there is anything else in it;
// *out is then not set.
// @retail 0x3c81d1
HRESULT c_client::hex_to_number(const char *text, dword length, qword *out)
{
	HRESULT result;
	dword count = length;
	qword value = 0;
	if (count == 0)
		count = strlen(text);
	if (count <= 16)
	{
		for (dword i = 0; i < count; i++)
		{
			qword digit = text[count - i - 1];
			if (digit >= '0' && digit <= '9')
				digit -= '0';
			else if (digit >= 'a' && digit <= 'f')
				digit -= 'a' - 10;
			else if (digit >= 'A' && digit <= 'F')
				digit -= 'A' - 10;
			else
				goto bad;
			value |= digit << (i * 4);
		}
		*out = value;
		result = 0;
	}
	else
	{
bad:
		result = k_e_invalid_data;
	}
	return result;
}

// Reads the list of servers for a package: its keys, sizes, the first server that can be used, and the others for later (s_package.mirrors).
// Checks the room on the disk. Only the first 16 links count, and as in the original the number in the answer itself is lowered to that. A
// link that is not an address with a path is left out. k_e_invalid_data if the list is damaged or no server is left, else the result of
// online_content_check_space.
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
		s_mirror *out = package->mirrors;
		package->mirror_count = 0;
		package->next_mirror = 0;
		dword offset = k_mirrors_offset;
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
		if (found)
			result = 0;
		else
		{
bad:
			result = k_e_invalid_data;
		}
	}
done:
	return result;
}
