/* Puts the two lists of the USB library together, for a program of your own: the drivers, and the kinds of input devices. Those of the library, and the
   ends, are in variables.cpp. One of your own goes in between: put a pointer to it into the section list.DRIVERS$M or list.INPUTS$M. Windows wants the
   section at a multiple of 4,096. */
SECTIONS
{
	.usb_lists ALIGN(0x1000) :
	{
		KEEP(*(list.DRIVERS$A)) KEEP(*(list.DRIVERS$M*)) KEEP(*(list.DRIVERS$Z))
		KEEP(*(list.INPUTS$A)) KEEP(*(list.INPUTS$M*)) KEEP(*(list.INPUTS$Z))
	}
}
INSERT AFTER .data;
