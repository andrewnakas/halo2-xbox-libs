//== in front
// What the kernel knows of the processor and of the running thread: console_records.h of native/instead/include, xapi_lib.h of native/xapilib/instead/include.
struct _ETHREAD;
extern unsigned char g_interrupt_level;
extern "C" { extern struct _ETHREAD *g_running_thread; }
//== current_irql, all of it
	return g_interrupt_level;
//== current_thread, all of it
	return (s_kernel_thread *)g_running_thread;
