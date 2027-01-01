"""Expected output of dsound/in_a_program.cpp for both sound test modes."""
from beside import cases


@cases(1, program='in_a_program')
def in_a_program(o, r, turn):
    """The long packet has 1,000 blocks of 64 samples. The mixer truncates each positive level one step below the input."""
    return 'the program', b'', [('words', b'a sound: left 7999 to 7999, right 0 to 0\n'
                                          b'two channels: left 7999 to 7999, right 7999 to 7999\n'
                                          b'its echo: left 0 to 0, right 3999 to 3999\n'
                                          b'a long packet: 64000 samples of the same level\n'
                                          b'two threads: left 999 to 999, right 1999 to 1999\n')]
