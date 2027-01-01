"""The graphics library: what a game calls, from the device to the swap, and everything that the chip is told. The calls and their values are made up; the rows of
random calls are the same in each run. Begin with triangle in device_runs.py. Here are the runs in which the game writes into the library's tables or asks it
questions, the random ones, and the list of all."""
import random
import struct
import zlib

import device_runs
import drawing_runs
import texture_runs
from game import Games
from graphics_calls import (A8R8G8B8, CLEAR_ALL, CUBE, D16, DXT1, LINEAR_R5G6B5, LINEAR_X8R8G8B8, P8, PLAIN_INDICES, R5G6B5, STAGE_STATES, STATES,
                            TRIANGLES, TWO_SIDED, VERTEX_BLEND, VOLUME, any_float, any_matrix, any_value, floats, identity, make_device, make_shader,
                            make_streams, make_texture, projection, set_any_stage_state, set_any_state, slots)
from compare_values import run_of_values
from runs import runs_into  # native/system/tests

RUNS = {**device_runs.RUNS, **texture_runs.RUNS, **drawing_runs.RUNS}
run = runs_into(RUNS)                                  # its setup: see GraphicsConsole


# ---- what the game writes itself

@run
def own_tables(g):
    """The game writes states into the library's tables itself, marks them as changed, and lets the next draw send them; and this run does the same for
    lights, materials and ordinary streams, which the library has but for which the game's executable has no functions."""
    r = random.Random('tables')
    make_device(g)
    g.call('d3d_set_vertex_shader', 0x1d2)
    stream = g.place([1, g.physical([r.random() for _ in range(300)]) & 0xfffffff, 0])
    g.write_table(0x408458, [36, 0, stream])               # g_stream_sources[0]: stride, distance, buffer
    indices = g.place(struct.pack('<6H', *range(6)))
    for turn in range(60):
        changed = 0x40                                      # the streams
        for _ in range(5):
            stage, state = r.randrange(4), r.randrange(12)
            g.write_table(0x404dd0 + 128 * stage + 4 * state, [any_value(r, STAGE_STATES[state])])
            changed |= 1 << stage
            state = r.randrange(92, 124)
            g.write_table(0x407498 + 4 * state, [any_value(r, STATES[state])])
            changed |= 0x2000 | 0x100 | 0x1000 | 0x200
        for side in range(2):
            g.set_member('materials', [r.random() for _ in range(16)] + [r.choice((0.0, 1.0, 5.0, 20.0, 80.0, 500.0))], 68 * side)
        light = make_light(r)
        number = r.randrange(8)
        kinds = g.member('light_kinds') & ~(3 << 2 * number)
        if turn % 5 == 4:
            g.set_member('lights', 0, 4 * number)
        else:
            g.set_member('lights', g.place(light, 16), 4 * number)
            kinds |= {3: 1, 1: 2, 2: 3}[light[0]] << 2 * number
        g.set_member('light_kinds', kinds)
        changed |= 0x10000 << number | r.choice((0, 0x8000))
        g.call('D3DDevice_SetRenderStateNotInline', TWO_SIDED, int(turn % 3 == 0))
        g.call('D3DDevice_SetRenderStateNotInline', VERTEX_BLEND, r.choice((0, 0, 1, 3)))
        g.call('d3d_set_matrix', r.choice((0, 6, 7, 8, 9)), g.place(any_matrix(r)))
        g.write_table(0x407490, [g.memory.read32(0x407490) | changed])        # g_changes
        if turn >= 30:                                      # and the push buffer is full somewhere in the middle of the call
            drawing_runs.fill_segment(g, 3 * (turn - 30) + 1)
        if turn % 2:
            g.call('D3DDevice_DrawIndexedVertices', TRIANGLES, 6, indices)
        else:
            g.call('D3DDevice_DrawVertices', TRIANGLES, 0, 6)


def make_light(r):
    """The record of a light, with the part that the library's own function would calculate."""
    kind = r.randrange(1, 4)
    direction = [r.uniform(-1, 1) for _ in range(3)]
    return [kind, *(r.random() for _ in range(12)), *(r.uniform(-20, 20) for _ in range(3)), *direction, r.uniform(1, 100), 1.0, 1.0, r.random(), 0.0, 0.5, 1.0,
            0, *(-x for x in direction), 0.0, -0.5, 1.5, r.uniform(1, 4), r.uniform(-3, 0)]


@run
def pixel_shaders(g):
    """Pixel shaders of the game, with and without a last combiner of their own, fitted to the textures or not, and changed afterwards by single states."""
    r = random.Random('pixels')
    make_device(g)
    textures = [make_texture(g, 32, 32), make_texture(g, 32, 32, kind=CUBE), make_texture(g, 32, 32, kind=VOLUME, depth=4), make_texture(g, 32, 32, D16)]
    for turn in range(80):
        definition = [r.getrandbits(32) for _ in range(60)]
        if turn % 3 == 0:
            definition[8] = definition[9] = 0
        definition[54] = sum(r.choice((0, 1, 2, 3, 4, 5, 6, 7, 10, 13, 14, 17)) << 5 * i for i in range(4))
        definition[59] = r.choice((0, 0x100))
        for stage in range(4):
            g.call('D3DDevice_SetTexture', stage, r.choice([0, *textures]))
        g.call('D3DDevice_SetPixelShaderProgram', g.place(definition) if turn % 7 else 0)
        for _ in range(3):
            g.call('D3DDevice_SetRenderStateNotInline', r.choice((*range(57), 136, 148)), r.getrandbits(20))
        g.call('d3d_set_stage_state', r.randrange(4), r.randrange(22, 28), any_float(r))
        g.call('LazySetState')


@run
def questions(g):
    """What a debugger may ask the library about the device."""
    make_device(g)
    answer, address = g.place([0] * 257), g.place([0])
    g.memory.holds_address(address)                        # for a surface, a texture, or the place in the push buffer
    with_address = *range(0x88000001, 0x88000009), 0x88000012, 0x88000013
    for size in range(4):                                   # 256, 128, 64 and 32 colors
        palette = g.call('D3DDevice_CreatePalette2', size)
        g.memory.write(g.call('D3DPalette_Lock2', palette, 0x20), bytes(range(128)))
        g.call('D3DDevice_SetPalette', 1, palette)
        g.call('d3d_answer_question', 0x8b000001, answer)
    g.call('D3DDevice_SetTexture', 2, make_texture(g))
    for question in (*(0x89000000 + i for i in range(0, 166, 5)), *(0x8a000000 + stage * 256 + state for stage in range(4) for state in range(0, 32, 3)),
                     0x8b000000, 0x8b000004, 0x87000001, *range(0x88000001, 0x88000015), 0x8a000400, 0x12345678):
        g.memory.write32(address, 0)                       # so that half an address shows
        g.call('d3d_answer_question', question, address if question in with_address else answer)
    g.call('d3d_fill_unused_table')


@run
def films(g):
    """The tool on another computer that makes films: it asks for the version, gets a film from memory, then one that is written into a file and played."""
    make_device(g)

    def order(command, data=None):
        """The tool gives an order, and the next swap carries it out. Returns the answer, which the tool takes away."""
        if data is not None:
            g.set_member('tool_data', data)
        g.set_member('tool_command', command)
        g.call('D3DDevice_Swap', 0)
        answer = g.member('tool_command')
        g.set_member('tool_command', 0)
        return answer

    def take_frame():
        """The tool has fetched a frame."""
        fetched.append(zlib.crc32(g.side.read(g.member('tool_data'), 64)))
        g.set_member('tool_command', 0)

    fetched, version = [], g.place([0] * 8)
    g.kernel.while_asleep = take_frame
    g.expect('the version has no answer', order(0x41000000, g.place([1, version])) == 0x43000000 and g.side.text(version).endswith(b'Release'))
    g.expect('a question without an answer got one', order(0x41000000, g.place([2, version])) == 0x44000004)
    for options in 0x01, 0x16, 0x23, 0x35, 0x46, 0x50, 0x65, 0x76, 0x80, 0x97:       # sizes, colors, how often, in memory or in a file
        g.expect('no film was begun', order(0x21000000, g.place([options, 1, 1, 0])) == 0x22000000)
        for _ in range(4):
            g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0xff000000 | options, 1.0, 0)
            g.call('D3DDevice_Swap', 0)
        if options & 0x80:
            g.kernel.late = 1                               # the last frame is not written yet
            g.call('D3DDevice_Swap', 0)
            g.expect('the film is not played', order(0x29000000) == 0x2a000000)
            for _ in range(3):
                g.call('D3DDevice_Swap', 0)
        g.expect('the film does not end', order(0x23000000) == 0x24000000)
    g.expect('the tool got too few frames', len(fetched) >= 30)


# ---- everything together

def random_calls(name, seed, pace=None, pure=False, crowded=False):
    """Makes a run of random calls, which `seed` chooses. crowded: in front of each the segment of the push buffer is filled but for a few dwords, so that it is full somewhere in the
    middle of the call."""
    def run_calls(g):
        r = random.Random(f'rows {seed}')
        g.call('Direct3D_SetPushBufferSize', r.choice((512, 1024)) * 1024, r.choice((16, 32)) * 1024)
        make_device(g, buffers=r.choice((1, 2)), interval=r.choice((1, 0x80000000)), pure=pure)
        textures = [make_texture(g, 32, 32, form) for form in (A8R8G8B8, DXT1, R5G6B5, P8)]
        textures += [make_texture(g, 32, 32, kind=CUBE), make_texture(g, 40, 20, LINEAR_R5G6B5)]
        surfaces = [g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 128, 128, form, usage=1), 0) for form in (A8R8G8B8, LINEAR_X8R8G8B8, R5G6B5)]
        surfaces.append(g.call('D3DDevice_GetBackBuffer2', 0))
        depth = g.place([0])
        g.call('D3DDevice_GetDepthStencilSurface', depth)
        depth = g.memory.read32(depth)
        handles = [make_shader(g, r, flags, 1) for flags in (0x10, 0x11, 0x400)] + [0x142, 0x144, 0x1c2, 0x252, 0x112]
        indices = g.place(struct.pack('<3000H', *r.choices(PLAIN_INDICES[:2000], k=3000)))
        elements = g.place(slots(*[(i % 2, 4 * i, floats(2)) for i in range(16)]))
        buffers = [make_streams(g, r, 2) for _ in range(3)]
        out = g.place([0] * 8)
        choices = [
            lambda: set_any_state(g, r),
            lambda: set_any_state(g, r),
            lambda: set_any_stage_state(g, r),
            lambda: set_any_stage_state(g, r),
            lambda: g.call('D3DDevice_SetTexture', r.randrange(4), r.choice([0, *textures])),
            lambda: g.call('d3d_set_vertex_shader', r.choice(handles)),
            lambda: g.call('d3d_set_matrix', r.choice((0, 1, 2, 3, 6, 7)),
                           g.place(r.choice((any_matrix(r), identity(), projection(), projection(0.5, 100.0))))),
            lambda: g.call('d3d_set_matrix', r.randrange(2, 6), g.place([any_float(r) for _ in range(16)])),      # of a texture: it needs no inverse
            lambda: g.call('D3DDevice_SetVertexShaderInputDirect', elements, 2, r.choice(buffers)),
            lambda: g.call('D3DDevice_SetVertexShaderInputDirect', 0, 0, 0),
            lambda: g.call('D3DDevice_DrawIndexedVertices', r.randrange(1, 11), r.randrange(1, 400), indices + 2 * r.randrange(2000)),
            lambda: g.call('D3DDevice_DrawVertices', r.randrange(1, 11), r.choice((1, r.randrange(100))), r.randrange(1, 700)),
            lambda: g.call('d3d_set_vertex_constants', r.randrange(100), g.place([any_float(r) for _ in range(64)]), 4 * r.randrange(1, 17)),
            lambda: g.call('D3DDevice_SetRenderTarget', *r.choice([(surface, 0) for surface in surfaces] + [(surfaces[3], depth)])),
            lambda: g.call('D3DDevice_SetViewport', g.place([r.randrange(40), r.randrange(40), r.randrange(1, 700), r.randrange(1, 500), 0.0, 1.0])),
            lambda: g.call('D3DDevice_Clear', 0, 0, r.choice((0xf0, 0xf3)), r.getrandbits(32), r.random(), r.randrange(256)),
            lambda: g.call('d3d_wait_for_fence', g.call('d3d_set_fence', 0), 2),
            lambda: g.call('D3DDevice_SetShaderConstantMode', r.choice((0, 0, 1, 0x11))),
            lambda: g.call('D3DDevice_SetPixelShaderProgram', r.choice((0, 0, g.place([r.getrandbits(18) for _ in range(60)])))),
            lambda: g.call('D3DTexture_LockRect', r.choice(textures[:4]), 0, out, 0, 0),
            lambda: g.call('D3DDevice_SetIndices', 0, r.choice((1, r.randrange(50)))),
            lambda: g.call('D3DDevice_Swap', 0) if g.member('render_target') == surfaces[3] else None]
        for _ in range(900):
            if crowded:
                drawing_runs.fill_segment(g, r.randrange(1, 130))
            r.choice(choices)()
    run_calls.__name__ = name
    run_calls.__doc__ = ('A row of 900 random calls' + (' on a "pure" device, which keeps no copies' if pure else '')
                         + (', each with a push buffer that is nearly full' if crowded else '') + '.')
    run(run_calls, pace=pace)


random_calls('random_calls', 0)
random_calls('random_calls_beside_a_slow_chip', 4, pace=2000)
random_calls('random_calls_on_a_pure_device', 5, pure=True)
random_calls('random_calls_without_room', 6, pace=2000, crowded=True)


run(run_of_values('d3d8'))
TESTS = Games('d3d8', RUNS)
# faults for native/run_tests.py --faults: a file, what stands there, what is put in its place, what that does
FAULTS = [
    ('push_buffer.cpp', '(g_push_buffer_size >> 1)', '(g_push_buffer_size >> 2)', 'when the push buffer is full, a quarter of it is freed and not half'),
    ('push_buffer.cpp', 'return reserve_push(count + 1);', 'return begin_push(g_current_device);',
     'when the game wants to write commands itself, nobody looks whether they fit into the segment'),
    ('combiners.cpp', 'place = k_input_a | k_input_complement;', 'place = k_input_a;',
     'of the 26 operations of a texture stage one forgets to turn a color round'),
    ('interrupts.cpp', 'READ(registers, NV_PFIFO_CACHE1_DMA_GET) + 4);', 'READ(registers, NV_PFIFO_CACHE1_DMA_GET) + 8);',
     'behind a dword that is no command the chip passes over one more'),
    ('miniport.cpp', 'value = chip_time(registers) + time;', 'value = time;', 'the alarm of the game counts from the start of the chip, not from now'),
    ('formats.cpp', '((bytes) + 127 & ~127)', '((bytes) + 63 & ~63)', 'the faces of a small cube texture begin too early'),
    ('render_states.cpp', 'height = (height + 1) >> 1;', 'height = height >> 1;', 'with four samples for a pixel the last line of an odd number is not drawn'),
    ('textures_and_viewport.cpp', 'if (matrix[10] != matrix[11] && matrix[10] != 0.0f)', 'if (matrix[10] != matrix[11])',
     'a projection without depth gives a near plane that is no number'),
    ('push_buffer.cpp', '\t\t\tif (!(parent->common & k_resource_held))\n\t\t\t\td3d_destroy_resource(parent);\n', '',
     'a texture stays in memory if a level of it was the last to ask for it'),
    ('push_buffer.cpp', '\t\tresource = parent;\n\t}\n\tdword lock_time', '\t}\n\tdword lock_time',
     'a wait for a level of a texture ends while the chip still reads the texture'),
    ('render_states.cpp', '\t\tg_device.close();\n', '', 'when there is no memory for the device, what it has already is lost'),
    ('shaders_and_targets.cpp', 'if ((device->flags & k_device_stall_later) && target == device->back_buffer)', 'if (0)',
     'the game draws into the back buffer again while the display still shows it'),
    ('push_buffer.cpp', '\t\tdevice->miniport.flip_count = device->swap_count;\n', '\t\tdevice->miniport.flip_count = device->swap_count - 1;\n',
     'without the chip the last picture counts as not shown yet'),
    ('push_buffer.cpp', '\t\ts_fence *fence = d3d_find_fence(time);\n\t\tif (fence != 0)', '\t\ts_fence *fence = d3d_find_fence(time);\n\t\tif (0)',
     'while the chip is among recorded commands each fence counts as a whole round away'),
    ('push_buffer.cpp', '\t\t\tif (get > device->put)\n', '\t\t\tif (0)\n',
     'the library begins a new round though the chip is not done with the end of the one before'),
    ('push_buffer.cpp', '\t\t\tif (get == put)\n', '\t\t\tif (0)\n', 'the library writes over the round that the chip is just about to begin'),
    ('textures_and_viewport.cpp', 'if (size <= k_largest_pitch)', 'if (0)', 'a small texture that is copied whole becomes no line at all'),
    ('textures_and_viewport.cpp', '\t\t\tif (pixels > limit)\n\t\t\t\tright =', '\t\t\tif (0)\n\t\t\t\tright =',
     'a viewport goes on beyond the right edge of the back buffer'),
    ('shaders_and_targets.cpp', 'if (least_log > log_width)', 'if (0)', 'a compressed texture of two pixels is copied as half a block'),
    # with addresses of 64 bits
    ('device.cpp', 'sizeof(device->reports) / sizeof(device->reports[0])', 'sizeof(device->reports) / 4',
     'the blocks of visibility tests are counted as if an address had 32 bits', 'x86-64'),
    ('shaders_and_targets.cpp', 'FROM_SHORT_ADDRESS(const s_shader, handle - 1)', '(const s_shader *)(size_t)(handle - 1)',
     'the handle of a shader is taken for its address', 'x86-64'),
    ('push_buffer.cpp', 'device->recent[index].push = push;', 'device->recent[index].push = (push_dword *)(size_t)(dword)(size_t)push;',
     'a fence keeps the lower half of its place', 'x86-64'),
    ('push_buffer.cpp', 'device->segments[segment].push = push;', 'device->segments[segment].push = (push_dword *)(size_t)(dword)(size_t)push;',
     'a segment keeps the lower half of its beginning', 'x86-64'),
    ('textures_and_viewport.cpp', '*(s_surface **)answer = device->back_buffer;', '*answer = LOWER_HALF(device->back_buffer);',
     'a debugger gets the lower half of an address', 'x86-64'),
    ('push_buffer.cpp', 'free_memory(FROM_SHORT_ADDRESS(void, block), _memory_texture);', 'free_memory((void *)(size_t)block, _memory_texture);',
     'the memory of a texture is given back by its number, not by its address', 'x86-64'),
    # where a `long` has 32 bits although an address has 64, and variables are copied for the test, and built for that
    ('console/registers_on_windows.cpp', 'page_is_touched(record->ExceptionInformation[1]', 'page_is_touched((unsigned long)record->ExceptionInformation[1]',
     'the address of an access that Windows tells of is kept in a `long`', 'x86-64-windows'),
    ('system/console/main.cpp', '\tvariables_to_file();                       // the first message brings them back\n', '',
     'what the console sets before the first message is overwritten by the variables that come back with it', 'x86-64-windows'),
    ('system/console/main.cpp', '\tvariables_from_file();\n\tg_message = message;', '\tg_message = message;\n\tvariables_from_file();',
     'a message is stored before the variables have come back, and lost with that', 'x86-64-windows'),
    ('d3d8/from_executable.cpp', 'g_first_render_states, 109,', 'g_first_render_states, 100,', 'the last nine render states begin with 0'),
    ('d3d8/from_executable.cpp', 'g_render_state_headers, 92, 0x43e6f0', 'g_render_state_headers, 92, 0x43e6f4', 'each render state has the command of the next one'),
    ('d3d8/from_executable.cpp', 'NUMBERS(uint32_t, g_tile_pitches,', 'NUMBERS(uint16_t, g_tile_pitches,', 'half of a table is read: its numbers are taken for short ones'),
]
