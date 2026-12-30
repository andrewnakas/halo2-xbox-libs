// A pointer to a method that is as long as an address, for the network library and for the unpacking of downloads; read after port.h in front of their sources.
//
// gcc and clang make two addresses of such a pointer, the old compiler one, and the records of packets count on that. So build.py puts this one in the
// place of each: `void (c_stack::*name)(s_timer *)` becomes `s_method_pointer<c_stack, void(s_timer *)> name`. It keeps the address of the function; that
// is all there is to a pointer to a method that is not virtual. It is called in the same way.
#pragma once

template <class t_class, class t_function> struct s_bound_method;
template <class t_class, class t_result, class... t_arguments> struct s_bound_method<t_class, t_result(t_arguments...)>
{
	t_class *object;
	size_t address;
	t_result operator()(t_arguments... arguments) const
	{
		// the compiler's own pointer begins with the address: so it is called as each system wants it, on Windows with the object in a register
		t_result (t_class::*method)(t_arguments...) = 0;
		memcpy(&method, &address, sizeof(address));
		return (object->*method)(arguments...);
	}
};
template <class t_class, class t_function> struct s_method_pointer
{
	size_t address;        // 0 = none
	s_method_pointer() = default;
	s_method_pointer(int) : address(0) {}
	template <class t_other> s_method_pointer(t_other t_class::*method) { memcpy(&address, &method, sizeof(address)); }
	template <class t_other> explicit s_method_pointer(const s_method_pointer<t_class, t_other> &other) : address(other.address) {}
	explicit operator bool() const { return address != 0; }
	bool operator==(const s_method_pointer &other) const { return address == other.address; }
	bool operator!=(const s_method_pointer &other) const { return address != other.address; }
};
template <class t_class, class t_function> inline s_bound_method<t_class, t_function> operator->*(t_class *object,
	const s_method_pointer<t_class, t_function> &method)
{
	s_bound_method<t_class, t_function> bound = { object, method.address };
	return bound;
}
