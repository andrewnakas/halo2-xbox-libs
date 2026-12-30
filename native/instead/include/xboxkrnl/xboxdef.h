//== line: typedef unsigned int SIZE_T, *PSIZE_T;
// These two are as long as an address, as Windows has them: the heap of the base library keeps addresses in both.
typedef size_t SIZE_T, *PSIZE_T;
//== line: typedef ULONG ULONG_PTR;
#if __SIZEOF_POINTER__ == 4
typedef ULONG ULONG_PTR;
#else
typedef uintptr_t ULONG_PTR;
#endif
