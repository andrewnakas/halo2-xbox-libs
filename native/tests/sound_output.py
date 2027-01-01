from beside import cases


@cases(1, program='in_a_program')
def in_a_program(o, r, turn):
    """What native/dsound/in_a_program.cpp hears, which has threads and memory of its own. The original has no part in this: the words follow from what the
    program plays, 1,000 blocks of 64 samples in the long packet. Each sample is one step below its level because the mixer cuts off what is behind the point."""
    return 'the program', b'', [('words', b'a sound: left 7999 to 7999, right 0 to 0\n'
                                          b'two channels: left 7999 to 7999, right 7999 to 7999\n'
                                          b'its echo: left 0 to 0, right 3999 to 3999\n'
                                          b'a long packet: 64000 samples of the same level\n'
                                          b'two threads: left 999 to 999, right 1999 to 1999\n')]
