// Content that was added to a title, and the signed file in its folder (s_content_header). Begin with
// XInstallContentSignaturesWithFileName, which signs such a file for this console, and XLoadContentSignaturesWithFileName, which
// checks and loads it.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	extern OBJECT_STRING g_drive_w;                           // "\\??\\W:", the data of another title
	extern const char g_content_metadata_name[];              // "\\ContentMeta.xbx": the signed file in each folder of content
}

#define k_read_at_once 512
#define k_copy_at_once 0x4000

#define k_content_options_version 1
#define k_title_id_at 0x24                     // in an s_content_header
#define k_options_signed 12                    // bytes

#define k_install_unchecked 1                  // flags of XInstallContentSignaturesEx: do not check the signature that is there
#define k_install_usable 2                     // the content is complete: sets k_content_usable

#define k_loaded_content_head 0x98             // bytes of an s_loaded_content in front of the signatures

#define k_first_read 0x1c                      // bytes of the head that are read first: up to the length of the rest

// The path of the signed file of a folder of content. `path` must have room for 16 characters more than `directory`.
// @retail 0x2d28db
void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path)
{
	DWORD length = strlen(directory);
	strcpy(path, directory);
	strcpy(path + length, g_content_metadata_name);
}

// The key for the signatures of a title's content, k_digest_size bytes. It is made from the key of the console's disk, so content
// works on this console only.
// @retail 0x2d2919
void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key)
{
	XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), &title_id, sizeof(title_id), 0, 0, key);
}

// Signs the head of a signed file, from `magic` on; what is longer than an s_content_header is read from the file, from its
// present position on. `title_id` 0 means the title that the head names. FALSE if reading fails.
// @retail 0x2d2938
BOOL WINAPI XapiComputeContentHeaderSignature(HANDLE file, DWORD title_id, s_content_header *header, BYTE *digest)
{
	BYTE buffer[k_read_at_once];
	sha_context context;
	BYTE key[k_digest_size];
	IO_STATUS_BLOCK io;
	NTSTATUS status;

	XComputeContentSignatureKey(title_id != 0 ? title_id : header->title_id, key);
	DWORD size = sizeof(*header);
	if (header->header_size < size)
		size = header->header_size;
	XShaHmacInitialize(key, sizeof(key), context);
	sha_hmac_update(context, &header->magic, size - sizeof(header->signature));
	if (file != 0 && header->header_size > sizeof(*header))
	{
		DWORD left = header->header_size - sizeof(*header);
		while (left != 0)
		{
			DWORD part = sizeof(buffer);
			if (left < part)
				part = left;
			status = NtReadFile(file, 0, 0, 0, &io, buffer, part, 0);
			if (!NT_SUCCESS(status))
			{
				XapiSetLastNTError(status);
				return FALSE;
			}
			if (io.Information != part)
			{
				XapiSetLastNTError(STATUS_END_OF_FILE);
				return FALSE;
			}
			sha_hmac_update(context, buffer, part);
			left -= part;
		}
	}
	XShaHmacComputeFinal(context, key, sizeof(key), digest);
	return TRUE;
}

// Reads the head of a signed file and, if `verify` is set, checks its signature. A head shorter than an s_content_header is filled
// up with 0. FALSE on failure: ERROR_INVALID_DATA if the magic number is wrong, ERROR_ACCESS_DENIED if the signature is wrong,
// another error if the file is too short or cannot be read.
// @retail 0x2d2a1d
BOOL WINAPI XapiLoadContentMetadataHeader(HANDLE file, DWORD title_id, BOOL verify, s_content_header *header)
{
	BYTE digest[k_digest_size];
	LARGE_INTEGER offset;
	IO_STATUS_BLOCK io;
	NTSTATUS status;
	DWORD size;
	BOOL result;

	offset.QuadPart = 0;
	status = NtReadFile(file, 0, 0, 0, &io, header, k_first_read, &offset);
	if (!NT_SUCCESS(status))
		goto failed;
	if (io.Information != k_first_read)
		goto bad;
	size = header->header_size;
	if (size > sizeof(*header))
		size = sizeof(*header);
	// as in the original: a header_size below k_first_read is not refused, and the length to read wraps around
	status = NtReadFile(file, 0, 0, 0, &io, (BYTE *)header + k_first_read, size - k_first_read, 0);
	if (!NT_SUCCESS(status))
		goto failed;
	if (io.Information != size - k_first_read)
	{
bad:
		status = STATUS_INVALID_DEVICE_REQUEST;
failed:
		XapiSetLastNTError(status);
		return FALSE;
	}
	if (header->magic != k_content_file_magic)
	{
		SetLastError(ERROR_INVALID_DATA);
		result = FALSE;
		goto done;
	}
	if (size < sizeof(*header))
		memset((BYTE *)header + size, 0, sizeof(*header) - size);
	if (verify)
	{
		if (!XapiComputeContentHeaderSignature(file, title_id, header, digest))
			return FALSE;
		if (memcmp(digest, header->signature, sizeof(digest)) != 0)
		{
			SetLastError(ERROR_ACCESS_DENIED);
			return FALSE;
		}
	}
	result = TRUE;
done:
	return result;
}

// Reads the options of content, if it has any, and calculates a digest over the head from the title id on and the first 12 bytes of
// them. FALSE with ERROR_INVALID_DATA if they cannot be read or are not as expected; TRUE without options.
// @retail 0x2d2afe
extern "C" BOOL WINAPI XapiVerifyAndLoadOptionalSectionData(HANDLE file, s_content_header *header, s_loaded_content *content)
{
	s_content_options *options = content->options;
	OVERLAPPED overlapped;
	sha_context context;
	DWORD read;

	if (header->flags & k_content_has_options)
	{
		if (header->options.offset == 0 || header->options.size != sizeof(*options))
			goto failed;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.Offset = header->options.offset;
		if (!ReadFile(file, options, sizeof(*options), &read, &overlapped))
			goto failed;
		if (read != sizeof(*options) || options->size != sizeof(*options) || options->version != k_content_options_version)
			goto failed;
		XcSHAInit_2d6f90(context);
		// as in the original: for a head longer than an s_content_header this reads past the record
		XcSHAUpdate_2d6f8a(context, &header->title_id, header->header_size - k_title_id_at);
		XcSHAUpdate_2d6f8a(context, options, k_options_signed);
		XcSHAFinal_2d6f84(context, content->digest);
	}
	return TRUE;
failed:
	content->options = 0;
	SetLastError(ERROR_INVALID_DATA);
	return FALSE;
}

// The title whose data drive W: shows: the last eight digits of the folder that the drive is connected with. 0 if there is
// none.
// @retail 0x2d2bbf
extern "C" DWORD WINAPI XapipGetAlternateTitleID(void)
{
	char target[k_path_size];
	OBJECT_ATTRIBUTES attributes;
	OBJECT_STRING link;
	ULONG length;
	HANDLE handle;
	NTSTATUS status;
	DWORD title_id;
	DWORD i;

	InitializeObjectAttributes(&attributes, &g_drive_w, OBJ_CASE_INSENSITIVE, 0, 0);
	status = NtOpenSymbolicLinkObject(&handle, &attributes);
	if (!NT_SUCCESS(status))
		return 0;
	link.Buffer = target;
	link.MaximumLength = sizeof(target);
	status = NtQuerySymbolicLinkObject(handle, &link, &length);
	NtClose(handle);
	if (NT_SUCCESS(status) && length >= 9 && target[length - 9] == '\\')
	{
		title_id = 0;
		for (i = length - 8; i < length; i++)
		{
			char c = target[i];
			if (c >= '0' && c <= '9')
				title_id = title_id * 16 + (c - '0');
			else if (c >= 'A' && c <= 'F')
				title_id = title_id * 16 + (c - 'A' + 10);
			else if (c >= 'a' && c <= 'f')
				title_id = title_id * 16 + (c - 'a' + 10);
			else
				return 0;
		}
		return title_id;
	}
	return 0;
}

// The folder for a piece of content, on T: for this title (or `title_id` 0) and on W: for the one that is connected there. `path`
// needs 23 bytes.
// FALSE with ERROR_ACCESS_DENIED for any other title.
// @retail 0x2d2c8f
extern "C" BOOL WINAPI XGetContentInstallLocationFromIDs(DWORD title_id, ULARGE_INTEGER offering, char *path)
{
	char drive;
	if (title_id == 0 || EXECUTABLE->certificate->title_id == title_id)
		drive = 'T';
	else if (XapipGetAlternateTitleID() == title_id)
		drive = 'W';
	else
	{
		SetLastError(ERROR_ACCESS_DENIED);
		return FALSE;
	}
	sprintf(path, "T:\\$C\\%08X%08X", offering.HighPart, offering.LowPart);
	path[0] = drive;
	return TRUE;
}

// Copies a signed file and signs it again for this console and for `title_id`, where 0 means this title; without `source_path` the
// target itself is signed again. `flags` are k_install_ flags. FALSE on failure; a copy that was begun is deleted then, unless the
// signing itself failed.
// @retail 0x2d2ce1
extern "C" BOOL WINAPI XInstallContentSignaturesWithFileName(DWORD title_id, const char *source_path, const char *target_path, DWORD flags)
{
	s_content_header header;
	IO_STATUS_BLOCK io;
	LARGE_INTEGER offset;
	BOOL result = FALSE;
	struct { DWORD count; DWORD left; } copy;
	HANDLE source = INVALID_HANDLE_VALUE;
	HANDLE target = INVALID_HANDLE_VALUE;
	void *buffer = 0;
	BOOLEAN remove;

	if (source_path != 0)
	{
		source = CreateFileA(source_path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
		if (source == INVALID_HANDLE_VALUE)
			goto leave;
		copy.left = GetFileSize(source, 0);
		if (copy.left == INVALID_FILE_SIZE)
			goto done;
		target = CreateFileA(target_path, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
		if (target == INVALID_HANDLE_VALUE)
			goto done;
		buffer = MmAllocateSystemMemory(k_copy_at_once, PAGE_READWRITE);
		if (buffer == 0)
		{
			SetLastError(ERROR_NOT_ENOUGH_MEMORY);
			goto done;
		}
		while (copy.left != 0)
		{
			DWORD part = k_copy_at_once;
			if (copy.left < part)
				part = copy.left;
			if (!ReadFile(source, buffer, part, &copy.count, 0) || copy.count != part)
				goto done;
			if (!WriteFile(target, buffer, part, &copy.count, 0))
				goto done;
			copy.left -= part;
		}
		CloseHandle(source);
		source = INVALID_HANDLE_VALUE;
		MmFreeSystemMemory(buffer, k_copy_at_once);
		buffer = 0;
	}
	else
	{
		target = CreateFileA(target_path, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
		if (target == INVALID_HANDLE_VALUE)
			goto leave;
	}
	if (!XapiLoadContentMetadataHeader(target, 0, ~flags & k_install_unchecked, &header))
		goto remove;
	header.title_id = title_id != 0 ? title_id : EXECUTABLE->certificate->title_id;
	if (flags & k_install_usable)
		header.flags |= k_content_usable;
	else
		header.flags &= ~k_content_usable;
	// as in the original: if the old signature was checked, the file's position is behind the whole head already, so of a head longer
	// than an s_content_header the wrong bytes are signed
	if (!XapiComputeContentHeaderSignature(target, 0, &header, header.signature))
		return FALSE;                        // as in the original: the target stays open
	{
		offset.QuadPart = 0;
		DWORD size = header.header_size;
		if (size > sizeof(header))
			size = sizeof(header);
		NTSTATUS status = NtWriteFile(target, 0, 0, 0, &io, &header, size, &offset);
		if (!NT_SUCCESS(status))
		{
			XapiSetLastNTError(status);
			goto remove;
		}
	}
	NtClose(target);
	target = INVALID_HANDLE_VALUE;
	result = TRUE;
done:
	if (source != INVALID_HANDLE_VALUE)
		CloseHandle(source);
	if (buffer != 0)
		MmFreeSystemMemory(buffer, k_copy_at_once);
remove:
	if (target != INVALID_HANDLE_VALUE)
	{
		if (source_path != 0)
		{
			remove = TRUE;
			NtSetInformationFile(target, &io, &remove, sizeof(remove), FileDispositionInformation);
		}
		CloseHandle(target);
	}
leave:
	return result;
}

// The same for the signed file of a folder.
// @retail 0x2d2ef9
extern "C" BOOL WINAPI XInstallContentSignaturesEx(DWORD title_id, const char *source_path, const char *directory, DWORD flags)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	return XInstallContentSignaturesWithFileName(title_id, source_path, path, flags);
}

// Deletes a folder of content, its signed file first. FALSE if the folder could not be deleted.
// @retail 0x2d2f2a
extern "C" BOOL WINAPI XRemoveContent(const char *directory)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	DeleteFileA(path);
	NTSTATUS status = XapiNukeDirectory(directory, ObDosDevicesDirectory());
	if (NT_SUCCESS(status))
		return TRUE;
	XapiSetLastNTError(status);
	return FALSE;
}

// Loads the signatures of a piece of content and checks them; `title_id` 0 means this title. Returns 0 on failure:
// ERROR_FILE_NOT_FOUND if the content is not usable or has no signatures; if their digest is wrong, no error is set. The caller
// frees them with XCloseContentSignatures.
// @retail 0x2d2f6d
extern "C" s_loaded_content *WINAPI XLoadContentSignaturesWithFileName(DWORD title_id, const char *path)
{
	sha_context context;
	s_content_header header;
	BYTE digest[k_digest_size];
	OVERLAPPED overlapped;
	DWORD read;
	s_loaded_content *content = 0;

	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	if (!XapiLoadContentMetadataHeader(file, title_id != 0 ? title_id : EXECUTABLE->certificate->title_id, TRUE, &header))
		goto failed;
	if (!(header.flags & k_content_usable) || header.files.size == 0)
	{
		SetLastError(ERROR_FILE_NOT_FOUND);
		goto failed;
	}
	content = (s_loaded_content *)title_allocate_012280(header.files.size + k_loaded_content_head, k_memory_attributes);
	if (content == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		goto failed;
	}
	content->options = &content->options_data;
	memset(content->options, 0, sizeof(DWORD));                // as in the original: only the first four bytes of each
	memset(content->digest, 0, sizeof(DWORD));
	content->files = (DWORD *)((BYTE *)content->options + sizeof(s_content_options));
	if (!XapiVerifyAndLoadOptionalSectionData(file, &header, content))
		goto failed;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.Offset = header.files.offset;
	if (!ReadFile(file, content->files, header.files.size, &read, &overlapped) || header.files.size != read)
		goto failed;
	content->field_4 = (BYTE *)content->files + content->files[2];
	content->field_8 = (BYTE *)content->files + content->files[2];
	CloseHandle(file);
	XcSHAInit_2d6f90(context);
	XcSHAUpdate_2d6f8a(context, content->files, header.files.size);
	XcSHAFinal_2d6f84(context, digest);
	if (memcmp(digest, header.files.digest, sizeof(digest)) == 0)
	{
		content->magic = k_loaded_content_magic;
		return content;
	}
	goto release;
failed:
	CloseHandle(file);
release:
	if (content != 0)
		title_free_0122c0(content, k_memory_attributes);
	return 0;
}

// The same for the signed file of a folder.
// @retail 0x2d30d5
extern "C" s_loaded_content *WINAPI XLoadContentSignaturesEx(DWORD title_id, const char *directory)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	return XLoadContentSignaturesWithFileName(title_id, path);
}

// Frees the signatures of a piece of content.
// @retail 0x2d3100
extern "C" void WINAPI XCloseContentSignatures(s_loaded_content *content)
{
	content->magic = 0;
	title_free_0122c0(content, k_memory_attributes);
}
