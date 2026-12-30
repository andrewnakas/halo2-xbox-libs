//== in front
extern "C" unsigned long long read_time_stamp();      // of the port: a fast counter; QueryPerformanceFrequency says how often it counts in a second
//== QueryPerformanceCounter
	counter->QuadPart = read_time_stamp();
