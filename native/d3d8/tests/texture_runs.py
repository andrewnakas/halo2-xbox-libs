"""Runs of the graphics library, second part: states, textures and other resources, targets and clears."""
import random
import struct

from graphics_calls import (A8R8G8B8, CLEAR_ALL, CLEAR_COLORS, CUBE, D16, D24S8, DXT1, DXT5, F16, F24S8, LINEAR, LINEAR_A8R8G8B8, LINEAR_D16,
                            LINEAR_D24S8, LINEAR_F16, LINEAR_F24S8, LINEAR_L8, LINEAR_R5G6B5, NAMES, P8, POINT_SCALE, POINT_SIZE, POINT_SIZE_MOST,
                            POINT_SPRITE, R5G6B5, SPECULAR, STAGE_STATES, STATES, STENCIL, SWIZZLED, TARGETS, TEXTURE, TRIANGLES, VOLUME, any_argument,
                            any_value, floats, make_device, make_parameters, make_texture, set_any_state, slots)
from runs import runs_into  # native/system/tests

RUNS = {}
run = runs_into(RUNS)                                  # its setup: see GraphicsConsole


@run
def states(g):
    """Each render state and each state of a texture stage gets each of its values, or some of them if there are many; then the changed ones are sent."""
    r = random.Random('states')
    make_device(g)
    g.call('d3d_set_vertex_shader', 0x142)
    g.call('D3DDevice_SetRenderStateNotInline', POINT_SCALE, 0)                 # all points have one size,
    for size, most in (70.0, 100.0), (60.0, 100.0), (90.0, 80.0):       # and the chip has none of more than 64 pixels
        g.call('D3DDevice_SetRenderStateNotInline', POINT_SIZE, size)
        g.call('D3DDevice_SetRenderStateNotInline', POINT_SIZE_MOST, most)
        g.call('LazySetState')
    for state in range(166):
        choices = STATES.get(state, lambda r: r.getrandbits(32))
        for value in [choices(r) for _ in range(4)] if callable(choices) else r.sample(list(choices), min(len(choices), 6)):
            g.call('D3DDevice_SetRenderStateNotInline', state, value)
            if state >= 92:
                g.call('LazySetState')
    for stage in range(4):
        for state, choices in STAGE_STATES.items():
            for value in [choices(r) for _ in range(3)] if callable(choices) else r.sample(list(choices), min(len(choices), 5)):
                g.call('d3d_set_stage_state', stage, state, value)
                g.call('LazySetState')


@run
def states_by_name(g):
    """The render states that have a function of their own, by its name, with other states around them."""
    r = random.Random('names')
    make_device(g)
    for _ in range(3):
        for state, name in NAMES.items():
            g.call('D3DDevice_SetRenderState_' + name, any_value(r, STATES[state]))
            set_any_state(g, r)
        g.call('LazySetState')
    for index in range(20):
        g.call('D3DDevice_SetRenderState_Simple', 1 << 18 | 0x300 + 4 * (index % 8), index & 1)


@run
def combiners(g):
    """The states of the texture stages become a program of the chip's combiners: all operations with all kinds of arguments, in one to four stages, with
    and without textures, bump maps and point sprites."""
    r = random.Random('combiners')
    make_device(g)
    textures = [make_texture(g, 32, 32, form) for form in (A8R8G8B8, DXT1, 0x28, R5G6B5)]
    for turn in range(220):
        for stage in range(4):
            g.call('D3DDevice_SetTexture', stage, r.choice([0, *textures]))
            operations = turn % 26 + 1 if stage == turn % 3 else r.randrange(1, 27), r.randrange(1, 25)
            for state, value in ((12, operations[0]), (13, any_argument(r)), (14, any_argument(r)), (15, any_argument(r)), (16, operations[1]),
                                 (17, any_argument(r)), (18, any_argument(r)), (19, any_argument(r)), (20, r.choice((1, 5)))):
                g.call('d3d_set_stage_state', stage, state, value)
        g.call('D3DDevice_SetRenderStateNotInline', POINT_SPRITE, int(turn % 7 == 6))
        g.call('D3DDevice_SetRenderStateNotInline', SPECULAR, r.randrange(2))
        g.call('LazySetState')


# ---- textures and other resources

def sizes(r, kind, form):
    """Width, height, depth and levels that such a texture can have."""
    if form in LINEAR:
        return 4 * r.randrange(4, 130), 4 * r.randrange(4, 100), 1, 1
    width, height = 1 << r.randrange(8), 1 << r.randrange(8)
    if kind == CUBE:
        height = width
    depth = 1 << r.randrange(5) if kind == VOLUME else 1
    return width, height, depth, r.choice((0, 1, 1, 2)) if max(width, height) > 1 else 1


@run
def textures(g):
    """Textures of all formats, flat, as volumes and as cubes, are made, described, opened level by level, set, and given back; some of them while the
    device still holds them."""
    r = random.Random('textures')
    make_device(g)
    for turn, form in enumerate((SWIZZLED + LINEAR) * 3):
        kind = TEXTURE if form in LINEAR else (TEXTURE, VOLUME, CUBE)[turn % 3]
        if kind == VOLUME and form in range(0x2a, 0x2e):
            kind = TEXTURE
        width, height, depth, levels = sizes(r, kind, form)
        texture = make_texture(g, width, height, form, levels, kind, depth, r.choice((0, 0, 0x10000)))
        level, out = 0, g.place([0] * 8)
        g.call('D3DSurface_GetDesc', texture, out)
        flags = r.choice((0, 0x10, 0x20, 0x40))
        if kind == TEXTURE:
            g.call('D3DTexture_LockRect', texture, level, out, 0, flags)
            surface = g.call('D3DTexture_GetSurfaceLevel2', texture, level)
            g.call('D3DSurface_GetDesc', surface, out)
            g.call('D3DSurface_LockRect', surface, out, 0, flags)
            g.call('D3DResource_Release', surface)
        elif kind == CUBE:
            g.call('D3DCubeTexture_LockRect', texture, r.randrange(6), level, out, 0, flags)
        else:
            g.call('D3DVolumeTexture_LockBox', texture, level, out, 0, flags)
        stage = r.randrange(4)
        g.call('D3DDevice_SetTexture', stage, texture)
        g.call('LazySetState')
        g.call('D3DResource_IsBusy', texture)
        if kind == TEXTURE and turn % 4 < 2:               # one of its pictures, while the device still has the texture
            surface = g.call('D3DTexture_GetSurfaceLevel2', texture, level)
            g.call('D3DResource_BlockUntilNotBusy', surface)
            g.call('D3DResource_Release', surface)
        if turn % 2:
            g.call('D3DDevice_SetTexture', stage, 0)
            g.call('D3DResource_IsBusy', texture)
            g.call('D3DResource_BlockUntilNotBusy', texture)
        g.call('D3DResource_Release', texture)
    for stage in range(4):
        g.call('D3DDevice_SetTexture', stage, 0)


@run
def private_data(g):
    """What the game has attached to resources goes with them. The game's executable has no function that attaches something, so the run makes the list."""
    make_device(g)
    textures = [make_texture(g, 8, 8) for _ in range(3)]
    entries = [g.kernel.new_block(0x24, bytes(0x24)) for _ in range(5)]
    for i, entry in enumerate(entries):
        following = entries[i + 1] if i < 4 else 0
        g.memory.write(entry, struct.pack('<9I', following, textures[(0, 1, 0, 2, 0)[i]], *[0] * 7))
    g.write_table(0x408644, [entries[0]])                  # g_private_data
    for texture in textures:
        g.call('D3DResource_Release', texture)
    g.expect('something was not given back', not set(entries) & set(g.kernel.blocks))


@run
def no_memory(g):
    """The memory runs out for textures, palettes, surfaces and the results of a visibility test: the game is told, and nothing is lost."""
    make_device(g)
    texture = make_texture(g)
    before = dict(g.kernel.blocks)
    for pieces in range(2):                                 # a texture and a palette need two: a header, and memory for the picture or the colors
        for name, arguments in ('D3DDevice_CreateTexture2', (64, 64, 1, 1, 0, A8R8G8B8, TEXTURE)), ('D3DDevice_CreatePalette2', (0,)):
            g.kernel.rooms = pieces
            g.expect(f'{name} has found memory', g.call(name, *arguments) == 0)
    for name, *arguments in ('D3DTexture_GetSurfaceLevel2', texture, 0), ('D3DDevice_EndVisibilityTest', 0), ('D3DDevice_PersistDisplay',):
        g.kernel.rooms = 0
        g.call(name, *arguments)
    g.expect('memory was lost', g.kernel.blocks == before)
    g.kernel.rooms = None
    g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0, 1.0, 0)
    g.call('D3DDevice_Swap', 0)


@run
def levels(g):
    """Each level of a texture, of a cube and of a volume: where it lies, how long its lines are; and a surface for it."""
    make_device(g)
    out = g.place([0] * 8)
    for form in (A8R8G8B8, R5G6B5, P8, DXT1, DXT5):
        flat, cube, volume = (make_texture(g, 64, height, form, 0, kind, depth) for kind, height, depth in ((TEXTURE, 16, 1), (CUBE, 64, 1), (VOLUME, 32, 8)))
        for level in range(7):
            g.call('D3DTexture_LockRect', flat, level, out, 0, 0)
            g.call('D3DVolumeTexture_LockBox', volume, level, out, 0, 0)
            surface = g.call('D3DTexture_GetSurfaceLevel2', flat, level)
            g.call('D3DSurface_GetDesc', surface, out)
            for face in range(6):
                g.call('D3DCubeTexture_LockRect', cube, face, level, out, 0, 0)
        g.call('d3d_add_reference', flat)
        g.call('D3DResource_Release', flat)


@run(pace=90)
def busy(g):
    """The game writes into textures, buffers and palettes that the chip still reads, so the library waits; or it asks first."""
    r = random.Random('busy')
    make_device(g)
    textures = [make_texture(g, 64, 64) for _ in range(5)]
    palettes = [g.call('D3DDevice_CreatePalette2', size) for size in (0, 1, 2, 3, 0)]
    out = g.place([0] * 4)
    for turn in range(120):
        stage = r.randrange(4)
        g.call('D3DDevice_SetTexture', stage, r.choice([0, *textures]))
        g.call('D3DDevice_SetPalette', stage, r.choice([0, *palettes]))
        for _ in range(r.randrange(1, 60)):
            g.call('D3DDevice_SetRenderState_FogColor', r.getrandbits(32))
        if turn % 3 == 0:
            g.call('d3d_set_fence', 0)
        texture = r.choice(textures)
        if r.random() < 0.5:
            g.call('D3DResource_IsBusy', texture)
        g.call('D3DTexture_LockRect', texture, 0, out, 0, r.choice((0, 0, 0x20, 0x10)))
        g.call('D3DPalette_Lock2', r.choice(palettes), r.choice((0, 0, 0x20)))
    # a level of a texture stands for the texture when the game asks or waits: while it is set, while the chip still reads it, and after the wait
    for stage in range(4):
        g.call('D3DDevice_SetTexture', stage, 0)
    for texture in textures:
        level = g.call('D3DTexture_GetSurfaceLevel2', texture, 0)
        g.call('D3DDevice_SetTexture', 1, texture)
        g.call('D3DResource_IsBusy', level)
        g.call('D3DDevice_SetTexture', 1, 0)
        g.call('D3DResource_IsBusy', level)
        g.call('d3d_wait_for_resource', level)
        g.call('D3DResource_IsBusy', level)


@run
def loaded(g):
    """Resources that come from a file: their headers have only a distance, and the library makes an address of it."""
    make_device(g)
    pictures = g.physical([0x01010101 * (i & 255) for i in range(8192)])
    for i, (kind, form) in enumerate(((0x40000, 0x20), (0, 0), (0x30000, 0), (0x20000, 0))):
        header = g.place([kind | 1, 0x1000 * i, 0, 1 | 8 | 0x20 | A8R8G8B8 << 8 | 1 << 16 | 5 << 20 | 5 << 24 if form else 0, 0])
        g.call('D3DResource_Register', header, pictures)
        if kind == 0x40000:
            g.call('D3DDevice_SetTexture', 1, header)
            g.call('LazySetState')
            g.call('D3DDevice_SetTexture', 1, 0)
        elif kind == 0:
            g.call('D3DResource_BlockUntilNotBusy', header)
    palette = g.place([0, 0, 0])
    g.call('XGSetPaletteHeader', 2, palette, 0x20000)
    g.call('D3DDevice_SetPalette', 0, palette)


@run
def copies(g):
    """Rectangles copied from surface to surface, whole textures of any kind, and copies in another size."""
    r = random.Random('copies')
    make_device(g)
    for form in (LINEAR_A8R8G8B8, LINEAR_R5G6B5, LINEAR_L8, A8R8G8B8, DXT1, DXT5, P8, R5G6B5):
        width, height = 128, 64
        one, two = (g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, width, height, form), 0) for _ in range(2))
        g.call('d3d_copy_rectangles', one, 0, 0, two, 0)
        if form in LINEAR:
            places = []
            for _ in range(3):
                left, top = r.randrange(60), r.randrange(30)
                places += [left, top, left + r.randrange(1, 60), top + r.randrange(1, 30)]
            points = [r.randrange(8) for _ in range(6)]
            g.call('d3d_copy_rectangles', one, g.place(places), 3, two, g.place(points))
            g.call('d3d_copy_rectangles', one, g.place(places), 2, two, 0)
    for form, width, height in ((A8R8G8B8, 32, 16), (P8, 32, 16), (DXT1, 32, 16), (DXT1, 2, 2)):       # so small that all of it is one line for the chip
        one, two = (g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, width, height, form), 0) for _ in range(2))
        g.call('d3d_copy_rectangles', one, 0, 0, two, 0)
    back = g.call('D3DDevice_GetBackBuffer2', 0)
    small = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 160, 120, LINEAR_A8R8G8B8, usage=1), 0)
    for scale in (1.0, 2.0, 4.0):
        g.call('d3d_draw_scaled_copy', small, back, scale)


@run(pace=60)
def last_owner(g):
    """The game gives textures, levels, palettes and buffers back while the device still holds them, so the device is the last owner: it frees each when another
    one is set, a level together with its texture. At the end the device itself goes, with a chip that is far behind, and frees all but the streams, see
    s_device::close."""
    def buffer():
        """A buffer of vertices in memory that belongs to it."""
        return g.kernel.new_block(12, struct.pack('<3I', 1, g.physical([0.5] * 64) & 0xfffffff, 0))

    def level(width=64, height=64, form=A8R8G8B8, usage=1):
        """The first level of a new texture, for which only this level asks."""
        texture = make_texture(g, width, height, form, usage=usage)
        surface = g.call('D3DTexture_GetSurfaceLevel2', texture, 0)
        g.call('D3DResource_Release', texture)
        return surface
    make_device(g, effect=3)
    back, out, elements = g.call('D3DDevice_GetBackBuffer2', 0), g.place([0]), g.place(slots((0, 0, floats(3)), (1, 0, floats(2))))
    kept = g.place([buffer(), 12, 0, buffer(), 12, 0])
    before = dict(g.kernel.blocks)
    for turn in range(3):
        target, depth, buffers = level(), level(form=D24S8, usage=2), [buffer(), buffer()]
        texture, palette = make_texture(g, 32, 32, P8), g.call('D3DDevice_CreatePalette2', 3)
        g.call('D3DDevice_SetRenderTarget', target, depth)
        g.call('D3DDevice_SetVertexShaderInputDirect', elements, 2, g.place([buffers[0], 12, 0, buffers[1], 12, 0]))
        g.call('D3DDevice_SetTexture', turn, texture)
        g.call('D3DDevice_SetPalette', turn, palette)
        for resource in target, depth, texture, palette, *buffers:
            g.call('D3DResource_Release', resource)
        g.call('D3DResource_IsBusy', target)
        g.call('d3d_wait_for_resource', target)
        g.call('d3d_add_reference', target)                   # the game asks for both once more
        g.call('D3DResource_Release', target)
        g.call('D3DDevice_GetDepthStencilSurface', out)
        g.call('D3DResource_Release', g.memory.read32(out))
        g.call('D3DDevice_DrawVertices', TRIANGLES, 0, 3)
        if turn == 0:
            g.call('D3DDevice_Swap', 0)                      # draws a copy, and holds the targets meanwhile
        if turn < 2:
            g.call('D3DDevice_SetRenderTarget', back, 0)
            g.call('D3DDevice_SetVertexShaderInputDirect', elements, 2, kept)
            g.call('D3DDevice_SetTexture', turn, 0)
            g.call('D3DDevice_SetPalette', turn, 0)
            g.expect('something was not freed', g.kernel.blocks == before)
    colors = [level(640, 480, LINEAR_A8R8G8B8) for _ in range(2)]
    parameters = [640, 480, A8R8G8B8, 1, 0, 1, 0, 0, 0, D24S8, 1, 0, 1, *colors, 0, 0]
    g.expect('the device was not changed', g.call('D3DDevice_Reset', g.place(parameters)) == 0)
    for color in colors:
        g.call('D3DResource_Release', color)
    for _ in range(300):
        g.call('D3DDevice_SetRenderState_FogColor', 0)
    g.expect('the device is still held', g.call('D3DDevice_Release') == 0)
    left = [block for block in g.kernel.blocks if block not in before]
    g.expect('not only the two streams were kept', sorted(left) == sorted([*buffers, *(g.memory.read32(one + 4) | 0x80000000 for one in buffers)]))


@run
def no_device(g):
    """The memory runs out while the device is made, a little later each time: the game is told and gets nothing, and what was there already is given back. Then
    the same when the device is changed."""
    parameters, out = g.place(make_parameters(buffers=2)), g.place([0])
    before = dict(g.kernel.blocks)
    for pieces in 0, 1, 3, 4:                               # with 2 the original does not come to an end
        g.kernel.rooms = pieces
        if g.call('Direct3D_CreateDevice', 0, 1, 0, 0x40, parameters, out) != 0:
            g.expect(f'memory was lost after {pieces} pieces', g.kernel.blocks == before)
        else:
            g.call('D3DDevice_Release')
    g.kernel.rooms = None
    make_device(g)
    g.kernel.rooms = 0
    g.expect('a device without buffers', g.call('D3DDevice_Reset', parameters) != 0)


# ---- targets, viewport, clears

@run
def targets(g):
    """Render targets of all formats with and without a depth buffer; viewports, scissors, scales, and clears of parts and of the whole."""
    r = random.Random('targets')
    make_device(g)
    back, depth = g.call('D3DDevice_GetBackBuffer2', 0), g.place([0])
    g.call('D3DDevice_GetDepthStencilSurface', depth)
    depth = g.memory.read32(depth)
    for turn in range(60):
        form = TARGETS[turn % len(TARGETS)]
        width, height = (128, 64) if form in SWIZZLED else (r.choice((64, 128, 320)), r.choice((48, 120)))
        target = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, width, height, form, usage=1), 0)
        if turn % 3:
            depth_form = r.choice((LINEAR_D24S8, LINEAR_F24S8, LINEAR_D16, LINEAR_F16) if form in LINEAR else (D24S8, F24S8, D16, F16))
            own = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, width, height, depth_form, usage=2), 0)
        else:
            own = 0
        g.call('D3DDevice_SetRenderTarget', target, own)
        for _ in range(3):
            left, top = r.randrange(width // 2), r.randrange(height // 2)
            g.call('D3DDevice_SetViewport', g.place([left, top, r.randrange(1, 400), r.randrange(1, 300), r.uniform(0, 0.5), r.uniform(0.5, 1)]))
            count = r.randrange(9)
            areas = [value for _ in range(count) for value in (r.randrange(40), r.randrange(30), 40 + r.randrange(80), 30 + r.randrange(60))]
            g.call('D3DDevice_SetScissors', count, r.randrange(2) if count else 0, g.place(areas))
            g.call('D3DDevice_Clear', count, g.place(areas) if count else 0, r.choice((0xf0, 0xf3, 0x71, 1, 2, 3) if own else (0xf0, 0x70, 0x20)),
                   r.getrandbits(32), r.choice((0.0, 1.0, r.random())), r.randrange(256))
            set_any_state(g, r)
        g.call('D3DDevice_GetViewport', g.place([0] * 6))
        g.call('D3DDevice_SetRenderTarget', back, r.choice((0, depth)))
        g.call('D3DDevice_SetBackBufferScale', r.choice((1.0, 0.5, 0.75)), r.choice((1.0, 0.5, 0.9)))
        g.call('D3DDevice_Clear', 0, 0, CLEAR_COLORS, r.getrandbits(32), 1.0, 0)
        if turn % 10 == 9:
            g.call('D3DDevice_Swap', 0)
    g.call('D3DDevice_SetRenderTarget', back, depth)
    for scales in ((1.5, 1.25), (1.0, 1.0)):                # a picture that would be larger than the back buffer: the viewport ends at its edge
        g.call('D3DDevice_SetBackBufferScale', *scales)
        for viewport in ([0, 0, 640, 480, 0.0, 1.0], [100, 50, 300, 200, 0.0, 1.0], [500, 400, 640, 480, 0.0, 1.0]):
            g.call('D3DDevice_SetViewport', g.place(viewport))
            g.call('D3DDevice_GetViewport', g.place([0] * 6))
    for form in D16, D24S8:                                 # a depth beyond the farthest one becomes that
        g.call('D3DDevice_SetRenderTarget', g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, R5G6B5 if form == D16 else A8R8G8B8, usage=1), 0),
               g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, form, usage=2), 0))
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0, 1.5, 0)
    g.call('D3DSurface_GetDesc', back, g.place([0] * 8))
    two = [g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, usage=1), 0) for _ in range(2)]
    g.call('D3DDevice_SetRenderTarget', two[0], 0)
    g.call('D3DDevice_SetRenderTargetFast', two[1], 0, 0)
    g.call('D3DDevice_SetRenderTargetFast', two[0], 0, 0)
    depths = [g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, D24S8, usage=2), 0) for _ in range(2)]
    g.call('D3DDevice_SetRenderTarget', two[0], depths[0])
    g.call('D3DDevice_SetRenderStateNotInline', STENCIL, 1)
    g.call('D3DDevice_SetRenderTargetFast', two[1], depths[1], 0)
    g.call('D3DDevice_SetRenderTargetFast', two[0], 0, 0)
