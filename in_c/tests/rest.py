"""The assembly of the libraries that have nothing to write in C."""
LIBRARY = ''
KERNEL = 'a jump to a function of the kernel; in C a plain call'
WITHOUT = {**{0x2d6f84 + 6 * i: KERNEL for i in range(5)}, **{0x36d1dc + 6 * i: KERNEL for i in range(10)},
           0x2d6434: 'changes the processor\'s table of memory segments'}
GROUPS = []
