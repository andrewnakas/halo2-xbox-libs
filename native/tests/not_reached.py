"""The functions of the original that no run reaches, in groups, and why it is not worth a run. `native/run_tests.py --reach` counts them apart from those that
only wait for one. When a run reaches one after all, --reach says so and ends with 1: then its name has to go from this list.

A word is the name of a function as docs/RENAMES.tsv has it, or a pattern: `frame_handler.cpp/*` is all of that file, `function_375*` all with such a name.
docs/NATIVE_TESTS.md says what stands in the ways through the other functions that no run takes."""
import fnmatch

NOT_REACHED = {
    'bink': [
        ('imitates a slower drive: waits after each read. Nothing in the executable sets a rate for it', 'movie_file_slow_down'),
    ],
    'd3d8': [
        ('stops in the debugger, and nothing calls it', 'd3d_end_mmx_and_stop'),
    ],
    'dsound': [
        ('event objects at places of a buffer: no function here can set them, so the list of them is always empty',
         'c_hardware_buffer::pass_events c_hardware_buffer::signal_stop_events'),
        ('the deferred procedure of the sound output: the library always opens the output so that its interrupt itself goes on to the next block',
         'c_output::take_interrupts output_take_interrupts c_output::finish_interrupts output_dpc'),
        ('lets a channel of the output begin in the middle of a block: the library always starts them where they are', 'c_output_channel::seek'),
        ('for whoever deletes an object through its base class, or calls it through its second one. Nothing does, and each compiler makes its own',
         'function_37cdaf function_384b13 function_3824cf function_3806a3 function_37be51 function_3321cd function_37b184 function_37b18e'),
    ],
    'imports': [
        ('jumps into the kernel, for which the test answers: those that the online service calls, and one for exceptions', 'RtlUnwind_36d1dc Xc*_36d*'),
    ],
    'initializers': [
        ('make objects of the game and records of the physics library, or take them apart at the end. A port that builds the game gets them from its compiler',
         'game_objects.cpp/* havok_classes.cpp/* havok_objects.cpp/* online_requests.cpp/* register_objects.cpp/* simulation_entities.cpp/*'),
    ],
    'libcmt': [
        ('how the old compiler throws and catches an exception of C++. Each compiler has its own way, and no library here throws one but `new`',
         'exception_ends.cpp/* exception_objects.cpp/* frame_handler.cpp/* _JumpToContinuation _CallMemberFunction0 _UnwindNestedFrames ___CxxFrameHandler '
         'catch_guard_handler _CallSETranslator translator_guard_handler _GetRangeOfTrysToCheck _CreateFrameInfo IsExceptionObjectToBeDestroyed '
         '_FindAndUnlinkFrame _CallCatchBlock2'),
        ('the letters VC20XC00 in front of a handler, and one more mark: code that never runs', 'handler_signature function_322035'),
        ('the end of a `__finally` for an exception that passes through: gives a lock back. The usual way leads into the middle of it',
         'function_32668c function_324408 function_324cde function_3213d4 function_32439c function_321c1a function_321cb7 function_325280 function_3261b8'),
        ('for a character with a locale, or for a file that is made longer: the program has neither', '_isctype _setmode_lk'),
        ('asks the program about an error of the mathematics. Only for a program with a matherr of its own, and this one has none', '_umatherr'),
        ('entries for functions of the mathematics that the program does not have',
         'math_drop_under_invalid __rtnospopde math_one_of_two __check_overflow_exit math_overflow_of_two'),
        ('for a sign, for which every caller has its own code', '_positive'),
        ('when a virtual function has no body, printing has no floating point numbers, or the kernel has no memory for a lock at the start',
         '_purecall float_not_loaded _mtdeletelocks'),
    ],
    'other': [
        ('cleans up after an exception, for the old compiler; and the functions that only these call', 'function_375* function_376* function_32ef?0'),
        ('for whoever deletes an object through its base class. Nothing does, and each compiler makes its own',
         '??_Gc_area_source@@UAEPAXI@Z ??_Gc_front_end@@UAEPAXI@Z'),
        ('the end of an object that lives as long as the program. Each compiler makes its own', '_$E2 _$E5'),
    ],
    'xapilib': [
        ('changes the table of the processor that says where code may be: only the kernel may do that', '_XapiChangeCodeSelectorLimit@8'),
        ('the end of a `__finally` for an exception that passes through: gives a lock back. The usual way leads into the middle of it',
         'function_2d4def function_2d4fe9'),
    ],
    'xnet': [
        ('runs a piece of machine code that a real server sends', 'run_server_code'),
        ('frees packets without a word to their owners. Its two callers have released all of them before', 's_packet_list::free_all'),
    ],
    'xpp': [
        ('for the remote control for films, the second kind of input device', 'input_new_data'),
        ('for a sound that breaks off, and for requests that no driver here sends or takes back',
         'ohci_stop_isochronous ohci_get_endpoint_state ohci_unlink_control_request ohci_unlink_bulk_request ohci_unlink_interrupt_request ohci_flush_endpoint'),
    ],
    'xvoice': [
        ('music in the codec for speech. The tables of functions for it are empty in this executable: so the encoder takes no format with music, and the decoder '
         'ends with an error at the first piece of it',
         'decoder_step_last_music decoder_check_music_flush decoder_restart_music encoder_blend_music_into_speech encoder_prime_post_filter '
         'encoder_prime_speech encoder_reset_last_lsf speech_music_joints.c/*'),
        ('a hint for the cache, which nothing gives', 'prefetch_to_all_caches'),
    ],
}


def listed(library, functions):
    """The addresses of the functions on the list. functions: address -> (name, file) of all in the library. A word that fits none is an error."""
    found = set()
    for _, words in NOT_REACHED.get(library, ()):
        for word in words.split():
            fitting = {address for address, (name, file) in functions.items() if fnmatch.fnmatchcase(f'{file}/{name}' if '/' in word else name, word)}
            if not fitting:
                raise ValueError(f'native/tests/not_reached.py has {word}, which is no function of {library}')
            found |= fitting
    return found
