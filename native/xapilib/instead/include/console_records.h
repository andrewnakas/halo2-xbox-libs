//== in front
// What the kernel knows of the processor and of the running thread, and the header of the running program. A port defines these four.
extern struct s_processor g_processor;
extern struct s_executable g_executable;
extern "C" { extern unsigned char g_interrupt_level; }
//== current_processor, all of it
	return &g_processor;
//== current_irql, all of it
	return g_interrupt_level;
//== #define k_executable_base
#define k_executable_base (&g_executable)
