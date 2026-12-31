"""Runs of the graphics library, first part. Two follow the way in which the game itself uses it: begin with triangle. The others are about the device, the kinds of
display, errors and the alarm."""
import random
import struct

from compare_values import in_the_executable
from graphics_calls import (A8R8G8B8, CLEAR_ALL, CLEAR_COLORS, D16, D24S8, F16, F24S8, LINEAR_A8R8G8B8, LINEAR_D24S8, P8, PROGRAM_CONSTANTS, QUADS,
                            R5G6B5, SET_BEGIN_END, TRIANGLES, X1R5G5B5, X8R8G8B8, count_visible_pixels, floats, head, identity, make_device,
                            make_texture, program, slots, write_commands)
from graphics_console import DRIVER
from runs import Failed, runs_into  # native/system/tests

RUNS = {}
run = runs_into(RUNS)                                  # its setup: see GraphicsConsole


# ---- the runs that follow the game

@run
def triangle(g):
    """One triangle with a texture, as the game draws: a program for its vertices, streams that are given directly, indices, a pixel shader. The page
    docs/NATIVE_GRAPHICS.md goes through this run."""
    g.call('Direct3D_SetPushBufferSize', 1024 * 1024, 32 * 1024)
    make_device(g)
    g.call('D3DDevice_SetShaderConstantMode', PROGRAM_CONSTANTS)
    g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0xff203040, 1.0, 0)

    # the texture, two by two pixels
    texture = make_texture(g, 2, 2)
    locked = g.place([0, 0])
    g.call('D3DTexture_LockRect', texture, 0, locked, 0, 0)
    g.memory.write(g.memory.read32(locked + 4) | 0x80000000, struct.pack('<4I', 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff))
    g.call('D3DDevice_SetTexture', 0, texture)
    for state, value in (0, 3), (1, 3), (3, 2), (4, 2):     # the edge goes on outside, and linear filters
        g.call('d3d_set_stage_state', 0, state, value)

    # three vertices: position and place in the texture
    vertices = g.physical([-0.5, -0.5, 0.5, 0.0, 1.0, 0.0, 0.5, 0.5, 0.5, 0.0, 0.5, -0.5, 0.5, 1.0, 1.0])
    buffer = g.place([1, vertices & 0xfffffff, 0])
    elements = g.place(slots((0, 0, floats(3)))[:4] + [0, 0, 2, 0] * 8 + [0, 12, floats(2), 0] + [0, 0, 2, 0] * 6)
    g.call('D3DDevice_LoadVertexShaderProgram', g.place(program(4)), 0)
    g.call('D3DDevice_SelectVertexShaderDirect', elements, 0)
    g.call('D3DDevice_SetVertexShaderInputDirect', elements, 1, g.place([buffer, 20, 0]))
    g.call('d3d_set_vertex_constants', 0, g.place(identity()), 16)
    shader = [0] * 60
    shader[34], shader[45], shader[53], shader[54] = 0x08200000, 0xc00, 1, 1      # the color of the texture, in one combiner
    shader[0], shader[26] = 0x18300000, 0xc00
    g.call('D3DDevice_SetPixelShaderProgram', g.place(shader))
    g.call('D3DDevice_SetIndices', 0, 0)
    g.call('D3DDevice_DrawIndexedVertices', TRIANGLES, 3, g.place(struct.pack('<3H', 0, 1, 2)))
    g.call('D3DDevice_Swap', 0)

    told = g.commands()
    g.expect('no triangle was begun', (SET_BEGIN_END, TRIANGLES) in told)
    g.expect('the indices are missing', (0x1800, 0x10000) in told and (0x1808, 2) in told)
    g.expect('no picture was shown', g.chip.flips == 1)


@run(pace=700)
def frames(g):
    """Four pictures in the order of the game's own steps, with a chip that is slow: targets, gamma, filters, the count of visible pixels, quads whose
    vertices come one by one, a palette, stipples, commands that the game writes itself, and swaps that wait."""
    g.call('Direct3D_SetPushBufferSize', 1024 * 1024, 32 * 1024)
    make_device(g)
    back, depth = g.place([0]), g.place([0])
    g.call('D3DDevice_GetBackBuffer', 0, 0, back)
    g.call('D3DDevice_GetDepthStencilSurface', depth)
    back, depth = g.memory.read32(back), g.memory.read32(depth)
    palette = g.call('D3DDevice_CreatePalette2', 0)
    colors = g.call('D3DPalette_Lock2', palette, 0)
    g.memory.write(colors, bytes(i // 4 for i in range(1024)))
    for stage in range(4):
        g.call('D3DDevice_SetPalette', stage, palette)
    g.call('D3DDevice_SetShaderConstantMode', PROGRAM_CONSTANTS)
    g.call('D3DDevice_LoadVertexShaderProgram', g.place(program(20)), 0)
    g.call('D3DDevice_SelectVertexShaderDirect', g.place(slots((0, 0, floats(4)), *[(0, 0, 2)] * 8, (0, 16, floats(2)))), 0)
    for state, value in ((143, 2), (64, 1), (57, 0x203), (149, 0), (80, 0), (60, 0), (58, 0x204), (61, 0), (59, 0), (62, 1), (63, 0), (74, 0x8006), (92, 1),
                         (102, 0), (103, 1)):
        g.call('D3DDevice_SetRenderStateNotInline', state, value)
    g.call('D3DDevice_SetGammaRamp', 1, g.place(bytes(min(255, i % 256 * 2) for i in range(768))))
    target = make_texture(g, 256, 256, A8R8G8B8, usage=1)
    surface = g.call('D3DTexture_GetSurfaceLevel2', target, 0)
    skin = make_texture(g, 128, 128, P8)
    for picture in range(4):
        g.call('D3DDevice_SetDepthClipPlanes', 0.01, 1024.0, 1)
        g.call('D3DDevice_SetRenderTarget', surface, 0)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_COLORS, 0xff000000 | picture, 0.0, 0)
        g.call('D3DDevice_SetRenderTarget', back, depth)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0, 1.0, 0)
        g.call('D3DDevice_SetTexture', 0, skin)
        g.call('D3DDevice_SetTexture', 1, target)
        g.call('D3DDevice_SetVertexShaderConstants_3f7330', 96, g.place([float(i + picture) for i in range(48)]), 48)
        count_visible_pixels(g)
        g.call('D3DDevice_SetStipple', g.place([0x55555555, 0xaaaaaaaa] * 16))
        g.call('D3DDevice_Begin', QUADS)
        for x, y in ((0, 0), (640, 0), (640, 480), (0, 480)):
            g.call('D3DDevice_SetVertexData2s', 9, x, y)
            g.call('D3DDevice_SetVertexDataColor', 3, 0x80ff4020)
            g.call('D3DDevice_SetVertexData4f', 0, float(x), float(y), 1.0, 1.0)
        g.call('D3DDevice_End')
        g.call('D3DDevice_EndVisibilityTest', picture)
        g.call('D3DDevice_SetBackBufferScale', 1.0, 1.0)
        g.call('D3DDevice_Swap', 0)
        g.call('D3DDevice_SetFlickerFilter', 1 + picture // 2)
        g.call('D3DDevice_SetSoftDisplayFilter', picture & 1)
        pixels = g.place([0])
        for _ in range(100):
            if g.call('D3DDevice_GetVisibilityTestResult', picture, pixels, 0) == 0:
                break
            g.call('D3DDevice_KickPushBuffer')
            g.chip_works()
        else:
            raise Failed('the result of a visibility test never came')
    g.call('D3DDevice_PersistDisplay')
    g.expect('the pictures were not shown', g.chip.flips >= 3)


# ---- the device

@run
def devices(g):
    """The device made with many parameters, changed by D3DDevice_Reset, and given back: sizes, formats, samples, one or two back buffers, no depth buffer,
    copies at each swap. Each time a clear and two swaps."""
    r = random.Random('devices')
    make_device(g)
    for turn in range(24):
        samples = r.choice((0, 0, 0x11, 0x1021, 0x1022, 0x2022, 0x1122, 0x1222, 0x2121)) | r.choice((0, 0, 0, 0x10000, 0x20000, 0x30000, 0x40000))
        parameters = [640, 480, r.choice((A8R8G8B8, X8R8G8B8, R5G6B5, X1R5G5B5)), r.choice((0, 1, 2)), samples, r.choice((1, 2, 3)), 0, 0, turn % 5 != 4,
                      r.choice((D24S8, F24S8, D16, F16)), 1, r.choice((0, 60)), r.choice((0, 1, 2, 4, 0x80000000, 0x80000001)), 0, 0, 0, 0]
        if turn % 4 == 3:
            g.expect('the device is still held', g.call('D3DDevice_Release') == 0)
            g.call('Direct3D_CreateDevice', 0, 1, 0, r.choice((0x40, 0x50)), g.place(parameters), g.place([0]))
        else:
            g.expect('the device was not changed', g.call('D3DDevice_Reset', g.place(parameters)) == 0)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL if parameters[8] else 0xf0, r.getrandbits(32), r.random(), r.randrange(256))
        g.call('D3DDevice_Swap', 0)
        g.call('D3DDevice_Swap', 0)


@run
def own_buffers(g):
    """A device that takes the back buffers, the front buffer and the depth buffer of the game and makes none itself; and one that begins while the picture
    of the title before is still on the screen."""
    make_device(g)
    colors = [g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 640, 480, LINEAR_A8R8G8B8, usage=1), 0) for _ in range(3)]
    depth = g.call('D3DTexture_GetSurfaceLevel2', make_texture(g, 640, 480, LINEAR_D24S8, usage=2), 0)
    for count, own_depth in ((1, 0), (2, depth), (1, depth)):
        parameters = [640, 480, A8R8G8B8, count, 0, 1, 0, 0, int(own_depth != 0), D24S8, 1, 0, 1, *colors[:count + 1], *[0] * (2 - count), own_depth]
        g.expect('the device was not changed', g.call('D3DDevice_Reset', g.place(parameters)) == 0)
        g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL if own_depth else 0xf0, 0xff112233, 1.0, 0)
        for _ in range(3):
            g.call('D3DDevice_Swap', 0)
    g.call('D3DDevice_PersistDisplay')
    g.call('D3DDevice_PersistDisplay')                       # the picture that was kept before is given back
    g.call('D3DDevice_Release')
    make_device(g)
    g.call('D3DDevice_Swap', 0)


def display(name, settings, modes):
    """Makes a run with a console that has these settings: each of the modes is asked for, and the first swap switches to it."""
    def run_display(g):
        good = 0
        make_device(g)
        for width, height, flags, refresh in modes:
            parameters = [width, height, A8R8G8B8, 1, 0, 1, 0, 0, 1, D24S8, flags, refresh, 1, 0, 0, 0, 0]
            if g.call('D3DDevice_Reset', g.place(parameters)) == 0:
                good += 1
                g.call('D3DDevice_Swap', 0)
                g.call('D3DDevice_Swap', 0)
            else:
                g.call('D3DDevice_Reset', g.place([640, 480, *parameters[2:10], 0, 0, *parameters[12:]]))
        g.expect('no mode was found', good > 0)
        g.call('d3d_shut_down', g.kernel.shutdown[-1])
    run_display.__name__, run_display.__doc__ = name, 'All kinds of video modes on a console with ' + display.words[name] + '.'
    run(run_display, settings=settings)


display.words = {'display_america': 'an ordinary cable in America', 'display_europe': 'a SCART cable in Europe, which can do 60 hertz',
                 'display_high_definition': 'a cable for high definition', 'display_vga': 'a VGA cable'}
MODES = [(width, height, kind, refresh) for (width, height), kinds in {
    (640, 480): (0, 0x20, 0x50, 0x120), (720, 480): (0x10,), (640, 576): (0x120,), (720, 576): (0,), (640, 240): (0x80,), (640, 288): (0x80,),
    (1280, 720): (0x50,), (1920, 1080): (0x30,), (1920, 540): (0x90,), (800, 600): (0,)}.items() for kind in kinds for refresh in (0, 50, 60)]
display('display_america', 0x400101, MODES)
display('display_europe', 0xc10303, MODES + [(640, 480, 0x200, 60), (640, 480, 0x200, 50)])
display('display_high_definition', 0x4f0104, MODES)
display('display_vga', 0x400105, MODES)


# ---- errors, and the alarm

UNITS = {'overlay': 0x8100, 'queue': 0x2100}            # registers of units of the chip for their interrupts
SEMAPHORE, TIME_IS_UP = 0x100000, 0x1000000             # bits in the one of the queue


@run(errors=True)
def errors(g):
    """The chip gets commands that it cannot carry out: figures of a kind that there is not, a method that there is not, one for an object that nobody has bound,
    a dword that is no command, and a software command that the driver does not know. It reports each to the driver, which prints what it was, and goes on
    behind it. Then units report something that only has to be acknowledged."""
    make_device(g)
    write_commands(g, head(SET_BEGIN_END, 1), 11, head(0x1ffc, 1), 5, head(6 << 13 | 0x100, 1), 0, 0xfffffffe, head(0x100, 1), 31, head(SET_BEGIN_END, 1), 0)
    g.call('d3d_kick_and_wait', g.DEVICE)
    g.chip.raise_(UNITS['overlay'], 1)
    g.chip.raise_(UNITS['queue'], SEMAPHORE | TIME_IS_UP)
    g.call('D3DDevice_Clear', 0, 0, CLEAR_ALL, 0, 1.0, 0)
    g.call('D3DDevice_Swap', 0)
    g.call('D3DDevice_Swap', 0)
    g.expect('the chip did not go on', g.chip.flips == 2)
    message = in_the_executable('g_text_chip_error').split(b'\n')[0].decode()
    printed = [entry for entry in g.log if entry[:2] == ('kernel', 'DbgPrint') and entry[2][0].startswith(message)]
    g.expect(f'{len(printed)} errors were printed', len(printed) == 3)
    g.call('s_miniport::save_graphics_channel', g.DEVICE + DRIVER, 0)       # the library calls it only for a second channel, which it never opens


@run(settings=0x400100)
def alarm(g):
    """The game wants to be called after 40 milliseconds, twice, while the driver counts the retraces with an alarm of its own, because no cable is there."""
    called = []
    make_device(g)
    for turn in range(2):
        g.set_member('alarm_callback', [g.function(5, lambda context: called.append(context)), 77 + turn])
        g.call('s_miniport::set_alarm', g.DEVICE + DRIVER, 40_000_000, 0, 0)
        for _ in range(4):
            g.retrace()
        g.expect('the alarm did not come once', called == [77, 78][:turn + 1])
