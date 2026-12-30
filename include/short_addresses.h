// Addresses with 32 bits. On the console every address has that many. A processor with 64 bits has longer ones, and there an address is whole, also in a
// record that a program and the library share. Only what a chip, a cable or a file reads keeps 32 bits, and a handle, which a program has as such a number.
// These places are marked with the words below, and no other place may keep an address in a number. On the console a mark changes nothing. For 64 bits
// native/include/short_addresses.h stands in place of this header, and the number is the distance from the start of the memory that the library takes.
#pragma once

// A pointer to a `type` in a record that a chip or a file has. It is used as any other pointer.
#define SHORT_POINTER(type) type *
// The number for a pointer, and the pointer to a `type` for a number. 0 stands for no address.
#define SHORT_ADDRESS(pointer) ((unsigned long)(pointer))
#define FROM_SHORT_ADDRESS(type, number) ((type *)(number))
// Only the lowest bits of an address, such as its place in a page: they are the same however long it is.
#define ADDRESS_BITS(pointer, mask) ((unsigned long)(pointer) & (mask))
// The lower 32 bits of an address, where any number of it will do: for its order among others in the same block of memory, or for a hash. No address can be
// made of them again. The distance of two addresses needs no mark: it is the difference of two pointers.
#define LOWER_HALF(pointer) ((unsigned long)(pointer))
