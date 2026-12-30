// Content that was added to a title: where its folders are, the signed file in each of them (s_content_header), and how a folder is
// deleted. Begin with XInstallContentSignaturesWithFileName, which signs such a file for this console, and
// XLoadContentSignaturesWithFileName, which checks and loads it.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	extern OBJECT_STRING g_drive_w;                           // "\\??\\W:", the data of another title
	extern const char g_content_metadata_name[];              // "\\ContentMeta.xbx": the signed file in each folder of content
}

#define k_read_at_once 512                     // bytes
#define k_copy_at_once 0x4000                  // bytes

#define k_title_id_at offsetof(s_content_header, title_id)
#define k_options_signed offsetof(s_content_options, signature)     // this many bytes of the options are part of their digest

#define k_install_unchecked 1                  // flags of XInstallContentSignaturesEx: do not check the signature that is there
#define k_install_usable 2                     // the content is complete: sets k_content_usable

#define k_loaded_content_head offsetof(s_loaded_content, files_data)

#define k_first_read offsetof(s_content_header, content_type)      // bytes of the head that are read first: up to header_size

// Writes the path of the signed file of a folder of content to `path`, which must have room for `directory`, 16 characters more and
// the 0 at the end.
// @retail 0x2d28db
void WINAPI XapiComputeContentMetadataFileName(const char *directory, char *path)
{
	DWORD length = strlen(directory);
	strcpy(path, directory);
	strcpy(path + length, g_content_metadata_name);
}

// Makes the key for the signatures of a title's content, k_digest_size bytes. It is made from the key of the console's disk, so
// signed content works on this console only.
// @retail 0x2d2919
void WINAPI XComputeContentSignatureKey(DWORD title_id, BYTE *key)
{
	XcHMAC_2d6f96(XboxHDKey, sizeof(XboxHDKey), &title_id, sizeof(title_id), 0, 0, key);
}

// Computes the signature of the head of a signed file and writes it to `digest`. It covers the head from `magic` on. What is
// longer than an s_content_header is read from the file, from its present position on; with `file` 0 only the record counts.
// `title_id` 0 means the title that the head names. Returns FALSE if reading fails.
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

// Reads the head of a signed file and, if `verify` is set, checks its signature. A head shorter than an s_content_header is
// filled up with 0. Returns FALSE on failure: with ERROR_INVALID_DATA if the magic number is wrong, with ERROR_ACCESS_DENIED if
// the signature is wrong, and with another error if the file is too short or cannot be read.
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
	// as in the original it is not tested here whether header_size is at least k_first_read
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

// Reads the options of content, if it has any, and calculates `content->digest`: over the head from the title id on and the first
// k_options_signed bytes of the options. Without options it returns TRUE and leaves the digest as it is. Returns FALSE with
// ERROR_INVALID_DATA if they cannot be read or are not as expected.
// @retail 0x2d2afe
extern "C" BOOL WINAPI XapiVerifyAndLoadOptionalSectionData(HANDLE file, s_content_header *header, s_loaded_content *content)
{
	s_content_options *options = content->options;
	s_overlapped overlapped;
	sha_context context;
	DWORD read;

	if (header->flags & k_content_has_options)
	{
		if (header->options.offset == 0 || header->options.size != sizeof(*options))
			goto failed;
		memset(&overlapped, 0, sizeof(overlapped));
		overlapped.offset = header->options.offset;
		if (!ReadFile(file, options, sizeof(*options), &read, &overlapped))
			goto failed;
		if (read != sizeof(*options) || options->size != sizeof(*options) || options->version != k_content_options_version)
			goto failed;
		XcSHAInit_2d6f90(context);
		// as in the original: of a head longer than an s_content_header only the record is in memory, and the digest goes on over
		// what is after it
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

// Returns the id of the title whose data drive W: shows. The drive is connected with a folder that is named by the eight
// hexadecimal digits of the id. Returns 0 if there is no such drive or if the folder has another name.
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

// Writes the path of the folder for a piece of content to `path`, which needs 23 bytes. It is on T: for this title (or `title_id`
// 0) and on W: for the title that is connected there. Returns FALSE with ERROR_ACCESS_DENIED for any other title.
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

// Signs the head of a signed file for this console and for `title_id`, where 0 means this title. With `source_path` that file is
// copied to `target_path` first, else the target itself is signed. `flags` are k_install_ flags: the signature that is there is
// checked unless they have k_install_unchecked, and the content counts as usable afterward only if they have k_install_usable.
// Returns FALSE on failure, and tries to delete a copy that was begun; but if the new signature cannot be computed, the target
// stays as it is.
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

	// copies the file, or opens the one that is there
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
	// the new head: title, flag and signature
	if (!XapiLoadContentMetadataHeader(target, 0, ~flags & k_install_unchecked, &header))
		goto remove;
	header.title_id = title_id != 0 ? title_id : EXECUTABLE->certificate->title_id;
	if (flags & k_install_usable)
		header.flags |= k_content_usable;
	else
		header.flags &= ~k_content_usable;
	// as in the original the wrong bytes are signed if the head is longer than an s_content_header and its old signature was
	// checked: that has moved the file's position to the end of the head already
	if (!XapiComputeContentHeaderSignature(target, 0, &header, header.signature))
		return FALSE;                        // as in the original the target stays open, and an unfinished copy is not deleted
	{
		// writes it over the old one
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
	// closes what is still open; a target that is open here is not finished
done:
	if (source != INVALID_HANDLE_VALUE)
		CloseHandle(source);
	if (buffer != 0)
		MmFreeSystemMemory(buffer, k_copy_at_once);
remove:
	if (target != INVALID_HANDLE_VALUE)
	{
		if (source_path != 0)                // only a copy is deleted; whether that works is not looked at
		{
			remove = TRUE;                   // what mark_deleted in file_names.cpp does; that function gives other code here
			NtSetInformationFile(target, &io, &remove, sizeof(remove), FileDispositionInformation);
		}
		CloseHandle(target);
	}
leave:
	return result;
}

// Signs the signed file of the content in the folder `directory`; with `source_path` that file is copied there first. This is
// XInstallContentSignaturesWithFileName, which explains the flags and the result, with a folder in place of the path.
// @retail 0x2d2ef9
extern "C" BOOL WINAPI XInstallContentSignaturesEx(DWORD title_id, const char *source_path, const char *directory, DWORD flags)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	return XInstallContentSignaturesWithFileName(title_id, source_path, path, flags);
}

// Deletes a folder of content with everything in it. The signed file goes first, but whether that has worked is not looked at. Returns
// FALSE if the folder could not be deleted.
// @retail 0x2d2f2a
extern "C" BOOL WINAPI XRemoveContent(const char *directory)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	DeleteFileA(path);
	return win32_result(XapiNukeDirectory(directory, ObDosDevicesDirectory()));
}

// Loads the signatures of a piece of content from its signed file and checks them: the signature of the head, then the digest of the
// signatures against the one in the head. The files of the content themselves are not looked at. If the file has options, they are
// loaded too, with a digest over them and the head, which the caller can compare. `title_id` 0 means this title. The caller frees the
// result with XCloseContentSignatures. Returns 0 on failure: with ERROR_FILE_NOT_FOUND if the content is not usable or has no
// signatures, and without setting an error if their digest is wrong.
// @retail 0x2d2f6d
extern "C" s_loaded_content *WINAPI XLoadContentSignaturesWithFileName(DWORD title_id, const char *path)
{
	sha_context context;
	s_content_header header;
	BYTE digest[k_digest_size];
	s_overlapped overlapped;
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
	// one block for the options and the signatures
	content = (s_loaded_content *)XMemAlloc(header.files.size + k_loaded_content_head, k_memory_attributes);
	if (content == 0)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		goto failed;
	}
	content->options = &content->options_data;
	// as in the original only the first four bytes of each: without options the rest of the digest is what the memory held
	memset(content->options, 0, sizeof(DWORD));
	memset(content->digest, 0, sizeof(DWORD));
	content->files = (s_content_files *)((BYTE *)content->options + sizeof(s_content_options));
	if (!XapiVerifyAndLoadOptionalSectionData(file, &header, content))
		goto failed;
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.offset = header.files.offset;
	if (!ReadFile(file, content->files, header.files.size, &read, &overlapped) || header.files.size != read)
		goto failed;
	content->tree = (BYTE *)content->files + content->files->tree_offset;
	content->tree_again = (BYTE *)content->files + content->files->tree_offset;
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
		XMemFree(content, k_memory_attributes);
	return 0;
}

// Loads the signatures of the content in the folder `directory`, as XLoadContentSignaturesWithFileName does with the path of a signed
// file: returns them, which the caller frees with XCloseContentSignatures, or 0 on failure.
// @retail 0x2d30d5
extern "C" s_loaded_content *WINAPI XLoadContentSignaturesEx(DWORD title_id, const char *directory)
{
	char path[k_path_size];
	XapiComputeContentMetadataFileName(directory, path);
	return XLoadContentSignaturesWithFileName(title_id, path);
}

// Frees the signatures of a piece of content, which must not be 0.
// @retail 0x2d3100
extern "C" void WINAPI XCloseContentSignatures(s_loaded_content *content)
{
	content->magic = 0;
	XMemFree(content, k_memory_attributes);
}
