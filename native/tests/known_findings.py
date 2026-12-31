"""What the checks of clang name in the runs and what stays as it is, with the reason. native/run_tests.py takes anything else that they name for a failure:
docs/NATIVE_TESTS.md says how they are asked."""

# the file, a piece of the line in which run_tests.py names the place, and why it stays
KNOWN = [
    ('src/xonline/storage_lookup.cpp', 'stack-buffer-overflow in storage_lookup_run',
     'as in the original too much is copied out of a record, see the comment there: what lies behind it comes along'),
    ('src/bink/memory.c', 'memory is lost that was taken in movie_memory_allocate',
     'as in the original the pictures of a film stay allocated when there is no memory for the file, see movie_open in src/bink/movie.c'),
    ('src/other/heap_find.cpp', "member call on null pointer of type 'c_page'",
     'as in the original a method is called without an object, see the comment there: it does not use the object'),
]


def reason_for(line):
    """Why this may stay, or an empty string if nobody has said so."""
    return next((reason for file, piece, reason in KNOWN if file in line and piece in line), '')
