"""The emulator for beside.py. Only tests that call the original need Unicorn and the game."""
from beside import AT
import original  # (in_c/tests/original.py)
import ported  # (in_c/tests/ported.py)
import unicorn

CALLBACKS = original.RETURN + 0x100         # addresses of functions that only the test has; each takes 16 bytes
# the functions and variables of the kernel by name: where the executable has the address of each
IMPORTS = {name.lstrip('@').split('@')[0]: place for place, name in original.image.IMPORTS.items()}


class Emulator(original.Original):
    """The original, whose functions for memory are answered here: fresh memory is full of the byte cd, or of 0 where the function promises that. Each
    case finds the variables as they are when the game starts, and each group of cases gets an emulator of its own."""
    control = original.CONTROL_WORD               # with which the coprocessor begins
    variables = b''                               # what is in the sections with the variables, from the address `first_variable` on

    @staticmethod
    def prepare():
        """Runs once before the emulators start side by side: for one that needs something built."""

    def __init__(self):
        super().__init__()
        self.replace(AT['calloc'], lambda a: self.allocate(a(0) * a(1), clear=True))
        self.replace(AT['free'], lambda a: 0)
        sections = {name: (address, address + size) for name, address, size, _, _ in original.image.SECS}
        self.first_variable = sections['.data'][0]
        self.variables = self.read(self.first_variable, sections['BINKDATA'][1] - self.first_variable)
        # nothing may change the code and the constants, which come before the variables
        self.uc.mem_protect(original.IMAGE_FIRST, self.first_variable // 0x1000 * 0x1000 - original.IMAGE_FIRST, unicorn.UC_PROT_READ | unicorn.UC_PROT_EXEC)

    def call(self, *arguments, **options):
        return super().call(*arguments, **{'control': self.control, **options})

    def forget(self):
        """Frees all memory and the addresses of callback(), and puts the variables back."""
        super().forget()
        self.callbacks = 0
        if self.variables:
            self.write(self.first_variable, self.variables)

    def allocate(self, size, clear=False):
        """Gives out memory. Nothing is ever taken back before forget()."""
        return self.place((b'\0' if clear else b'\xcd') * size, align=16) if size else self.place(b'\0', align=16)

    def callback(self, function, pops):
        """Has a Python function answer calls of the original. Returns the address to give it, see Original.replace."""
        address = CALLBACKS + 16 * self.callbacks
        self.callbacks += 1
        self.replace(address, function, pops)
        return address
