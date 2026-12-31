"""What the graphics chip is told, in words. METHODS says for each method of the chip's object for drawing what its values mean; the names are the public
ones of nouveau and xemu, without their beginning NV097_. words_of turns an entry of the list (game.py) into lines."""
import os
import re
import struct

import entries
from beside import VARIABLES
from graphics_console import SHARED

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

COMPARE = dict(enumerate(('never', 'if less', 'if equal', 'if less or equal', 'if greater', 'if not equal', 'if greater or equal', 'always')))
CHOICES = {
    'yes': {0: 'no', 1: 'yes'},
    'compare': {0x200 + number: word for number, word in COMPARE.items()},
    'compare_shadow': COMPARE,
    'factor': {0: '0', 1: '1', 0x300: 'the color', 0x301: '1 - the color', 0x302: 'alpha', 0x303: '1 - alpha', 0x304: 'alpha of the target',
               0x305: '1 - alpha of the target', 0x306: 'the color of the target', 0x307: '1 - the color of the target',
               0x308: 'alpha, but 1 - alpha of the target at most', 0x8001: 'the constant color', 0x8002: '1 - the constant color',
               0x8003: 'the constant alpha', 0x8004: '1 - the constant alpha'},
    'equation': {0x8006: 'the sum', 0x8007: 'the smaller one', 0x8008: 'the larger one', 0x800a: 'new - old', 0x800b: 'old - new',
                 0xf005: 'old - new, with a sign', 0xf006: 'the sum, with a sign'},
    'change': {0: 'becomes 0', 0x1e00: 'stays', 0x1e01: 'becomes the reference', 0x1e02: 'one more, 255 at most', 0x1e03: 'one less, 0 at least',
               0x150a: 'all bits turned round', 0x8507: 'one more, after 255 comes 0', 0x8508: 'one less, after 0 comes 255'},
    'side': {0x404: 'the front', 0x405: 'the back', 0x408: 'both'},
    'turn': {0x900: 'clockwise', 0x901: 'counterclockwise'},
    'fill': {0x1b00: 'their corners', 0x1b01: 'their edges', 0x1b02: 'filled'},
    'shade': {0x1d00: 'one color for the whole triangle', 0x1d01: 'blended between the corners'},
    'fog': {0x2601: 'linear', 0x800: 'exponential', 0x801: 'exponential with the square'},
    'coordinates': {0: 'from the vertex', 0x2400: 'the place as the viewer sees it', 0x2401: 'the place in the object', 0x2402: 'as in a mirror ball',
                    0x8511: 'the normal', 0x8512: 'the reflection'},
    'begin': {0: 'the end', **dict(enumerate(('points', 'lines', 'a closed line', 'a line through all', 'triangles', 'a strip of triangles',
                                              'a fan of triangles', 'quads', 'a strip of quads', 'a polygon'), 1))},
    'pipeline': {4: 'the fixed rules', 6: 'the program'},
    'logic': dict(enumerate(('0', 'and', 'and, the old turned round', 'the new', 'and, the new turned round', 'the old', 'xor', 'or', 'neither', 'equal bits',
                             'the old turned round', 'or, the old turned round', 'the new turned round', 'or, the new turned round', 'not both', '1'), 0x1500)),
}
STAGE_PROGRAMS = {0: 'none', 1: 'flat', 2: 'volume', 3: 'cube', 4: 'the coordinates as a color', 5: 'cuts the pixel off', 6: 'bump', 7: 'bump with luminance',
                  10: 'depth from dot products', 13: 'volume by dot products', 14: 'cube by dot products', 15: 'alpha and red of another as coordinates',
                  16: 'green and blue of another as coordinates', 17: 'dot product', 18: 'cube by dot products, one viewer'}
EDGES = {1: 'repeats', 2: 'mirrored', 3: 'the last pixel goes on', 4: 'border color', 5: 'the last pixel and the border blend'}
SURFACES = {1: 'x1r5g5b5', 3: 'r5g6b5', 4: 'x8r8g8b8', 8: 'a8r8g8b8', 9: 'b8', 10: 'g8b8'}
VERTEX_TYPES = {0: 'a color', 1: 'numbers of 16 bits, -1 to 1', 2: 'floats', 4: 'bytes, 0 to 1', 5: 'numbers of 16 bits',
                6: 'three numbers of 11, 11 and 10 bits'}
# software commands, by the lowest five bits
SOFTWARE = {5: 'wake whoever waits for a fence', 6: 'call a function of the game', 7: 'call a function of the game, now that all is drawn',
            8: 'switch the noise for DXT1', 9: 'write a register', 11: 'nothing', 12: 'change what a recorded push buffer uses, counted',
            13: 'change what a recorded push buffer uses, by its number', 14: 'change what a recorded push buffer uses'}


# ---- how values are read

def as_float(value):
    return f'{struct.unpack("<f", struct.pack("<I", value))[0]:.7g}'


def span(value):
    return f'{value >> 16} from {value & 0xffff}'


def edges(value):
    names = [f'{axis}: {EDGES.get(value >> shift & 15, "?")}' for axis, shift in (('across', 0), ('down', 8), ('deep', 16))]
    return ', '.join(names) + (f', coordinates that go round: {value & 0xf0f0f0:06x}' if value & 0xf0f0f0 else '')


def texture_format(value):
    kind = 'cube' if value & 4 else {1: 'line', 2: 'flat', 3: 'volume'}.get(value >> 4 & 15, '?')
    size = ' x '.join(str(1 << (value >> shift & 15)) for shift in (20, 24, 28))
    return f'{kind}, format {value >> 8 & 0xff:02x}, {size}, {value >> 16 & 15} levels' + ('' if value & 8 else ', with a border')


def surface_format(value):
    layout = 'swizzled' if value >> 8 & 15 == 2 else 'line by line'
    size = f', {1 << (value >> 16 & 0xff)} x {1 << (value >> 24)}' if value >> 8 & 15 == 2 else ''
    depth = {1: 'depth with 16 bits', 2: 'depth with 24 bits and stencil'}.get(value >> 4 & 15, '?')
    return f'{SURFACES.get(value & 15, "?")}, {depth}, {layout}{size}, samples for a pixel: {1 << (value >> 12 & 15)}'


def vertex_format(value):
    count, stride = value >> 4 & 15, value >> 8
    return f'{count} {VERTEX_TYPES.get(value & 15, "?")}, {stride} bytes to the next vertex' if count else 'not from memory'


def texture_filter(value):
    ways = {1: 'nearest', 2: 'linear', 3: 'nearest, nearest level', 4: 'linear, nearest level', 5: 'nearest, between levels', 6: 'linear, between levels',
            7: 'the soft filter'}
    bias = (value & 0x1fff ^ 0x1000) - 0x1000
    return (f'smaller: {ways.get(value >> 16 & 63, "?")}; larger: {ways.get(value >> 24 & 15, "?")}' + (f'; levels moved by {bias / 256:g}' if bias else '')
            + (f'; colors with a sign: {value >> 28:x}' if value >> 28 else ''))


def texture_control(value):
    return (f'levels {(value >> 18 & 0xfff) / 256:g} to {(value >> 6 & 0xfff) / 256:g}, anisotropy {1 << (value >> 4 & 3)}'
            + (', transparent pixels are left out' if value & 4 else '') if value & 0x40000000 else 'no texture')


def no_operation(value):
    if not value:
        return 'nothing'
    number, argument = value & 31, value >> 5
    if number == 1:
        return (f'{value:08x}: show the picture at {argument & ~15:08x}, {argument & 7} retraces after the last one'
                + (', or at once if that was before' if argument & 8 else ''))
    return f'{value:08x}: {SOFTWARE.get(number, "?")}'


def clear(value):
    parts = [name for bit, name in enumerate(('depth', 'stencil', '', '', 'red', 'green', 'blue', 'alpha')) if value >> bit & 1]
    return ', '.join(parts) or 'nothing'


READERS = {
    'float': as_float, 'span': span, 'edges': edges, 'texture_format': texture_format, 'surface_format': surface_format, 'vertex_format': vertex_format,
    'texture_filter': texture_filter, 'texture_control': texture_control, 'clear': clear, 'no_operation': no_operation,
    'number': str, 'hex': lambda value: f'{value:#x}', 'color': lambda value: f'{value:08x}', 'address': lambda value: f'{value:08x}',
    'object': lambda value: f'object {value}',
    'pitches': lambda value: f'{value & 0xffff} the color, {value >> 16} the depth',
    'mask': lambda value: ' '.join(name for bit, name in ((16, 'red'), (8, 'green'), (0, 'blue'), (24, 'alpha')) if value >> bit & 1) or 'nothing',
    'size': lambda value: f'{value >> 16} x {value & 0xffff}',
    'pitch': lambda value: f'{value >> 16} bytes for a line',
    'palette': lambda value: f'{value & ~63:08x}, {256 >> (value >> 2 & 3)} colors',
    'two': lambda value: f'{value & 0xffff} {value >> 16}',
    'shorts': lambda value: ' '.join(str((part ^ 0x8000) - 0x8000) for part in (value & 0xffff, value >> 16)),
    'bytes': lambda value: ' '.join(str(value >> shift & 0xff) for shift in (0, 8, 16, 24)),
    'pitches_of_copy': lambda value: f'{value & 0xffff} the source, {value >> 16} the target',
    'array': lambda value: f'{(value >> 24) + 1} from {value & 0xffffff}',
    'eighths': lambda value: f'{value / 8:g} pixels',
    'programs': lambda value: '; '.join(f'{stage}: {STAGE_PROGRAMS.get(value >> 5 * stage & 31, "?")}' for stage in range(4)),
    'stages': lambda value: f'{value & 15}' + (', factors for each' if value >> 12 & 1 else '') + (', from the first bit' if value >> 8 & 1 else ''),
    **{name: lambda value, choices=choices: choices.get(value, f'{value:#x}') for name, choices in CHOICES.items()}}

# ---- the methods for drawing. In a line: the first method; how many values belong together; how often the block comes, and how many bytes after the last
# one; the name; how the values are read; what they are. {} is the number of the block

METHODS = """
0100 1 1 0    NO_OPERATION                 no_operation   for the driver
0110 1 1 0    WAIT_FOR_IDLE                number         go on only when all is drawn
0120 3 1 0    SET_FLIP_READ                number         the pictures of the swap: the one that is shown, the one that is drawn, how many there are
012c 1 1 0    FLIP_INCREMENT_WRITE         number         the next picture is drawn from now on
0130 1 1 0    FLIP_STALL                   number         go on only when a picture has left the display
0180 3 1 0    SET_CONTEXT_DMA_NOTIFIES     object         where: notices, textures (two objects)
0190 6 1 0    SET_CONTEXT_DMA_STATE        object         where: the state, colors, depth, vertices (two objects), fences
01a8 1 1 0    SET_CONTEXT_DMA_REPORT       object         where the results of visibility tests go
0200 1 1 0    SET_SURFACE_CLIP_HORIZONTAL  span           the columns of the target
0204 1 1 0    SET_SURFACE_CLIP_VERTICAL    span           the rows of the target
0208 1 1 0    SET_SURFACE_FORMAT           surface_format the target
020c 1 1 0    SET_SURFACE_PITCH            pitches        bytes for a line
0210 1 1 0    SET_SURFACE_COLOR_OFFSET     address        where the colors are drawn
0214 1 1 0    SET_SURFACE_ZETA_OFFSET      address        where the depth is
0260 8 1 0    SET_COMBINER_ALPHA_ICW       color          what the combiners take for alpha
0288 2 1 0    SET_COMBINER_SPECULAR_FOG_CW0 color         the last combiner
0290 1 1 0    SET_CONTROL0                 hex            bits: 1 writes stencil, 1000 depth is a float, 10000 depth by w, 100000 textures in perspective
0294 1 1 0    SET_LIGHT_CONTROL            hex            how the light is calculated
0298 1 1 0    SET_COLOR_MATERIAL           hex            which colors of the material the vertex gives
029c 1 1 0    SET_FOG_MODE                 fog            how the fog grows
02a0 1 1 0    SET_FOG_GEN_MODE             number         what the fog depends on
02a4 1 1 0    SET_FOG_ENABLE               yes            fog
02a8 1 1 0    SET_FOG_COLOR                color          the color of the fog, blue in the third byte
02b4 1 1 0    SET_WINDOW_CLIP_TYPE         yes            only outside of the rectangles is drawn, not inside
02c0 1 8 4    SET_WINDOW_CLIP_HORIZONTAL   two            columns of rectangle {}, the first and the last
02e0 1 8 4    SET_WINDOW_CLIP_VERTICAL     two            rows of rectangle {}, the first and the last
0300 1 1 0    SET_ALPHA_TEST_ENABLE        yes            a pixel is only drawn if its alpha passes a test
0304 1 1 0    SET_BLEND_ENABLE             yes            the new color is blended with the old one
0308 1 1 0    SET_CULL_FACE_ENABLE         yes            triangles that show one side are left out
030c 1 1 0    SET_DEPTH_TEST_ENABLE        yes            a pixel is only drawn if its depth passes a test
0310 1 1 0    SET_DITHER_ENABLE            yes            dithering
0314 1 1 0    SET_LIGHTING_ENABLE          yes            the chip calculates light
0318 1 1 0    SET_POINT_PARAMS_ENABLE      yes            the size of points depends on the distance
031c 1 1 0    SET_POINT_SMOOTH_ENABLE      yes            points show a texture
0320 1 1 0    SET_LINE_SMOOTH_ENABLE       yes            smooth lines
0324 1 1 0    SET_POLY_SMOOTH_ENABLE       yes            smooth edges of triangles
0328 1 1 0    SET_SKIN_MODE                number         how many matrices a vertex is blended from
032c 1 1 0    SET_STENCIL_TEST_ENABLE      yes            a pixel is only drawn if the stencil passes a test
0330 1 1 0    SET_POLY_OFFSET_POINT_ENABLE yes            the depth of points is moved
0334 1 1 0    SET_POLY_OFFSET_LINE_ENABLE  yes            the depth of lines is moved
0338 1 1 0    SET_POLY_OFFSET_FILL_ENABLE  yes            the depth of triangles is moved
033c 1 1 0    SET_ALPHA_FUNC               compare        when alpha passes
0340 1 1 0    SET_ALPHA_REF                number         what alpha is compared with
0344 1 1 0    SET_BLEND_FUNC_SFACTOR       factor         the new color times
0348 1 1 0    SET_BLEND_FUNC_DFACTOR       factor         the old color times
034c 1 1 0    SET_BLEND_COLOR              color          the constant color
0350 1 1 0    SET_BLEND_EQUATION           equation       what comes of both
0354 1 1 0    SET_DEPTH_FUNC               compare        when depth passes
0358 1 1 0    SET_COLOR_MASK               mask           what is written
035c 1 1 0    SET_DEPTH_MASK               yes            depth is written
0360 1 1 0    SET_STENCIL_MASK             hex            the bits of the stencil that are written
0364 1 1 0    SET_STENCIL_FUNC             compare        when the stencil passes
0368 1 1 0    SET_STENCIL_FUNC_REF         number         the reference of the stencil
036c 1 1 0    SET_STENCIL_FUNC_MASK        hex            the bits of the stencil that are compared
0370 1 1 0    SET_STENCIL_OP_FAIL          change         the stencil, if it did not pass
0374 1 1 0    SET_STENCIL_OP_ZFAIL         change         the stencil, if the depth did not pass
0378 1 1 0    SET_STENCIL_OP_ZPASS         change         the stencil, if both have passed
037c 1 1 0    SET_SHADE_MODE               shade          colors
0380 1 1 0    SET_LINE_WIDTH               eighths        width of lines
0384 1 1 0    SET_POLYGON_OFFSET_SCALE_FACTOR float       how far depth is moved, times the slope
0388 1 1 0    SET_POLYGON_OFFSET_BIAS      float          and this much
038c 1 1 0    SET_FRONT_POLYGON_MODE       fill           triangles that show their front
0390 1 1 0    SET_BACK_POLYGON_MODE        fill           triangles that show their back
0394 1 1 0    SET_CLIP_MIN                 float          the smallest depth
0398 1 1 0    SET_CLIP_MAX                 float          the largest depth
039c 1 1 0    SET_CULL_FACE                side           which side is left out
03a0 1 1 0    SET_FRONT_FACE               turn           in which direction the corners of a front go round
03a4 1 1 0    SET_NORMALIZATION_ENABLE     yes            normals get the length 1
03a8 3 1 0    SET_MATERIAL_EMISSION        float          light that the material sends out
03b4 1 1 0    SET_MATERIAL_ALPHA           float          alpha of the material
03b8 1 1 0    SET_SPECULAR_ENABLE          yes            highlights
03bc 1 1 0    SET_LIGHT_ENABLE_MASK        hex            the kind of each light, two bits
03c0 3 4 16   SET_TEXGEN_S                 coordinates    texture {}: where its three coordinates come from
0420 1 4 4    SET_TEXTURE_MATRIX_ENABLE    yes            texture {}: its coordinates go through a matrix
043c 1 1 0    SET_POINT_SIZE               eighths        size of points
0480 16 4 64  SET_MODEL_VIEW_MATRIX        float          matrix {} to the viewer
0580 12 4 64  SET_INVERSE_MODEL_VIEW_MATRIX float         its inverse {}
0680 16 1 0   SET_COMPOSITE_MATRIX         float          the matrix to the screen
06c0 16 4 64  SET_TEXTURE_MATRIX           float          texture {}: its matrix
0840 16 4 64  SET_TEXGEN_PLANE_S           float          texture {}: four planes for its coordinates
09c0 3 1 0    SET_FOG_PARAMS               float          how much fog: constant, linear, quadratic
09d0 4 1 0    SET_FOG_PLANE                float          the plane from which the fog is measured
09e0 6 1 0    SET_SPECULAR_PARAMS          float          the curve of the highlights
09f8 1 1 0    SET_SWATH_WIDTH              number         how the chip goes over large triangles
09fc 1 1 0    SET_PROVOKING_VERTEX         number         the corner that gives the one color
0a10 3 1 0    SET_SCENE_AMBIENT_COLOR      float          light from everywhere
0a20 4 1 0    SET_VIEWPORT_OFFSET          float          where the middle of the picture is
0a30 8 1 0    SET_POINT_PARAMS             float          how the size of points depends on the distance
0a50 4 1 0    SET_EYE_POSITION             float          where the viewer is
0a60 8 1 0    SET_COMBINER_FACTOR0         color          a constant color for each combiner
0a80 8 1 0    SET_COMBINER_FACTOR1         color          another one
0aa0 8 1 0    SET_COMBINER_ALPHA_OCW       color          where the combiners put alpha
0ac0 8 1 0    SET_COMBINER_COLOR_ICW       color          what the combiners take for the color
0ae0 1 4 4    SET_COLOR_KEY_COLOR          color          texture {}: the color that is left out
0af0 4 1 0    SET_VIEWPORT_SCALE           float          half the size of the picture
0b00 32 1 0   SET_TRANSFORM_PROGRAM        color          instructions of the program, four dwords each
0b80 32 1 0   SET_TRANSFORM_CONSTANT       float          constants of the program, four floats each
0c00 9 8 64   SET_BACK_LIGHT_AMBIENT_COLOR float          light {} on backs: from everywhere, direct, highlights
1000 9 8 128  SET_LIGHT_AMBIENT_COLOR      float          light {}: from everywhere, direct, highlights
1024 1 8 128  SET_LIGHT_LOCAL_RANGE        float          light {}: how far it goes
1028 6 8 128  SET_LIGHT_INFINITE_HALF_VECTOR float        light {}: between it and the viewer; its direction
1040 7 8 128  SET_LIGHT_SPOT_FALLOFF       float          light {}: how its cone ends; the direction of the cone
105c 6 8 128  SET_LIGHT_LOCAL_POSITION     float          light {}: where it is; how it grows weaker
147c 1 1 0    k_set_stipple                yes            triangles are drawn through a pattern of holes
1480 32 1 0   SET_STIPPLE_PATTERN          color          that pattern, 32 x 32 bits
1518 4 1 0    SET_VERTEX4F                 float          a vertex: its position, which completes it
16bc 1 1 0    SET_EDGE_FLAG                yes            edges are drawn
1710 1 1 0    BREAK_VERTEX_BUFFER_CACHE    number         forget the vertices that were read
1720 1 16 4   SET_VERTEX_DATA_ARRAY_OFFSET address        input {}: where it lies for vertex 0
1760 1 16 4   SET_VERTEX_DATA_ARRAY_FORMAT vertex_format  input {}
17a0 3 1 0    SET_BACK_SCENE_AMBIENT_COLOR float          light from everywhere on backs
17ac 1 1 0    SET_BACK_MATERIAL_ALPHA      float          alpha of the material of backs
17b0 3 1 0    SET_BACK_MATERIAL_EMISSION   float          light that the material of backs sends out
17bc 1 1 0    SET_LOGIC_OP_ENABLE          yes            the new color and the old one are combined bit by bit
17c0 1 1 0    SET_LOGIC_OP                 logic          in this way
17c4 1 1 0    SET_LIGHT_TWO_SIDE_ENABLE    yes            backs have a light of their own
17c8 1 1 0    CLEAR_REPORT_VALUE           number         the count of visible pixels begins at 0
17cc 1 1 0    SET_ZPASS_PIXEL_COUNT_ENABLE yes            visible pixels are counted
17d0 1 1 0    GET_REPORT                   hex            write the count to memory; the lowest 24 bits say where
17f8 1 1 0    SET_SHADER_CLIP_PLANE_MODE   hex            which coordinates cut a pixel off, a bit each: if less than 0, or if not
17fc 1 1 0    SET_BEGIN_END                begin          draw
1800 1 1 0    ARRAY_ELEMENT16              two            indices, two in a dword
1808 1 1 0    ARRAY_ELEMENT32              number         an index
1810 1 1 0    DRAW_ARRAYS                  array          vertices
1818 1 1 0    INLINE_ARRAY                 hex            vertices themselves, one value after the other
1880 2 16 8   SET_VERTEX_DATA2F_M          float          input {}
1900 1 16 4   SET_VERTEX_DATA2S            shorts         input {}
1940 1 16 4   SET_VERTEX_DATA4UB           bytes          input {}
1a00 4 16 16  SET_VERTEX_DATA4F_M          float          input {}
1b00 1 4 64   SET_TEXTURE_OFFSET           address        texture {}: where it lies
1b04 1 4 64   SET_TEXTURE_FORMAT           texture_format texture {}
1b08 1 4 64   SET_TEXTURE_ADDRESS          edges          texture {}: outside of the picture
1b0c 1 4 64   SET_TEXTURE_CONTROL0         texture_control texture {}
1b10 1 4 64   SET_TEXTURE_CONTROL1         pitch          texture {}
1b14 1 4 64   SET_TEXTURE_FILTER           texture_filter texture {}
1b1c 1 4 64   SET_TEXTURE_IMAGE_RECT       size           texture {}
1b20 1 4 64   SET_TEXTURE_PALETTE          palette        texture {}: its palette
1b24 1 4 64   SET_TEXTURE_BORDER_COLOR     color          texture {}: the border color
1b28 6 4 64   SET_TEXTURE_SET_BUMP_ENV_MAT float          texture {}: the matrix for bump maps, scale and offset of the luminance
1d6c 1 1 0    SET_SEMAPHORE_OFFSET         hex            where in their memory the fences are written
1d70 1 1 0    BACK_END_WRITE_SEMAPHORE_RELEASE number     a fence: write this number to memory when all before it is drawn
1d78 1 1 0    SET_ZMIN_MAX_CONTROL         hex            what happens to a pixel that is too near or too far
1d7c 1 1 0    SET_ANTI_ALIASING_CONTROL    hex            several samples for a pixel, and which of them are written
1d80 1 1 0    SET_COMPRESS_ZBUFFER_EN      yes            depth is packed
1d84 1 1 0    SET_OCCLUDE_ZSTENCIL_EN      hex            hidden pixels are left out early: 1 by depth, 2 by stencil
1d8c 1 1 0    SET_ZSTENCIL_CLEAR_VALUE     color          depth and stencil for clearing; or a value for a software command
1d90 1 1 0    SET_COLOR_CLEAR_VALUE        color          the color for clearing; or a value for a software command
1d94 1 1 0    CLEAR_SURFACE                clear          clear the rectangle
1d98 1 1 0    SET_CLEAR_RECT_HORIZONTAL    two            columns of the rectangle for clearing, the first and the last
1d9c 1 1 0    SET_CLEAR_RECT_VERTICAL      two            rows of it
1e20 2 1 0    SET_SPECULAR_FOG_FACTOR      color          two constant colors for the last combiner
1e28 6 1 0    SET_SPECULAR_PARAMS_BACK     float          the curve of the highlights on backs
1e40 8 1 0    SET_COMBINER_COLOR_OCW       color          where the combiners put the color
1e60 1 1 0    SET_COMBINER_CONTROL         stages         how many combiners work
1e68 1 1 0    SET_SHADOW_ZSLOPE_THRESHOLD  float          for shadows: how steep the depth may be
1e6c 1 1 0    SET_SHADOW_DEPTH_FUNC        compare_shadow when a pixel is in the light
1e70 1 1 0    SET_SHADER_STAGE_PROGRAM     programs       how each texture is read
1e74 1 1 0    SET_DOT_RGBMAPPING           hex            how colors become vectors for dot products
1e78 1 1 0    SET_SHADER_OTHER_STAGE_INPUT hex            which other texture a texture depends on
1e94 1 1 0    SET_TRANSFORM_EXECUTION_MODE pipeline       vertices go through
1e98 1 1 0    SET_TRANSFORM_PROGRAM_CXT_WRITE_EN yes      the program may write constants
1e9c 1 1 0    SET_TRANSFORM_PROGRAM_LOAD   number         the next instructions go to this place
1ea0 1 1 0    SET_TRANSFORM_PROGRAM_START  number         the program begins at this instruction
1ea4 1 1 0    SET_TRANSFORM_CONSTANT_LOAD  number         the next constants go to this place
"""
# the same for the objects that copy a picture: which kind of object, then as above
COPY_METHODS = {
    0x39: '0180 1 1 0 SET_CONTEXT_DMA_NOTIFIES object where notices go',
    0x44: '0310 1 1 0 SET_MONOCHROME_COLOR0 number a mark that the driver can read in a register: all before this fence is drawn',
    0x62: '''0184 2 1 0 SET_CONTEXT_DMA_IMAGE_SOURCE object where: the source, the target
             0300 1 1 0 SET_COLOR_FORMAT number the format of both: 1 a byte, 4 r5g6b5, 10 a8r8g8b8
             0304 1 1 0 SET_PITCH pitches_of_copy bytes for a line
             0308 2 1 0 SET_OFFSET_SOURCE address where the source and the target lie''',
    0x9f: '''0184 7 1 0 SET_CONTEXTS object the objects that it works with
             02fc 1 1 0 SET_OPERATION number 3: copy as it is
             0300 3 1 0 CONTROL_POINT_IN two from, to (column and row), size'''}
# readers whose texts have commas, so that a semicolon parts one value from the next
WITH_COMMAS = {READERS[name] for name in ('span', 'surface_format', 'vertex_format', 'texture_format', 'two', 'pitches')}
KINDS = {0: 'no object', 0x39: 'copies in memory', 0x44: 'pattern', 0x62: 'surfaces of a copy', 0x97: 'drawing', 0x9f: 'copy'}


def table(text):
    """method -> (number of the block, how many values are left in it, name, reader, words)."""
    found = {}
    for line in text.strip().split('\n'):
        first, size, times, step, name, reader, words = line.split(None, 6)
        for block in range(int(times)):
            for i in range(int(size)):
                found[int(first, 16) + block * int(step) + 4 * i] = block, int(size) - i, name, READERS[reader], words.replace('{}', str(block))
    return found


TABLES = {0x97: table(METHODS), **{kind: table(text) for kind, text in COPY_METHODS.items()}}


def words_of_command(kind, method, repeated, values):
    """The lines for one command of the push buffer. Values that belong together share a line: the method, its name, what they are, and the values."""
    if method == 0:
        return [f'0000 SET_OBJECT: from now on this subchannel is for the object {values[0]}']
    if not values:
        return [f'{method:04x} without values']
    lines, at = [], 0
    while at < len(values):
        now = method if repeated else method + 4 * at
        _, size, name, reader, words = TABLES.get(kind, {}).get(now, (0, 1, 'a method without a name', READERS['hex'], KINDS.get(kind, 'an unknown object')))
        group = values[at:] if repeated else values[at:at + size]
        lines.append(f'{now:04x} {name}, {words}: ' + ('; ' if reader in WITH_COMMAS else ', ').join(reader(value) for value in group))
        at += len(group)
    return lines


# ---- the other entries of the list

def names_in(path, form):
    """Names by their numbers, from a file in which `form` finds both, as `name` and as `number`."""
    found = {}
    for match in re.finditer(form, open(os.path.join(ROOT, path), encoding='utf-8').read(), re.M):
        found.setdefault(int(match['number'], 16), match['name'])
    return found


REGISTERS = {**names_in('include/d3d8_lib.h', r'^#define (?P<name>k_register_\w+) (?P<number>0x[0-9a-f]+)\b'),
             **names_in('include/d3d8_miniport.h', r'^#define (?P<name>NV_\w+) (?P<number>0x[0-9a-f]+)\b'),
             0x100410: '(what the processor writes to memory is there from now on)', 0x800040: '(so far the chip may read the push buffer)'}
PLACES = entries.Places({**VARIABLES, **SHARED})


def words_of(entry):
    """The lines for an entry, those of the kinds that only a graphics chip has, and all others by entries.py."""
    kind, *rest = entry
    if kind in ('written', 'command'):
        return ['    ' + line for line in words_of_command(*rest)]
    if kind == 'jump':
        return [f'    the chip reads on at {rest[0]:08x}']
    if kind == 'retrace':
        return ['    a retrace: the display goes back to the top']
    if kind == 'block':
        return [f'at the end: {rest[1]} bytes of memory at {rest[0]:08x}, check sum {rest[2]:08x}']
    return [entries.words_of(entry, REGISTERS, PLACES)]
