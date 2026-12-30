//== in front
// What the original finds behind fs: the kernel's record of the processor and the interrupt level; and the header of the running program. A port defines the two
// records, if one of its libraries asks for them; native/console/deferred_calls.cpp has the interrupt level.
extern struct s_processor g_processor;
extern struct s_executable g_executable;
extern unsigned char g_interrupt_level;
//== current_processor, all of it
	return &g_processor;
//== current_irql, all of it
	return g_interrupt_level;
//== #define k_executable_base
#define k_executable_base (&g_executable)
