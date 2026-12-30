// Calls of functions with the values of a message, for a processor with 64 bits and for an ARM: there a float goes another way than a number, so a call has to
// follow the declaration of the function. Begin with caller_of.
#pragma once

// The number of the value with which an argument begins. A record has as many values as it fills, everything else has one.
template <class... t_parameters> int place_of_argument(int argument)
{
	const size_t sizes[] = { sizeof(t_parameters)..., 0 };
	int place = 0;
	for (int i = 0; i < argument; i++)
		place += (int)((sizes[i] + sizeof(size_t) - 1) / sizeof(size_t));
	return place;
}

// The places of the arguments in a message: s_places_up_to<3>::made is s_places<0, 1, 2>.
template <int... places> struct s_places {};
template <int count, int... places> struct s_places_up_to : s_places_up_to<count - 1, count - 1, places...> {};
template <int... places> struct s_places_up_to<0, places...> { typedef s_places<places...> made; };

// Calls the function. Each argument is read as its parameter wants it: a float comes as a number, by its bits.
template <class t_result, class... t_parameters, int... places>
size_t call_typed(t_result (*function)(t_parameters...), const size_t *values, s_places<places...>)
{
	return (size_t)function(*(t_parameters *)&values[place_of_argument<t_parameters...>(places)]...);
}

template <class... t_parameters, int... places>
size_t call_typed(void (*function)(t_parameters...), const size_t *values, s_places<places...>)
{
	function(*(t_parameters *)&values[place_of_argument<t_parameters...>(places)]...);
	return 0;
}

template <class t_result, class... t_parameters> size_t call_as_declared(void *function, const size_t *values)
{
	return call_typed((t_result (*)(t_parameters...))function, values, typename s_places_up_to<sizeof...(t_parameters)>::made());
}

// Returns what calls a function with these parameters.
template <class t_result, class... t_parameters> t_caller caller_of(t_result (*)(t_parameters...)) { return call_as_declared<t_result, t_parameters...>; }
