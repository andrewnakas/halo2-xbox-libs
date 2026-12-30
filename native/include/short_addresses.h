// Stands for include/short_addresses.h. With 32 bits it says the same. With 64 the number for an address is its distance from the start of the memory that
// the library takes and its chips have, and the two functions below, which the port gives, know where that is: native/console/short_addresses.cpp.
#pragma once

#if __SIZEOF_POINTER__ == 4
#define SHORT_POINTER(type) type *
#define SHORT_ADDRESS(pointer) ((unsigned long)(pointer))
#define FROM_SHORT_ADDRESS(type, number) ((type *)(number))
#elif defined(__cplusplus)
unsigned int short_address(const volatile void *pointer);      // 0 for 0. An address outside of that memory has no number: stops the program
void *from_short_address(unsigned int number);

// A pointer with 32 bits, for the records that a chip or a file has: it becomes a real one as soon as somebody uses it.
template <class t_type> struct s_short_pointer
{
	unsigned int number;
	s_short_pointer() = default;
	s_short_pointer(t_type *pointer) : number(short_address(pointer)) {}
	operator t_type *() const { return (t_type *)from_short_address(number); }
	template <class t_other> explicit operator t_other *() const { return (t_other *)from_short_address(number); }
	t_type *operator->() const { return *this; }
	void operator+=(int count) { number += count * (unsigned int)sizeof(t_type); }     // also turns an offset, as a file has it, into an address
};

#define SHORT_POINTER(type) s_short_pointer<type>
#define SHORT_ADDRESS(pointer) short_address(pointer)
#define FROM_SHORT_ADDRESS(type, number) ((type *)from_short_address(number))
#endif
// These two are all that a library in C has of the words here with 64 bits
#define ADDRESS_BITS(pointer, mask) ((unsigned long)(size_t)(pointer) & (mask))
#define LOWER_HALF(pointer) ((unsigned long)(size_t)(pointer))
