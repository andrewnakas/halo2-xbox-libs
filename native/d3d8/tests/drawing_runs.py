"""Runs of the graphics library, third part: vertices and their shaders, the push buffer with its fences, how a picture is shown, and commands that are recorded."""
import random
import struct

from graphics_calls import (A8R8G8B8, AT_MOST, BY_W, BY_Z, CLEAR_ALL, CLEAR_COLORS, CLEAR_DEPTHS, D24S8, DEPTH_CLIP, DEPTH_FUNCTION, DEPTH_TEST, DXT1, EQUAL,
                            FOG, GREATER, INLINE_ARRAY, INTERVAL, KEEP, LINEAR_A8R8G8B8, LINEAR_D24S8, LINES, NAMES, NEVER, OFFSET_AREAS, OFFSET_SLOPE,
                            OFFSET_UNITS, PLAIN_INDICES, PROGRAM_CONSTANTS, QUADS, R5G6B5, SET_BEGIN_END, SET_POLYGON_OFFSET_BIAS,
                            SET_POLYGON_OFFSET_SCALE_FACTOR, SET_POLY_OFFSET_FILL_ENABLE, SHADOW_FUNCTION, STATES, STENCIL, STENCIL_FAIL, TRIANGLES,
                            TRIANGLE_STRIP, Z_BIAS, any_float, any_value, count_visible_pixels, floats, head, identity, make_device, make_parameters,
                            make_shader, make_streams, make_texture, own_surface, program, projection, set_any_state, slots, write_commands)
from runs import plain_bytes, runs_into  # native/system/tests

COORDINATES, TRANSFORM, PROJECTED = 28, 21, 0x100       # states of a texture stage by their _ts_ numbers, and a flag of the second one
QUEUE_GET = 0x3244                                     # a register of the chip: what it reads next. A look at it does not give the chip time
RUNS = {}
run = runs_into(RUNS)                                  # its setup: see GraphicsConsole


# ---- vertices

@run
def programs(g):
    """Vertex programs of 1 to 59 instructions, loaded to different places, and their constants, one by one, four at a time and many at once."""
    r = random.Random('programs')
    make_device(g)
    for turn in range(40):
        count = r.randrange(1, 60)
        place = r.randrange(136 - count)
        g.call('D3DDevice_LoadVertexShaderProgram', g.place(program(count, r)), place)
        g.call('D3DDevice_SelectVertexShaderDirect', g.place(slots(*[(0, 4 * i, floats(4)) for i in range(r.randrange(1, 16))])) if turn % 3 else 0, place)
        for _ in range(4):
            index = r.randrange(130)
            values = g.place([any_float(r) for _ in range(240)])
            g.call(r.choice(('D3DDevice_SetVertexShaderConstant1_3f71d0', 'D3DDevice_SetVertexShaderConstant1_3f7230',
                             'D3DDevice_SetVertexShaderConstant4_3f7280')), index, values)
            g.call(r.choice(('d3d_set_vertex_constants', 'D3DDevice_SetVertexShaderConstants_3f7330')), index, values, 4 * r.randrange(1, 60))
        g.call('D3DDevice_SetShaderConstantMode', r.choice((0, 1, 0x10, 0x11)))
        g.call('LazySetState')


@run
def shaders(g):
    """Vertex shaders by their handles: records with a program, records without one, and codes of vertex formats, among them that for screen coordinates.
    What the library sends by itself for each is compared, too."""
    r = random.Random('shaders')
    make_device(g)
    handles = [make_shader(g, r, flags, 2) for flags in (0x10, 0x11, 0x2c10, 0, 0x400, 0xc00, 0x3c00)]
    formats = [position | parts | count << 8 | 0 for position in (2, 4, 6, 8, 10, 12) for parts in (0, 0x10, 0x40, 0xc0, 0xd0) for count in (0, 1, 4)]
    for turn in range(150):
        g.call('d3d_set_vertex_shader', r.choice(handles) if turn % 3 == 0 else r.choice(formats) | r.randrange(256) << 16)
        for _ in range(2):
            set_any_state(g, r)
        g.call('d3d_set_matrix', r.randrange(10), g.place(r.choice((identity(r.random(), 1.0, 2.0), projection(), projection(1.0, 50.0)))))
        g.call('LazySetState')
    flat = projection()
    flat[10] = flat[14] = 0.0                               # gives no depth: the near plane is taken to be at 0 and the far one at 1
    g.call('d3d_set_matrix', 1, g.place(flat))
    g.call('LazySetState')
    g.call('d3d_load_shader', handles[0], 20)
    g.call('d3d_select_shader', handles[0], 20)
    g.call('d3d_select_shader', 0, 0)


@run
def texture_matrices(g):
    """Each way in which a matrix makes texture coordinates: from two or three of a vertex or from its normal, into two or three, or into three or four of which
    the last one divides. All 16 numbers of the matrix differ, so that each is seen at its place."""
    make_device(g)
    g.call('d3d_set_matrix', 2, g.place([float(i) for i in range(1, 17)]))
    for size in 0, 1:                                      # as a vertex format says that its coordinates are two or three
        g.call('d3d_set_vertex_shader', 0x112 | size << 16)     # a position, a normal and these coordinates
        for source in 0, 0x10000:                          # the coordinates, or the normal
            g.call('d3d_set_stage_state', 0, COORDINATES, source)
            for transform in 0, 2, 3, PROJECTED | 3, PROJECTED | 4:
                g.call('d3d_set_stage_state', 0, TRANSFORM, transform)
                g.call('LazySetState')


@run
def immediate(g):
    """Vertices that come one by one, with all functions that give a part of one."""
    r = random.Random('immediate')
    make_device(g)
    g.call('d3d_set_vertex_shader', 0x144)
    for turn in range(40):
        g.call('D3DDevice_Begin', r.randrange(1, 11))
        for _ in range(r.randrange(1, 20)):
            part = r.randrange(1, 16)
            for _ in range(2):
                which = r.randrange(5)
                if which == 0:
                    g.call('D3DDevice_SetVertexData2f', part, r.random(), r.random())
                elif which == 1:
                    g.call('D3DDevice_SetVertexData4f', part, r.random(), r.random(), r.random(), 1.0)
                elif which == 2:
                    g.call('D3DDevice_SetVertexData2s', part, r.randrange(-32768, 32768), r.randrange(-32768, 32768))
                elif which == 3:
                    g.call('D3DDevice_SetVertexData4ub', part, *(r.randrange(256) for _ in range(4)))
                else:
                    g.call('D3DDevice_SetVertexDataColor', part, r.getrandbits(32))
            g.call('D3DDevice_SetVertexData4f', r.choice((-1, 0)), r.uniform(0, 640), r.uniform(0, 480), r.random(), 1.0)
        g.call('D3DDevice_End')


# ---- the push buffer, fences, pictures

@run(pace=100)
def full(g):
    """A small push buffer that is always full: new segments, back to the start, waiting until the chip has read enough, also in the middle of a
    primitive. The game is told before each wait. At first it asks for nothing, so that the chip falls behind as far as it can."""
    r = random.Random('full')
    g.call('Direct3D_SetPushBufferSize', 128 * 1024, 16 * 1024)
    make_device(g)
    waits = []
    g.set_member('callback', g.function(1, lambda flags: waits.append(flags)))
    values = g.place([any_float(r) for _ in range(256)])
    indices = g.place(struct.pack('<3000H', *PLAIN_INDICES[:3000]))
    for turn in range(500):
        which = r.randrange(6 if turn > 300 else 4)
        if which == 0:
            g.call('D3DDevice_SetVertexShaderConstants_3f7330', 0, values, 4 * r.randrange(1, 64))
        elif which == 1:
            g.call('D3DDevice_DrawIndexedVertices', TRIANGLES, r.randrange(1, 3000), indices)
        elif which == 2:
            g.call('D3DDevice_Begin', TRIANGLE_STRIP)
            for _ in range(r.randrange(200)):
                g.call('D3DDevice_SetVertexData4f', 0, 1.0, 2.0, 3.0, 4.0)
            g.call('D3DDevice_End')
        elif which == 3:
            g.call('D3DDevice_SetStipple', values)
        elif which == 4:
            g.expect('no room', (g.call('D3DDevice_MakeSpace') if turn % 2 else g.call('MakeRequestedSpace', 0x2000, 0x1000)) != 0)
        else:
            g.call('d3d_wait_for_fence', g.call('d3d_set_fence', r.choice((0, 1))), r.choice((1, 2, 0x10)))
    g.expect('the push buffer never began anew', g.member('wraps') > 1)
    g.expect('the library never waited', waits)


def fill_segment(g, room=0):
    """The game writes empty commands itself until the segment of the push buffer has room for only so many dwords more."""
    put, limit = g.member('put'), g.member('limit') - 4 * room
    words, left = [], (limit - put) // 4
    while left > 0:
        count = min(left - 1, 0x7ff)
        words += [0x40000100 | count << 18] + [0] * count
        left -= count + 1
    g.memory.write(put, struct.pack(f'<{len(words)}I', *words))
    g.set_member('put', max(put, limit))


def last_value(g, since, method):
    """What the library has written last for this method, since the log had `since` entries."""
    values = [value for entry in g.log[since:] if entry[0] == 'written' and entry[1] == 0x97 and not entry[3]
              for at, value in enumerate(entry[4]) if entry[2] + 4 * at == method]
    return values[-1] if values else None


@run
def shadows(g):
    """A picture with a light that throws shadows, in the order of the game's own steps. What stands before the light goes into a map of depths, a bit farther
    from the light than it is; there a bias of 0 ends that offset, because both are the same states of the chip. Then the map is a texture that compares, marks
    lie on what is drawn already, and a filter goes from target to target. The surfaces have headers of the game's own, without a texture."""
    r = random.Random('shadows')
    make_device(g)
    g.call('D3DDevice_SetShaderConstantMode', PROGRAM_CONSTANTS)
    scene, scene_depths = own_surface(g, 128, 96, LINEAR_A8R8G8B8), own_surface(g, 128, 96, LINEAR_D24S8)
    memory = g.physical([0] * (64 * 64))                # one piece of memory for the colors, which are not written, and for the depths
    map_colors, map_depths = own_surface(g, 64, 64, LINEAR_A8R8G8B8, memory), own_surface(g, 64, 64, LINEAR_D24S8, memory)
    filtered = [own_surface(g, 32, 24, LINEAR_A8R8G8B8) for _ in range(2)]
    elements = g.place(slots((0, 0, floats(3)), (0, 12, floats(2)), *[(0, 0, 2)] * 14))
    indices = g.place(struct.pack('<60H', *(r.randrange(200) for _ in range(60))))
    definition = [r.getrandbits(18) for _ in range(54)] + [1, 0, 0, 0, 0, 0]
    shader, plain = g.place(definition), g.place(definition[:8] + [0, 0] + definition[10:])       # plain: without a last combiner of its own
    g.call('D3DDevice_LoadVertexShaderProgram', g.place(program(12)), 0)
    g.call('D3DDevice_SelectVertexShaderDirect', elements, 0)
    streams = make_streams(g, r, 1)
    g.call('D3DDevice_SetRenderStateNotInline', FOG, 1)

    def draw(*states):
        for state, value in states:
            g.call('D3DDevice_SetRenderStateNotInline', state, value)
        g.call('D3DDevice_DrawIndexedVertices', TRIANGLES, 60, indices)

    for _ in range(2):
        g.call('D3DDevice_SetRenderTarget', scene, scene_depths)
        g.call('D3DDevice_SetVertexShaderInputDirect', elements, 1, streams)
        g.call('D3DDevice_SetPixelShaderProgram', shader)
        g.call('D3DDevice_SetDepthClipPlanes', 40.0, 16777215.0, 1)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0, 1.0, 0)
        draw((DEPTH_TEST, BY_W), (DEPTH_FUNCTION, AT_MOST), (Z_BIAS, 0), (STENCIL, 1), (STENCIL_FAIL, KEEP))
        # into the map: the first draw follows a bias of 0, the second does not
        g.call('D3DDevice_SetRenderTarget', map_colors, map_depths)
        g.call('D3DDevice_SetViewport', g.place([0, 0, 64, 64, 0.0, 1.0]))
        g.call('D3DDevice_Clear', 0, 0, CLEAR_DEPTHS, 0, 1.0, 0)
        g.call('D3DDevice_SetPixelShaderProgram', plain)
        offset = (DEPTH_CLIP, 1), (OFFSET_AREAS, 1), (OFFSET_UNITS, 300.0), (OFFSET_SLOPE, 1.5)
        since = len(g.log)
        draw(*offset, (DEPTH_TEST, BY_Z), (Z_BIAS, 0))
        g.expect('a bias of 0 left the offset on', last_value(g, since, SET_POLY_OFFSET_FILL_ENABLE) == 0)
        draw(*offset)
        g.expect('there was no offset', last_value(g, since, SET_POLY_OFFSET_FILL_ENABLE) == 1)
        # the scene once more, with the map as a texture; then marks, which a bias brings nearer by one step and a quarter of the slope
        g.call('D3DDevice_SetRenderTarget', scene, scene_depths)
        g.call('D3DDevice_SetPixelShaderProgram', shader)
        g.call('D3DDevice_SetTexture', 0, map_depths)
        draw((OFFSET_AREAS, 0), (SHADOW_FUNCTION, GREATER), (DEPTH_CLIP, 0x10), (DEPTH_TEST, BY_W), (DEPTH_FUNCTION, EQUAL))      # 0x10: depths outside are held
        g.call('D3DDevice_SetTexture', 0, 0)
        draw((SHADOW_FUNCTION, NEVER), (DEPTH_FUNCTION, AT_MOST), (Z_BIAS, 1))
        g.expect('the bias has another size', [last_value(g, since, method) for method in (SET_POLYGON_OFFSET_BIAS, SET_POLYGON_OFFSET_SCALE_FACTOR)]
                 == [0xbf800000, 0xbe800000])           # -1 and -1/4 as floats
        g.call('D3DDevice_SetRenderStateNotInline', Z_BIAS, 0)
        # from target to target, without a depth buffer and with one again
        g.call('D3DDevice_SetRenderTarget', filtered[0], 0)
        g.call('D3DDevice_SetRenderStateNotInline', STENCIL, 1)              # stays off in the chip, as the depth test does
        for target in filtered[1], filtered[0]:
            g.call('D3DDevice_SetRenderTargetFast', target, 0, 0)
            draw()
        g.call('D3DDevice_SetRenderTarget', scene, 0)
        for depths in scene_depths, scene_depths, 0:
            g.call('D3DDevice_SetRenderTargetFast', scene, depths, 0)
            draw()
        g.call('D3DDevice_SetRenderTarget', g.call('D3DDevice_GetBackBuffer2', 0), 0)
        g.call('D3DDevice_Swap', 0)


@run
def own_commands(g):
    """Commands that the game writes into the push buffer itself: first those that begin the count of the visible pixels, then quads with all of their vertices.
    For the second ones there is some room left in the segment, but not enough, so the library has to begin a new one."""
    r = random.Random('own commands')
    make_device(g)
    g.call('D3DDevice_LoadVertexShaderProgram', g.place(program(12)), 0)
    g.call('D3DDevice_SelectVertexShaderDirect', g.place(slots((0, 0, floats(3)), (0, 12, floats(2)))), 0)
    count_visible_pixels(g)                            # this also sends all states that were waiting, so none asks for room below
    size = 28 * 5                                      # dwords: 28 vertices of five values each
    vertices = struct.unpack(f'<{size}I', plain_bytes(r, 4 * size))
    fill_segment(g, room=9)
    limit = g.member('limit')
    write_commands(g, head(SET_BEGIN_END, 1), QUADS, head(INLINE_ARRAY, size, True), *vertices, head(SET_BEGIN_END, 1), 0)
    g.expect('no new segment was begun', g.member('limit') != limit)
    g.call('D3DDevice_Swap', 0)
    g.expect('no quads were begun', (SET_BEGIN_END, QUADS) in g.commands())


@run
def no_room(g):
    """Each function that writes commands, called when the segment of the push buffer is full: so it has to begin a new one first."""
    r = random.Random('no room')
    g.call('Direct3D_SetPushBufferSize', 128 * 1024, 16 * 1024)
    make_device(g)
    texture = make_texture(g, 32, 32)
    surface = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, usage=1), 0)
    palette = g.call('D3DDevice_CreatePalette2', 1)
    shader = g.place([r.getrandbits(18) for _ in range(60)])
    values = g.place([any_float(r) for _ in range(64)])
    elements = g.place(slots((0, 0, floats(3)), (0, 12, floats(2))))
    handle = make_shader(g, r, 0x10, 1)
    indices = g.place(struct.pack('<600H', *PLAIN_INDICES[:600]))
    calls = [('D3DDevice_SetRenderState_' + name, any_value(r, STATES[state])) for state, name in NAMES.items()]
    calls += [('D3DDevice_SetRenderState_Simple', 1 << 18 | 0x300, 1), ('D3DDevice_SetTextureStageState_TexCoordIndex', 1, 0x20001),
              ('D3DDevice_SetTextureStageState_BorderColor', 2, 0x11223344), ('D3DDevice_SetTextureStageState_ColorKeyColor', 1, 0x55667788),
              ('D3DDevice_SetTextureStageState_BumpEnv', 1, 22, 0x3f000000), ('D3DDevice_LoadVertexShaderProgram', g.place(program(9)), 3),
              ('D3DDevice_SelectVertexShaderDirect', elements, 3), ('D3DDevice_SetVertexShaderInputDirect', elements, 1, make_streams(g, r, 1)),
              ('D3DDevice_DrawIndexedVertices', TRIANGLES, 600, indices), ('D3DDevice_DrawVertices', QUADS, 0, 1000), ('d3d_load_shader', handle, 20),
              ('d3d_select_shader', handle, 20), ('d3d_set_vertex_shader', 0x142), ('D3DDevice_SetShaderConstantMode', PROGRAM_CONSTANTS),
              ('D3DDevice_SetVertexShaderConstant1_3f71d0', 5, values), ('D3DDevice_SetVertexShaderConstant1_3f7230', 6, values),
              ('D3DDevice_SetVertexShaderConstant4_3f7280', 7, values), ('D3DDevice_SetVertexShaderConstants_3f7330', 8, values, 64),
              ('d3d_set_vertex_constants', 9, values, 64), ('D3DDevice_SetPixelShaderProgram', shader), ('D3DDevice_SetPixelShaderProgram', 0),
              ('D3DDevice_SetTexture', 0, texture), ('D3DDevice_SetTexture', 0, 0), ('D3DDevice_SetPalette', 1, palette), ('LazySetState',),
              ('D3DDevice_SetRenderTarget', surface, 0), ('D3DDevice_SetScissors', 0, 0, 0), ('D3DDevice_SetStipple', values),
              ('D3DDevice_Clear', 0, 0, CLEAR_COLORS, 1, 1.0, 0), ('d3d_copy_rectangles', surface, 0, 0, surface, 0), ('D3DDevice_FlushVertexCache',),
              ('D3DDevice_EndVisibilityTest', 3), ('D3DDevice_InsertCallback', 1, g.function(9, lambda *_: None), 7), ('D3DDevice_BeginPush', 2000),
              ('D3DDevice_SetDepthClipPlanes', 0.0, 1.0, 1), ('D3DDevice_SetBackBufferScale', 0.5, 0.5), ('D3DDevice_Swap', 0)]
    calls.insert(-3, ('D3DDevice_SetRenderTarget', g.call('D3DDevice_GetBackBuffer2', 0), 0))
    for name, *arguments in calls:
        fill_segment(g)
        g.call(name, *arguments)
    for name, *arguments in (('Begin', LINES), ('SetVertexData2f', 9, 1.0, 2.0), ('SetVertexData2s', 9, 3, 4), ('SetVertexData4ub', 3, 1, 2, 3, 4),
                             ('SetVertexDataColor', 4, 0x12345678), ('SetVertexData4f', 0, 1.0, 2.0, 3.0, 1.0), ('SetVertexData4f', 0, 1.0, 3.0, 2.0, 1.0),
                             ('End',)):
        fill_segment(g)
        g.call('D3DDevice_' + name, *arguments)
    g.call('D3DDevice_Swap', 0)


@run
def no_room_halfway(g):
    """The segment of the push buffer becomes full in the middle of a call. Each function that asks more than once whether there is room is called again and
    again, and each time the segment ends a little later. The segments are small, so that some commands are longer than half of one."""
    r = random.Random('no room halfway')
    g.call('Direct3D_SetPushBufferSize', 64 * 1024, 4 * 1024)
    make_device(g, effect=3)                                # each swap draws a copy of the picture
    surface = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, LINEAR_A8R8G8B8, usage=1), 0)
    handle, elements, long = make_shader(g, r, 0x10, 1), g.place(slots((0, 0, floats(3)))), g.place(program(130))
    indices = g.place(struct.pack('<600H', *PLAIN_INDICES[:600]))
    few, parameters = range(1, 12), g.place(make_parameters(effect=3))
    # in front of each function for how many dwords there is still room, one number for each call
    calls = [((1, 60), 'D3DDevice_BeginPush', 400), ((1, 60), 'D3DDevice_DrawVertices', QUADS, 0, 60000),
             ((1, 60), 'D3DDevice_DrawIndexedVertices', TRIANGLES, 600, indices), (range(1, 40, 3), 'D3DDevice_LoadVertexShaderProgram', long, 3),
             (few, 'd3d_load_shader', handle, 20), (few, 'D3DDevice_SelectVertexShaderDirect', elements, 3), (few, 'd3d_set_vertex_shader', 0x142),
             *(((room,), 'D3DDevice_SetRenderState_' + name, value) for name in ('ZEnable', 'Dxt1NoiseEnable') for room in few for value in (1, 0)),
             (few, 'D3DDevice_SetRenderState_MultiSampleAntiAlias', 0), (few, 'D3DDevice_SetBackBufferScale', 0.5, 0.5),
             (range(1, 60, 4), 'd3d_copy_rectangles', surface, 0, 0, surface, 0), (range(1, 130, 2), 'D3DDevice_Swap', 0),
             (range(131, 400, 6), 'D3DDevice_Swap', 0), (range(1, 400, 25), 'D3DDevice_Reset', parameters)]
    for rooms, name, *arguments in calls:
        for room in rooms:
            fill_segment(g, room)
            g.call(name, *arguments)
    g.call('D3DDevice_Release')
    g.call('Direct3D_SetPushBufferSize', 32 * 1024, 2 * 1024)       # a list of indices, and a long program, want more than a whole segment
    make_device(g)
    for name, *arguments in (('D3DDevice_DrawIndexedVertices', TRIANGLES, 600, indices), ('D3DDevice_LoadVertexShaderProgram', long, 3)):
        fill_segment(g, 1)
        g.call(name, *arguments)


@run(pace=40)
def fences(g):
    """Fences and waiting for them, near and far away, while the chip is slow; then until it is idle."""
    r = random.Random('fences')
    make_device(g)
    known = [g.call('d3d_set_fence', 0)]
    for turn in range(120):
        for _ in range(r.choice((0, 3, 30, 400))):
            g.call('D3DDevice_SetRenderState_FogColor', turn)
        known.append(g.call('d3d_set_fence', 0))
        if turn % 4 == 0:
            g.call('d3d_wait_for_fence', r.choice(known[-6:]), 2)
        if turn % 9 == 0:
            g.call('D3DDevice_IsBusy')
        if turn % 20 == 19:
            g.call('d3d_kick_and_wait', g.DEVICE)
    for more, back in ((150, 149), (150, 80), (300, 290)):      # one that is not among the last fences any more
        many = [g.call('d3d_set_fence', 2) for _ in range(more)] + [g.call('d3d_set_fence', 0)]
        g.call('d3d_wait_for_fence', many[-back], 2)
    g.call('D3DDevice_Release')
    g.call('Direct3D_SetPushBufferSize', 128 * 1024, 4 * 1024)      # and old ones with whole segments behind them
    make_device(g)
    for more, back in ((600, 560), (300, 290), (900, 400)):
        many = [g.call('d3d_set_fence', 2) for _ in range(more)]
        g.call('d3d_wait_for_fence', many[-back], 2)


@run(pace=200)
def callbacks(g):
    """Functions of the game that the library calls: when the chip comes to a place in the push buffer, at each retrace, and when a picture is ordered."""
    make_device(g, buffers=2, interval=1)
    seen = {'chip': [], 'retrace': [], 'swap': []}
    g.call('D3DDevice_SetVerticalBlankCallback', g.function(2, lambda data: seen['retrace'].append(g.words(data, 3))))
    g.set_member('swap_callback', g.function(3, lambda data: seen['swap'].append(g.words(data, 5))))
    at = g.function(4, lambda context: seen['chip'].append(context))
    for turn in range(12):
        g.call('D3DDevice_InsertCallback', 1, at, 1000 + turn)
        g.call('D3DDevice_InsertCallback', 0, at, 0)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_COLORS, turn, 1.0, 0)
        g.call('D3DDevice_Swap', 0)
        for _ in range(turn % 3):
            g.retrace()
    g.call('d3d_kick_and_wait', g.DEVICE)
    g.log.append(('note', f'the game has seen {seen}'))
    g.expect('not all callbacks came', seen['chip'] == list(range(1000, 1012)) and len(seen['swap']) == 12 and len(seen['retrace']) > 12)


@run
def swaps(g):
    """Pictures shown in all ways: by exchange and by copy, in one step and in several, with each interval, and with a scale for the back buffer."""
    r = random.Random('swaps')
    for buffers, samples, effect in ((1, 0, 1), (2, 0, 1), (1, 0, 3), (2, 0x1022, 1), (1, 0x1121, 1)):
        make_device(g, buffers=buffers, samples=samples, effect=effect, interval=1)
        for interval in (0, 1, 2, 4, 0x80000000, 0x80000001):
            g.call('D3DDevice_SetRenderStateNotInline', INTERVAL, interval)
            for flags in (0, 5, 2, 4) if g.member('flags') & 0x4000 else (0, 4):       # the device copies at each swap
                g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, r.getrandbits(32), 1.0, 0)
                g.call('D3DDevice_Swap', flags)
                if r.random() < 0.3:
                    g.retrace()
            g.call('D3DDevice_SetBackBufferScale', *r.choice(((1.0, 1.0), (0.5, 0.5), (1.0, 0.75))))
        g.call('D3DDevice_SetBackBufferScale', 1.0, 721 / 960)          # an odd number of lines of samples
        g.call('D3DDevice_Release')


@run
def swap_while_drawing_elsewhere(g):
    """A picture is ordered while the game draws into a texture. The chip has to wait until the old picture has left the display, but is told so only when the
    back buffer becomes the target again, or when a scale turns the swaps into copies."""
    make_device(g, interval=1)
    back = g.call('D3DDevice_GetBackBuffer2', 0)
    texture = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 64, 64, usage=1), 0)
    for turn, (name, *arguments) in enumerate((('D3DDevice_SetRenderTarget', back, 0), ('D3DDevice_SetRenderTargetFast', back, 0, 0),
                                               ('D3DDevice_SetBackBufferScale', 0.5, 0.5), ('D3DDevice_SetBackBufferScale', 1.0, 1.0))):
        g.call('D3DDevice_SetRenderTarget', texture, 0)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_COLORS, turn, 1.0, 0)
        g.call('D3DDevice_Swap', 0)
        g.call('D3DDevice_SetRenderTarget', 0, 0)            # keeps the texture
        g.call(name, *arguments)
    g.call('D3DDevice_SetRenderTarget', back, 0)
    g.call('D3DDevice_Swap', 0)


@run
def stopped_after_a_kick(g):
    """A debugger may have the library stop the chip after the first kick, to see what the processor alone does: from then on all counts as done at once."""
    make_device(g)
    g.write_table(0x404fd0, [1])                             # g_stop_after_kick, which only a debugger sets
    for turn in range(4):
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, turn, 1.0, 0)
        g.call('D3DDevice_Swap', 0)
        g.call('D3DDevice_KickPushBuffer')
        g.call('d3d_kick_and_wait', g.DEVICE)
        g.call('d3d_wait_for_fence', g.call('d3d_set_fence', 0), 2)
        g.call('D3DDevice_IsBusy')
    g.expect('the device is still held', g.call('D3DDevice_Release') == 0)


@run
def copied_swaps(g):
    """Swaps that copy the picture, by drawing it: the library saves the states of the game before and puts them back after. The game has a pixel shader or
    states of the stages, a program or fixed rules for its vertices, textures on all stages, and a depth buffer or none."""
    r = random.Random('copied swaps')
    for turn, (buffers, samples, pure) in enumerate(((1, 0, False), (2, 0x1022, False), (1, 0x2022, True))):
        make_device(g, buffers=buffers, samples=samples, effect=3, interval=1, pure=pure, depth=0 if turn == 1 else D24S8)
        handle = make_shader(g, r, 0x11, 1)
        textures = [make_texture(g, 16, 16, form) for form in (A8R8G8B8, DXT1, R5G6B5, 0x28)]
        for flags in (0, 0, 1, 4, 5, 0, 2, 4, 0):             # all at once, or draw it, let the game draw it, and finish
            for stage in range(4):
                g.call('D3DDevice_SetTexture', stage, r.choice([0, *textures]))
                g.call('d3d_set_stage_state', stage, 12, r.randrange(1, 27))
            for _ in range(6):
                set_any_state(g, r)
            g.call('D3DDevice_SetPixelShaderProgram', r.choice((0, g.place([r.getrandbits(18) for _ in range(60)]))))
            g.call('d3d_set_vertex_shader', r.choice((handle, 0x142, 0x144)))
            g.call('D3DDevice_DrawVertices', TRIANGLES, 0, 3)
            g.call('D3DDevice_Swap', flags)
        g.call('D3DDevice_Release')


@run(pace=150)
def visibility(g):
    """Tests that count visible pixels: several at once, in more than one block of results, asked for before and after they are finished."""
    make_device(g)
    pixels, time = g.place([0]), g.place([0, 0])
    for turn in range(40):
        index = turn * 37 % 600
        count_visible_pixels(g)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_COLORS, turn, 1.0, 0)
        g.call('D3DDevice_EndVisibilityTest', index)
        for _ in range(50):
            if g.call('D3DDevice_GetVisibilityTestResult', index, pixels, time) == 0:
                break
            g.chip_works()


def record(g, memory, size, vertices):
    """Records commands into memory of the game. The game's executable has no function that begins this, so the run sets the members of the device.
    Returns the address where the recording ends."""
    outside, limit = g.member('put'), g.member('limit')
    g.set_member('outside_put', outside)
    g.set_member('recording', g.place([0x20001, memory, 0, size]))
    g.set_member('recorded', 0)
    g.set_member('flags', g.member('flags') | 4)
    g.set_member('put', memory)
    g.set_member('limit', memory + size - 129 * 4)
    g.call('D3DDevice_SetVertexShaderConstant4_3f7280', 10, g.place([float(i) for i in range(16)]))
    g.call('D3DDevice_SetRenderState_FogColor', 0xff112233)
    g.call('D3DDevice_Begin', TRIANGLES)
    for i in range(vertices):
        g.call('D3DDevice_SetVertexData4f', 0, float(i), float(i), 0.0, 1.0)
    g.call('D3DDevice_End')
    g.call('D3DDevice_KickPushBuffer')
    g.call('d3d_kick_and_wait', g.DEVICE)
    end = g.member('put')
    g.set_member('put', outside)
    g.set_member('limit', limit)
    g.set_member('flags', g.member('flags') & ~4)
    g.set_member('recording', 0)
    return end


@run(pace=60)
def recorded(g):
    """Commands that are recorded into memory of the game, and played again out of the push buffer, four times, the last three with a change. A software
    command in front of them brings the change in and says where the chip goes on after them."""
    make_device(g)
    memory = g.physical([0] * 1024)
    end = record(g, memory, 4096, 120)
    g.expect('nothing was recorded', end > memory)
    changed = g.place([4, 12, 0x3f000000, 0xffffffff])       # one block: 4 bytes at distance 12, a constant; then the end
    for turn in range(4):
        push = g.call('D3DDevice_BeginPush', 3)
        patch = [(push + 12) & 0xfffffff | (0x20000000 if turn else 0), 0, end, changed, memory]
        if turn == 2:                                       # the change is one of those that the device keeps
            command = 5 << 5 | 13
            g.set_member('patches', patch, 5 * 20)
        else:
            place = g.physical(patch, 64)                   # so there is room behind it: with 64 bits a patch is longer
            g.memory.holds(place, 's_patch')
            command = (place & 0x7ffffff) << 5 | (12 if turn == 3 else 14)
        g.set_member('patches_waiting', int(turn > 1))
        g.memory.write(push, struct.pack('<3I', 1 << 18 | 0x100, command, (memory & 0xfffffff) | 1))
        g.call('D3DDevice_EndPush', push + 12)
        before = len(g.log)
        fence = g.call('d3d_set_fence', 0)
        g.call('D3DDevice_IsBusy')                          # while the chip is among the recorded commands
        g.call('D3DDevice_MakeSpace')
        g.call('d3d_wait_for_fence', fence, 2)
        told = g.commands(before)
        g.expect('the recording was not played', (0x17fc, TRIANGLES) in told and (0x1a00, 0x42ee0000) in told)      # and its last vertex, 119
        g.expect('the change did not arrive', ((0xb80, 0x3f000000) in told) == bool(turn))
    record(g, memory, 4096, 300)                            # more than there is room for: it begins again, and counts what it has written over
    g.expect('it was not told how long the recording is', g.member('recorded') > 3000)


def fence_reached(g):
    """The number of the last fence that the chip has come to."""
    return g.memory.read32(g.member('gpu_time'))


def sleeps(g):
    """How often the library has slept until the chip came to a fence."""
    return sum(entry[:2] == ('kernel', 'KeWaitForSingleObject') for entry in g.log)


@run(pace=60)
def fence_near_a_recording(g):
    """The game waits for a fence right behind recorded commands, while the chip is still among these: its place in the push buffer is not known then. The
    library goes by the next fence, which is this one, and so it does not sleep. The push buffer has been full once before."""
    g.call('Direct3D_SetPushBufferSize', 64 * 1024, 4 * 1024)
    make_device(g)
    memory = g.physical([0] * 1024)
    end = record(g, memory, 4096, 120)
    while g.member('wraps') == 0:
        fill_segment(g)
        g.call('D3DDevice_SetRenderState_FogColor', 0)
    g.call('d3d_kick_and_wait', g.DEVICE)
    push = g.call('D3DDevice_BeginPush', 1)
    g.memory.write32(push, (memory & 0xfffffff) | 1)            # the chip goes there, and at the end back again
    g.memory.write32(end, (push + 4 & 0xfffffff) | 1)
    g.call('D3DDevice_EndPush', push + 4)
    fence, before = g.call('d3d_set_fence', 0), sleeps(g)
    g.call('d3d_wait_for_fence', fence, 2)
    g.expect('it has slept', sleeps(g) == before)
    g.expect('the chip is not there yet', fence_reached(g) == fence)


def catch_up(g, behind):
    """The game writes faster than the chip reads: the library is about to begin a new round of the push buffer when the chip still has so many bytes to read of
    the round before, up to the jump to the start. The library has to wait, or it would write over commands that the chip has not seen."""
    size, last_piece = 128 * 1024, 108 * 1024                  # bytes; behind this place the library takes all that is left for one piece
    g.call('Direct3D_SetPushBufferSize', size, 16 * 1024)
    make_device(g)
    count_visible_pixels(g)                                     # this also sends all states that were waiting, so none asks for room below
    start = g.member('push_start')

    def next_piece():
        """Fills the present piece of the push buffer, and has the library begin the next one. Returns where the present one ended."""
        fill_segment(g)
        end = g.member('put')
        g.call('D3DDevice_SetRenderState_FogColor', 0)
        return end - start

    def chip_reads_up_to(place):
        """The chip goes on to this place of its round. After that it reads one dword each time that the library looks."""
        left = place + (start & 0xfffffff) - g.chip.read(QUEUE_GET, 4) >> 2
        g.expect('the chip is somewhere else', left > 0)
        g.chip.state.pace = left
        g.chip.pass_time()
        g.chip.state.pace = 1

    while next_piece() < last_piece:
        pass
    g.chip.state.pace = 1
    jump = next_piece()                                         # here the round ends, and the chip is still in its last piece
    g.expect('the round is not over', g.member('wraps') == 1)
    chip_reads_up_to(jump - 0x1000)
    while g.member('put') - start < last_piece - 16 * 1024:
        next_piece()
    fill_segment(g)
    chip_reads_up_to(jump - behind)
    before = fence_reached(g)
    g.call('D3DDevice_EndPush', g.call('D3DDevice_BeginPush', size // 16))      # more than there is room for in the rest of this round
    g.expect('the library has not waited', g.member('wraps') == 2 and fence_reached(g) > before)
    g.chip.state.pace = 0
    g.call('d3d_kick_and_wait', g.DEVICE)


@run
def round_begins_before_the_chip_is_done(g):
    """The library begins a new round of the push buffer while the chip is still at the end of the one before."""
    catch_up(g, 0x800)


@run
def round_begins_where_the_chip_is(g):
    """The same, but just then the chip has come to the start, too, and has a whole round to read: it looks as if the library were behind it by nothing."""
    catch_up(g, 4)                                              # the library looks twice before it decides, and the second time the chip has jumped
