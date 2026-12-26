// Low-rate speech codec: stdcall entries around its C functions (the part after 337570).
// @flags /O2
#include "nelly_lib.h"

int __stdcall function_337590(s_nci_codec **codec, dword mode)
{
	return nciInitDecodeSCMR3200(codec, mode);
}

int __stdcall function_3375b0(s_nci_codec **codec)
{
	return nciFreeEncodeSCMR3200(codec);
}

int __stdcall function_3375c0(s_nci_codec **codec)
{
	return nciFreeDecodeSCMR3200(codec);
}
