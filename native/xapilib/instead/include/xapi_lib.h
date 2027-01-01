//== in front
struct _ETHREAD;
extern "C" { extern struct _ETHREAD *g_running_thread; }
//== current_thread, all of it
	return g_running_thread;
