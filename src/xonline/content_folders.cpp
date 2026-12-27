// Online library: folders of downloaded content: paths, sizes, room on the disk, and the list of servers for a package.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>

extern "C"
{
	int __stdcall XGetContentInstallLocationFromIDs(dword title_id, qword id, char *path);
}

#define NEW_FOLDER_CLUSTERS 20           // are added for a package that is not on the disk yet

#pragma pack(push, 4)
struct s_mirror_list              // the answer to a question for servers
{
	word field_0;
	word count;                   // 0x2
	dword size;                   // 0x4: of the package
	dword needed;                 // 0x8: room on the disk, in clusters
	dword folder_id;              // 0xc
	byte key[16];                 // 0x10
	byte public_key[0x11c];       // 0x20
	s_mirror first;               // 0x13c: each as long as its text
};
#pragma pack(pop)

// The folder of a package or of an update, by a number for the place.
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
		printed = online_print(out, *size, "%c:\\$c\\%016I64x\\", (char)(place == 1 ? 'u' : place == 0 ? 't' : 'd'), id);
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
	case 12:          // the caller gives the folder
		length = strlen(given);
		if (length >= *size)
		{
too_small:
			*size = length;
			return E_BUFFER_TOO_SMALL;
		}
		strcpy(out, given);
		*size = length;
		break;
	}
done:
	return 0;
}

// The same with the name of a file.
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
			result = E_BUFFER_TOO_SMALL;
		else
			lstrcpynA(out + used, name, *size);
	}
	*size = length + used;
	return result;
}

// how many clusters a folder takes
// @retail 0x3c7f64
dword __stdcall online_content_count_clusters(const char *path, dword cluster_size, long deep)
{
	char pattern[0x208];
	s_find_data found;
	dword count = 1;
	if (online_print(pattern, sizeof(pattern), "%s\\*.*", path) < 0)
		return 0;
	void *handle = FindFirstFileA(pattern, &found);
	if (handle == (void *)-1)
		return 0;
	do
	{
		if (!(found.attributes & FILE_IS_FOLDER))
			count += (found.size + cluster_size - 1) / cluster_size;
		else if (deep && found.name[0] != '.' && online_print(pattern, sizeof(pattern), "%s\\%s", path, found.name) > 0)
			count += online_content_count_clusters(pattern, cluster_size, 1);
	}
	while (FindNextFileA(handle, &found));
	CloseHandle(handle);
	return count;
}

// is there room for a package, with what an older version of it takes now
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
		strcat(path, "cache.xcd");
		if (GetFileAttributesExA(path, 0, &attributes))
		{
			total.high = attributes.size_high;
			total.low = attributes.size;
			total.value = (total.value + CLUSTER_MASK) >> 14;
			used -= total.low;
		}
		used--;
	}
	else
		needed += NEW_FOLDER_CLUSTERS;
	if (GetDiskFreeSpaceExA("T:\\", &space, &total.value, 0))
	{
		qword left = (space >> 14) + used;
		if (left < needed)
		{
			result = E_DISK_FULL;
			if (missing != 0)
				*missing = needed - (dword)left;
		}
	}
	return result;
}

// Sets the end of an open file.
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

// a number in hexadecimal digits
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
		result = E_INVALID_DATA;
	}
	return result;
}

// Reads the list of servers for a package: its keys, sizes, the first server that can be used, and the others for later. Checks
// the room on the disk.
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
	package->needed_blocks = task->needed = list->needed;
	result = online_content_check_space(package->title_id, package->id, list->needed, &task->missing);
	if (FAILED(result))
		goto done;
	if (list->count > 16)
		list->count = 16;
	{
		s_mirror *out = package->mirrors;
		package->mirror_count = 0;
		package->next_mirror = 0;
		dword offset = 0x13c;
		for (dword i = 0; i < list->count; i++)
		{
			s_mirror *mirror = (s_mirror *)(data + offset);
			dword length = mirror->length;
			offset += length + 4;
			if (offset > size || mirror->length == 0 || mirror->length > 500 || data[offset - 1] != 0)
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
			result = E_INVALID_DATA;
		}
	}
done:
	return result;
}
