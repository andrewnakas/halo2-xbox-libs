//== in front
unsigned int read_processor_clock();          // native/d3d8/console/others.cpp
void debugger_stops();
//== s_miniport::read_processor_clock, all of it
	return ::read_processor_clock();
//== report_error
	debugger_stops();
