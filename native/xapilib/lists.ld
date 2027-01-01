/* Puts the lists of the base library together, for a program of your own: functions that run at the start, those that do the work of XLaunchNewImageA, and, if
   the program has the C library (crt), too, those that run at the end. The first and the last entry of each, which are 0, are in startup.cpp, launch.cpp and
   src/libcmt/program_end.cpp. A linker that does not know this file may put the last one in front of the first one. The constructors of your own program are
   in none of these lists: your compiler has its own way to run them. Windows wants the section at a multiple of 4,096. */
SECTIONS
{
	.base_lists ALIGN(0x1000) :
	{
		KEEP(*(list..CRT$RIA)) KEEP(*(list..CRT$RI[B-Y]*)) KEEP(*(list..CRT$RIZ))
		KEEP(*(list..CRT$XIA)) KEEP(*(list..CRT$XI[B-Y]*)) KEEP(*(list..CRT$XIZ))
		KEEP(*(list..CRT$XCA)) KEEP(*(list..CRT$XC[B-Y]*)) KEEP(*(list..CRT$XCZ))
		KEEP(*(list..CRT$XPA)) KEEP(*(list..CRT$XP[B-Y]*)) KEEP(*(list..CRT$XPZ))
		KEEP(*(list..CRT$XTA)) KEEP(*(list..CRT$XT[B-Y]*)) KEEP(*(list..CRT$XTZ))
		KEEP(*(list.LAUNCH$A)) KEEP(*(list.LAUNCH$[B-Y]*)) KEEP(*(list.LAUNCH$Z))
	}
}
INSERT AFTER .data;
