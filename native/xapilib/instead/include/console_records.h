//== in front
// What the kernel knows of the processor and of the running thread. A port defines these three.
extern struct s_processor g_processor;
extern "C" { extern unsigned char g_interrupt_level; }
//== current_processor, all of it
	return &g_processor;
//== current_irql, all of it
	return g_interrupt_level;
