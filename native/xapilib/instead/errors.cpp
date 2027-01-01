//== in front
extern "C" void debugger_prints(const struct _STRING *text);      // of the port: writes a text where somebody can read it, or does nothing
//== OutputDebugStringA
	debugger_prints(&string);
