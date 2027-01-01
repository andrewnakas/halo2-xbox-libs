//== #define CONTAINING_RECORD
// The offset comes from the compiler, and no address is put into 32 bits for it.
#define CONTAINING_RECORD(Address, Type, Field) ((Type *)((PCHAR)(Address) - __builtin_offsetof(Type, Field)))
