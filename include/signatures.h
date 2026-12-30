// Signatures of data, and signature files: the numbers and functions that several libraries share. src/xapilib/signatures.cpp makes signatures,
// src/xonlines/signature_file.cpp writes signature files and explains them, src/xonline/storage_upload.cpp has them written for the folders
// that it sends, and src/xapilib/content.cpp reads them.
#pragma once

// The kinds of signature, for XCalculateSignatureBegin
#define k_signature_roamable 0                 // of a saved game; good on any console
#define k_signature_local 1                    // of a saved game; good on this console only
#define k_signature_content 2                  // a digest without a key
#define k_signature_storage_block 4            // the same digest; the online library asks for it for a block of memory that it stores
#define k_signature_online 8                   // the online library makes it (g_online_signature_begin_call and the two others)
#define k_online_signature_size 100            // bytes of such a one

// ---- signature files. To write one: create it, set its information, register each signature, write it. There is one at a time. The
// functions return 1, or 0 on failure. Do not write a file without a signature: XcsWriteSignatureFile then reads far past its table.
// `folder` of XcsCreateSignatureFile must not be an empty string; nothing else is done with it

#define k_content_has_options 0x80000000       // a flag in the head of the file: the file has an s_content_options, with one more signature

// flags of XcsRegisterSignatureWithData
#define k_signature_of_part 1                  // the signature is for a part of a file
#define k_signature_made_here 2                // it is a hash: the SHA-1 of the part, computed there

#define k_number_later (-1)                    // as the number of a signature: it gets one when the file is written. Only with k_signature_of_part.
                                               // Always give this one: a number of your own leads to a wrong place in the table

#ifdef __cplusplus
extern "C" {
#endif
int __stdcall XcsCreateSignatureFile(const char *path, const char *folder);
int __stdcall XcsSetSignatureFileInformationEx(unsigned long title_id, unsigned long offering_low, unsigned long offering_high,
	unsigned long kind_bits, unsigned long flags, const void *description, unsigned long size);
int __stdcall XcsRegisterSignatureWithData(long number, unsigned long flags, const void *value, unsigned long value_size, const char *name,
	unsigned long offset, unsigned long size, const unsigned char *data, unsigned long file_size);
int __stdcall XcsWriteSignatureFile(void);
// The functions behind k_signature_online: they begin a signature, add data to it and end it. The online library sets them at the start of the
// program (online_signature_install)
extern void *(__stdcall *g_online_signature_begin_call)(unsigned long kind);
extern unsigned long (__stdcall *g_online_signature_add_call)(void *context, const void *data, unsigned long size);
extern unsigned long (__stdcall *g_online_signature_end_call)(void *context, void *signature);

extern void *g_signature_file_handle;          // the open signature file, or INVALID_HANDLE_VALUE
#ifdef __cplusplus
}
#endif
