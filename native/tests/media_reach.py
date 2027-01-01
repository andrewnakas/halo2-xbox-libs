"""List functions that the three native media programs never enter. Count each definition once."""
import collections
import os
import shutil
import subprocess

import build


LIBRARIES = 'bink', 'wmadec', 'xvoice'
UNCALLED = 'No call yet'
TABLE = 'Game table'
DEVICE = 'Device'
MUSIC = {'decoder_step_last_music', 'decoder_check_music_flush', 'decoder_restart_music', 'encoder_blend_music_into_speech',
         'encoder_prime_post_filter', 'encoder_prime_speech', 'encoder_reset_last_lsf', 'decoder_step_music', 'decoder_read_last_music_bit',
         'convert_samples'}


def reason(file, name):
    """The first missing input or caller. A missing caller may be in the player itself."""
    if file.endswith('fftsg.c'):
        if name in ('cdft', 'ddst', 'dfct', 'dfst', 'dstsub'):
            return UNCALLED, 'The player uses real and cosine transforms. The other transforms have no movie caller.'
        return UNCALLED, 'No transform request selects these lengths or directions.'
    if name == 'movie_file_slow_down':
        return UNCALLED, 'The player has no setter for the simulated drive rate.'
    if name in ('gray_16_table', 'gray_pixel_from_table'):
        return UNCALLED, 'No player surface selects this alternate gray converter.'
    if '/bink/convert' in file:
        return UNCALLED, 'No copy requests the matching surface, crop, scale or gray mode.'
    if file.endswith(('bink/transform.c', 'bink/block_reader.c', 'bink/plane_decoder.c', 'bink/lists.c')):
        return UNCALLED, 'The packed tiles omit these symbol orders, transforms or differences.'
    if file.endswith(('bink/worker.c', 'bink/movie.c', 'bink/track_decoder.c')):
        return UNCALLED, 'The movie and its track requests omit these player or worker actions.'
    if name == 'asf_read_extra':
        return TABLE, 'The identifier of this private ASF object has no public value.'
    if name == 'asf_read_protection':
        return UNCALLED, 'Outside the clear audio tests.'
    if name in ('decoder_return_zero', 'decoder_read_own_data'):
        return UNCALLED, 'The file API always supplies a reader and skips the optional setup result.'
    if name == 'bits_read_last':
        return UNCALLED, 'No requested value needs a refill with one to three bytes left.'
    if name == 'drop_samples':
        return UNCALLED, 'The blocks already trim their leading samples before handing out PCM.'
    if name == 'hand_over':
        return UNCALLED, 'The native stereo writer uses the C substitute in native/wmadec/rest.c.'
    if file.endswith(('wmadec/audio_file.cpp', 'wmadec/asf_header.c')):
        return UNCALLED, 'No request for these file, queue or metadata operations.'
    if '/wmadec/' in file or file.endswith('dsound/audio_decoder.c'):
        return UNCALLED, 'These block, spectrum or output cases need other packets or buffer sizes.'
    if file.endswith('speech_music_joints.c') or name in MUSIC:
        return UNCALLED, 'The speech library has no music codec callbacks.'
    if name == 'stream_fetch_bits':
        return UNCALLED, 'Speech packets supply the kind bit without a separate refill.'
    if file.endswith('chat_phases.c') and name in ('harmonics_split_phases', 'harmonics_get_step', 'harmonics_get_offset'):
        return UNCALLED, 'Chat always preserves the phase.'
    if file.startswith('in_c/xvoice/fft'):
        return UNCALLED, 'The voice codecs select only certain transform lengths.'
    if file.startswith('in_c/xvoice/vector'):
        return UNCALLED, 'The codecs use only some vector types and operations.'
    if name in ('two_pulse_code', 'two_pulse_search'):
        return UNCALLED, 'No selected window mode has a half frame without an epoch.'
    if '/chat_' in file:
        return UNCALLED, 'No chat input selects these frame, pitch or filter operations.'
    return UNCALLED, 'No speech input selects these coding, synthesis or filter operations.'


def inventory(library, functions):
    """Combine copies in different objects, keeping file-local names separate."""
    counts = collections.Counter()
    source = os.path.join(build.OUT, 'sources', library)
    for function in functions:
        path = function['filenames'][0]
        file = os.path.relpath(path, source)
        if not file.startswith('src/'):
            file = os.path.relpath(path, build.ROOT)
        if file.startswith(('src/', 'in_c/')) and file.endswith(('.c', '.cpp')):
            counts[file, function['name'].split(':')[-1]] += function['count']
    if not counts or not any(counts.values()):
        raise RuntimeError(f'No counts for {library}')
    missing = sorted(key for key, count in counts.items() if not count)
    names = [name for _, name in missing]
    if names and shutil.which('c++filt'):
        names = subprocess.run(['c++filt', '-p'], input='\n'.join(names), capture_output=True, text=True, check=True).stdout.splitlines()
    groups = collections.defaultdict(lambda: collections.defaultdict(list))
    for (file, _), name in zip(missing, names):
        groups[reason(file, name)][file].append(name)
    print(f'{library}   {len(missing)} of {len(counts)} functions uncalled')
    for kind in (TABLE, DEVICE, UNCALLED):
        count = sum(len(names) for (group, _), files in groups.items() if group == kind for names in files.values())
        print(f'  {kind}   {count}')
        for (group, why), files in sorted(groups.items()):
            if group == kind:
                print('   ', why)
                for file, names in files.items():
                    print('     ', file, ' '.join(names))
    if library == 'bink':
        sound_device()


def sound_device():
    """The Bink program installs its own sound callbacks. The device code is linked separately."""
    with open(os.path.join(build.ROOT, 'docs', 'files', 'bink.txt')) as files:
        row = next(line for line in files if line.startswith('sound_output.c:'))
    addresses = set(row.partition('|')[0].split()[1:])
    with open(os.path.join(build.ROOT, 'docs', 'words', 'bink.txt')) as words:
        names = [line.split()[1] for line in words if line.split() and line.split()[0] in addresses]
    print(f'  Outside this build   {len(names)} device functions')
    print('    The Bink program collects sound itself. The separate dsound smoke test plays no movie.')
    print('      src/bink/sound_output.c', ' '.join(names))
