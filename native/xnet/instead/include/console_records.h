//== in front
// The kernel's block for the processor and the header of the running program: records of ours in native/xnet/console/system.cpp.
extern struct s_processor g_processor;
extern struct s_executable g_executable;
extern unsigned char g_interrupt_level;
//== current_processor, all of it
	return &g_processor;
//== current_irql, all of it
	return g_interrupt_level;
//== #define k_executable_base
#define k_executable_base (&g_executable)
