"""What the tests have to know of the way in which the original's graphics library was linked with the game, and what stands for the game's own part of it.

The original was built in one link, so the linker chose where a function gets its arguments: some come in registers, and some that the function does not use
do not come at all. PLACES says so for each function that the tests call and that does not simply have all of them on the stack.

And some functions of the library stand only in line in the game's functions: those of inlined.cpp and palette.cpp of src/d3d8. They are built for the
emulator around the original, with the calling conventions of the old compiler. For the tests they stand for the game: they call the original's functions and
read and write its variables. Where one of these gets arguments in registers, a few instructions between the two bring them there
(native/tests/around_the_original.py)."""
import functools
import os
import re

import build
from around_the_original import PLACE, bare_name, compile_for_the_original, link, load
from beside import AT, MEMORY_OF_THE_GAME, VARIABLES
from console_memory import KERNEL

# those of its variables that the game uses, too, with the name by which the linker knows each: include/d3d8_lib.h
OF_THE_LINKER = {'g_stage_states': 'data_404dd0', 'g_device': 'data_404fe0', 'g_current_device': 'data_407488', 'g_changes': 'data_407490',
                 'g_render_states': 'data_407498', 'g_shader_constants': 'data_407738', 'g_segment_size': 'data_408648'}
SHARED = {name: build.LIBRARIES['d3d8'].more_places[linker] for name, linker in OF_THE_LINKER.items()}
# where each argument goes, in the order of the source: a register, `stack`, or `-` for one that is not passed
PLACES = {
    'Direct3D_CreateDevice': '- - - eax stack ecx',
    'D3DDevice_Reset': 'ebx',
    'D3DDevice_Swap': 'eax',
    'D3DDevice_SetSoftDisplayFilter': 'esi',
    'd3d_set_flicker_filter': 'esi',
    'd3d_kick': 'edx',
    'd3d_kick_and_wait': 'esi',
    'd3d_make_space': 'stack eax',
    'D3DDevice_BeginPush': 'esi',
    'd3d_wait_for_resource': 'eax',
    'D3DResource_IsBusy': 'ecx',
    'd3d_create_level_surface': 'eax edi stack stack',
    'd3d_make_format': 'eax edx' + ' stack' * 8,
    'd3d_describe_level': 'edi ebx esi',
    'D3DDevice_SetRenderTargetFast': 'stack ebx -',
    'd3d_push_viewport': 'esi eax',
    'D3DDevice_SetTexture': 'eax stack',
    'D3DDevice_SetPalette': 'eax stack',
    'd3d_set_stage_state': 'eax edx ecx',
    'D3DDevice_SetTextureStageState_TexCoordIndex': 'esi stack',
    'D3DDevice_SetTextureStageState_BumpEnv': 'eax stack stack',
    'D3DDevice_SetTextureStageState_BorderColor': 'eax ebx',
    'D3DDevice_SetTextureStageState_ColorKeyColor': 'eax ebx',
    'D3DDevice_SetRenderState_Simple': 'ecx edx',
    'D3DDevice_SetPixelShader': 'eax',
    'd3d_load_shader': 'eax stack',
    'd3d_select_shader': 'eax ebx',
    'D3DDevice_SelectVertexShaderDirect': 'ecx eax',
    'D3DDevice_SetShaderConstantMode': 'eax',
    'D3DDevice_SetVertexShaderConstant1_3f71d0': 'ecx edx',
    'D3DDevice_SetVertexShaderConstant1_3f7230': 'ecx edx',
    'D3DDevice_SetVertexShaderConstant4_3f7280': 'ecx edx',
    'D3DDevice_SetVertexShaderConstants_3f7330': 'ecx edx stack',
    'd3d_set_vertex_constants': 'ebx edx eax',
    'd3d_set_matrix': 'eax edx',
    'D3DDevice_DrawVertices': 'stack ecx eax',
    'D3DDevice_SetVertexData4f': 'edi stack stack stack stack',
    'D3DDevice_EndVisibilityTest': 'eax',
    'D3DDevice_GetVisibilityTestResult': 'eax stack edx',
    's_device::close': 'eax',
    's_miniport::load_gamma': 'eax edx',
    's_miniport::set_alarm': 'eax stack stack stack',
    's_miniport::save_graphics_channel': 'ecx stack'}
IN_REGISTERS = {name: places.split() for name, places in PLACES.items()}         # in the form for around_the_original.link
SOURCES = ('inlined.cpp', 'palette.cpp')
# a variable of the library that inlined.cpp defines. Here that is the original's
DEFINED = ('dword g_index_data; ', 'extern dword g_index_data; ')
# the functions and variables of the original by name
KNOWN = {**VARIABLES, **AT, **SHARED, **{linker: SHARED[name] for name, linker in OF_THE_LINKER.items()}, **MEMORY_OF_THE_GAME}


def functions_in(where, defined=re.compile(r'[_@]\w+(@\d+)?$|\?\w+@(s_\w+)?@')):
    """The addresses of the functions in a program by their names in the source, methods with their class. Those of a namespace are left out, because one of
    them has the name of another function."""
    found = {}
    for symbol, address in where.items():
        method = re.match(r'\?(\w+)@(s_\w+)@@', symbol)
        if defined.match(symbol):
            found[f'{method[2]}::{method[1]}' if method else bare_name(symbol)] = address
    return found


def copy_sources(folder):
    """Copies these sources to a folder, changed so that all variables are those of the original. Returns the paths."""
    paths = [os.path.join(folder, source) for source in SOURCES]
    for path in paths:
        build.write_if_new(path, open(os.path.join(build.ROOT, 'src', 'd3d8', os.path.basename(path)), encoding='utf-8').read().replace(*DEFINED))
    return paths


@functools.lru_cache(None)
def build_game_side(kernel):
    """Builds these functions. kernel: the names of the functions that the test answers for, in the order of KERNEL. Returns the path of the program and their
    addresses."""
    folder = os.path.join(build.OUT, 'original-d3d8')
    paths = [os.path.join(build.HERE, 'console', 'without_system.cpp'), *copy_sources(folder)]
    known = {**{name: KERNEL + 16 * number for number, name in enumerate(kernel)}, **KNOWN}
    program, where = link(folder, 'game_side', compile_for_the_original('d3d8', paths, folder), known, places=IN_REGISTERS)
    return program, functions_in(where)


def load_game_side(side, built, place=PLACE):
    """Puts them into the memory of an emulator. built: what build_game_side() gives. Returns their addresses by name."""
    program, found = built
    load(side, program, place)
    return found
