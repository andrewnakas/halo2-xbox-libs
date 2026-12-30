// The title's allocator: two functions of the game, from which the libraries take their memory (they are in src/xmemalloc_overrides.cpp of
// halo2-decompiled). What they do if the title has none of its own is in XMemAllocDefault and XMemFreeDefault, src/xapilib/memory.cpp; Direct3D
// asks these directly, but gives the headers of resources and its list of segments back with XMemFree.
// `attributes` says which kind of memory is wanted, and who wants it. The upper byte has the bits below. The byte after it names the library: 0x80
// Direct3D, 0x82 the audio decoder, 0x83 the base library and the memory units, 0x88 the online library, 0x89 the codecs of the voice library,
// 0x8a its engine. The lower half is a tag that the library chooses for itself.
#pragma once

#define k_attribute_physical 0x80000000        // contiguous in physical memory too; without this bit it comes from the process heap
#define k_attribute_zero 0x40000000            // cleared
#define k_attribute_protection_shift 28        // two bits: the index in g_physical_protections
#define k_attribute_protection_mask 3
#define k_attribute_alignment_shift 24         // four bits: from 2 on, n aligns physical memory to 1 << n bytes. 0 aligns it to a page, and 1
                                               // to a page in the first 16 megabytes
#define k_attribute_alignment_mask 0xf

// `attributes` that several files of a library use. Both take memory from the process heap, where every block has the usual alignment
#define k_memory_attributes 0x24830000         // the base library and the memory units; not cleared
#define k_codec_attributes 0x21890000          // the codecs of the voice library, with a tag of their own in the lower half

#define k_no_tag 0x2000                        // is in the lower half when memory is freed and its tag is not known

#ifdef __cplusplus
extern "C" {
#endif

// @symbol _XMemAlloc@8 0x12280
void *__stdcall XMemAlloc(unsigned long size, unsigned long attributes);       // `size` in bytes; 0 if there is no memory
// @symbol _XMemFree@8 0x122c0
void __stdcall XMemFree(void *memory, unsigned long attributes);
void *__stdcall XMemAllocDefault(unsigned long size, unsigned long attributes);
void __stdcall XMemFreeDefault(void *memory, unsigned long attributes);

#ifdef __cplusplus
}
#endif
