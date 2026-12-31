# What the graphics chip is told

[src/d3d8](../src/d3d8/README.md) stands between the game and the graphics chip. No other machine has this chip, so every port writes this layer anew,
and has to know exactly what each call means. This page says it: it follows one triangle from the calls to the words that the chip reads, and then
lists all calls that the game uses. All of it comes from runs. The library, built by clang or gcc, runs beside the original with a made-up chip that
draws nothing and writes down every word that it is told. The two lists are equal, but for the last digits of some calculated floats.

- [How the chip is told](#how-the-chip-is-told): the push buffer, fences, software commands
- [One triangle](#one-triangle): from the device to the screen
- [The calls](#the-calls): what each one tells the chip
- [The states](#the-states): which method each state goes to
- [What a port gives](#what-a-port-gives), if it keeps the library and makes the chip in software
- [What the comparison shows](#what-the-comparison-shows): rounding, the link, and what has not run

[NATIVE.md](NATIVE.md) says what to type to build the library. This prints a run in words, as the examples on this page. It needs `default.xbe` from your own
copy of the game, whose path is in the variable `RETAIL_XBE`:

```
python native/run_tests.py --show triangle       # any run of native/d3d8/tests
```

| Folder or file | What it is |
| --- | --- |
| [chip/](../native/d3d8/chip) | The made-up chip in C: registers, the push buffer, fences, retraces, errors. [graphics_chip.h](../native/d3d8/chip/graphics_chip.h) says how it is used |
| [tests/chip_words.py](../native/d3d8/tests/chip_words.py) | Each method of the chip with what its values mean |
| [tests/graphics_console.py](../native/d3d8/tests/graphics_console.py) | What the library asks of the console: each function that it calls, with what that has to do. What other libraries ask as well is in [system_kernel.py](../native/system/tests/system_kernel.py) |
| [tests/test_d3d8.py](../native/d3d8/tests/test_d3d8.py) | The list of the runs. Most are in `device_runs.py`, `texture_runs.py` and `drawing_runs.py` beside it; [tests/game.py](../native/d3d8/tests/game.py) says how they are compared |
| [console/](../native/d3d8/console) | The functions that the tests can call, and those that the library calls besides the kernel |

## How the chip is told

The processor writes commands into the **push buffer**, a ring in memory, and the chip reads them there on its own. A command is one dword with a
**method**, which says what to do, and a count; then come as many values:

| Bits | Of the first dword |
| --- | --- |
| 0 to 12 | the method, a multiple of 4. Each value goes to the next method: the second to `method + 4` |
| 13 to 15 | the subchannel: 0 for everything that draws, 1, 2, 3 and 5 for copies and marks |
| 18 to 28 | how many values follow |
| 30 | all values go to the same method |

A dword whose lowest two bits are 1 is a jump: without that 1 it is the physical address where the chip reads on. The names of the methods here are
the public ones of nouveau and xemu, without `NV097_` in front. The head of [d3d8_lib.h](../include/d3d8_lib.h) explains the words of drawing in three
dimensions, such as viewport, stencil and level.

**The chip only reads what it was told of.** `D3DDevice_KickPushBuffer`, a swap, waiting for the chip, and each new segment of the push buffer (32 KB in
this game) write the end of the commands into a register. A draw does not.

**A fence** says how far the chip is. It is a command with a number that the chip writes to memory when all before it is drawn:
`BACK_END_WRITE_SEMAPHORE_RELEASE`. The numbers are odd and grow by 2. Each texture and buffer keeps the number of the fence after its last use, and so
the library knows whether the game may write to it. In front of it goes a mark that the driver can read from a register, and behind it two empty commands,
over which the library writes when a thread wants to sleep until then.

**A software command** is `NO_OPERATION` with a value that is not 0. The chip stops and interrupts the processor, and the driver does what the lowest five
bits say. In this way the order of drawing also holds for what the chip cannot do itself:

| Number | What the driver does |
| --- | --- |
| 1 | shows a picture: the address, how many retraces after the last one, and whether a late one is shown at once. The retrace is the moment when the display goes back to the top |
| 5 | wakes the thread that waits for a fence |
| 6, 7 | calls a function of the game; the address and its argument come before it, in `SET_ZSTENCIL_CLEAR_VALUE` and `SET_COLOR_CLEAR_VALUE` |
| 8 | switches the noise that hides the coarse colors of DXT1 |
| 9 | writes a register, address and value as in 7 |
| 12, 13, 14 | changes recorded commands before the chip reads them again |

**An error** interrupts the processor in the same way. If the chip cannot carry out a value, such as a kind of figure that there is not, or if the dword
where a command should begin is none, the driver prints what it was for the debugger, stops there, and if somebody lets it go on has the chip pass over
it. A method that the chip does not know, and one for a subchannel without an object, are passed over without a word. The run `errors` shows each.

**The chip's clock** has an alarm. The driver counts the retraces with it when there is no cable. It has a second one for the game, which nothing in
this library sets; `alarm` shows that both can run side by side.

## One triangle

These are the calls of the run `triangle`, with the size of the picture, the formats and the order of the game. Lines with a method are what a call
writes into the push buffer. Addresses are physical, and floats are printed as numbers.

### The device

```
Direct3D_SetPushBufferSize(0x100000, 0x8000)
Direct3D_CreateDevice(0, 1, 0, 64, parameters, result)      640 x 480, a8r8g8b8, depth with 24 bits, no waiting for the retrace
```

The library takes memory for the push buffer, for the back buffer and the front buffer, and for depth and stencil. It starts the chip through its
registers, and then sends the first values of all states, 226 commands. The first ones make the objects known and say in which memory they work:

```
    0000 SET_OBJECT: from now on this subchannel is for the object 13
    0190 SET_CONTEXT_DMA_STATE, where: the state, colors, depth, vertices (two objects), fences: object 4, object 9, object 10, object 3, object 3, object 8
    01a8 SET_CONTEXT_DMA_REPORT, where the results of visibility tests go: object 12
```

The target follows: `SET_SURFACE_PITCH`, `SET_SURFACE_COLOR_OFFSET`, `SET_SURFACE_ZETA_OFFSET`, `SET_SURFACE_FORMAT`. The last command clears depth and
stencil. A port needs [the first states](#the-first-states) as well, because the game sets only what it wants otherwise.

### The clear

```
D3DDevice_Clear(0, 0, 0xf3, 0xff203040, 1.0, 0)
    1d98 SET_CLEAR_RECT_HORIZONTAL, columns of the rectangle for clearing, the first and the last: 0 639
    1d9c SET_CLEAR_RECT_VERTICAL, rows of it: 0 479
    1d8c SET_ZSTENCIL_CLEAR_VALUE, depth and stencil for clearing; or a value for a software command: ffffff00
    1d90 SET_COLOR_CLEAR_VALUE, the color for clearing; or a value for a software command: ff203040
    1d94 CLEAR_SURFACE, clear the rectangle: depth, stencil, red, green, blue, alpha
```

The last method starts the work. Of the value for both, the depth has the upper 24 bits and the stencil the lowest eight.

### The texture

```
D3DDevice_CreateTexture2(2, 2, 1, 1, 0, 6, 3)
D3DTexture_LockRect(texture, 0, locked, 0, 0)
D3DDevice_SetTexture(0, texture)
    1b00 SET_TEXTURE_OFFSET, texture 0: where it lies: 00001080
    1b04 SET_TEXTURE_FORMAT, texture 0: flat, format 06, 2 x 2 x 1, 1 levels
    1b0c SET_TEXTURE_CONTROL0, texture 0: no texture
d3d_set_stage_state(0, 3, 2)                                 and three more: linear filters, and the last pixel goes on outside
```

To make a texture and to open it for writing tells the chip nothing. The pixels of this format lie swizzled: the bits of row and column take turns in the
place of a pixel, so that neighbors lie close together. The address and the format go to the chip at once. The filters and what is outside only mark
the stage as changed, and so the last line here is an old value: the draw sends the new one.

### The vertices and their program

```
D3DDevice_LoadVertexShaderProgram(code, 0)
    1e9c SET_TRANSFORM_PROGRAM_LOAD, the next instructions go to this place: 0
    0b00 SET_TRANSFORM_PROGRAM, instructions of the program, four dwords each: ...
D3DDevice_SelectVertexShaderDirect(elements, 0)
    0394 SET_CLIP_MIN, the smallest depth: 0
    0398 SET_CLIP_MAX, the largest depth: 1.677722e+07
    1e94 SET_TRANSFORM_EXECUTION_MODE, vertices go through: the program
    1e98 SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, the program may write constants: no
    1ea0 SET_TRANSFORM_PROGRAM_START, the program begins at this instruction: 0
D3DDevice_SetVertexShaderInputDirect(elements, 1, streams)
    1720 SET_VERTEX_DATA_ARRAY_OFFSET, input 0: where it lies for vertex 0: 00102000
    1744 SET_VERTEX_DATA_ARRAY_OFFSET, input 9: where it lies for vertex 0: 0010200c
    1760 SET_VERTEX_DATA_ARRAY_FORMAT, input 0: 3 floats, 20 bytes to the next vertex
    1784 SET_VERTEX_DATA_ARRAY_FORMAT, input 9: 2 floats, 20 bytes to the next vertex
d3d_set_vertex_constants(0, matrix, 16)
    1ea4 SET_TRANSFORM_CONSTANT_LOAD, the next constants go to this place: 0
    0b80 SET_TRANSFORM_CONSTANT, constants of the program, four floats each: 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1
```

The chip has 136 places for instructions and 192 for constants. A vertex has 16 inputs, here only the position (0) and the place in the texture (9). All
16 addresses and formats are sent each time; the lines for the other 14 are left out above. The largest depth is 2 to the power of 24, less 1: it counts in
steps of the depth buffer, not from 0 to 1.

### The pixels and the draw

```
D3DDevice_SetPixelShaderProgram(definition)
    0ac0 SET_COMBINER_COLOR_ICW, what the combiners take for the color: 08200000, 00000000, ...
    1e40 SET_COMBINER_COLOR_OCW, where the combiners put the color: 00000c00, 00000000, ...
    1e60 SET_COMBINER_CONTROL, how many combiners work: 1
D3DDevice_DrawIndexedVertices(5, 3, indices)
    1e70 SET_SHADER_STAGE_PROGRAM, how each texture is read: 0: flat; 1: none; 2: none; 3: none
    1b08 SET_TEXTURE_ADDRESS, texture 0: outside of the picture: across: the last pixel goes on, down: the last pixel goes on, ...
    1b0c SET_TEXTURE_CONTROL0, texture 0: which levels, and the anisotropy: ...
    1b14 SET_TEXTURE_FILTER, texture 0: smaller: linear; larger: linear
    17fc SET_BEGIN_END, draw: triangles
    1800 ARRAY_ELEMENT16, indices, two in a dword: 0 1
    1808 ARRAY_ELEMENT32, an index: 2
    17fc SET_BEGIN_END, draw: the end
```

A pixel shader is a table for the combiners, the part of the chip that calculates colors, and nearly all of it goes to the chip as it is. The draw first
sends everything that is marked as changed: here 17 commands, because this is the first draw. The indices are copied into the push buffer, the vertices
are not: the chip reads them from their own memory.

### The swap

```
D3DDevice_Swap(0)
    0310 SET_MONOCHROME_COLOR0, a mark that the driver can read in a register: all before this fence is drawn: ...
    1d70 BACK_END_WRITE_SEMAPHORE_RELEASE, a fence: write this number to memory when all before it is drawn: 7
    0110 WAIT_FOR_IDLE, go on only when all is drawn: 0
    0100 NO_OPERATION, for the driver: 02080101: show the picture at 00104000, 0 retraces after the last one, or at once if that was before
    012c FLIP_INCREMENT_WRITE, the next picture is drawn from now on: 0
    0100 NO_OPERATION, for the driver: nothing
    0130 FLIP_STALL, go on only when a picture has left the display: 0
    0210 SET_SURFACE_COLOR_OFFSET, where the colors are drawn: 00230000
```

First comes a fence, and the library waits for that of the swap before the last one: so the game is never more than two pictures ahead. Then the two buffers
change places. The chip stops at the software command until the driver has noted the picture. At `FLIP_STALL` it waits until the other picture has left the
screen, so it never draws into what the display shows. The first swap of all also switches the display to the new mode, through the kernel.

## The calls

The calls that the game makes, and what the chip is told. "Changed" in the second column means that nothing is written at once: the next draw sends it, or
`LazySetState`. In all of them the push buffer may need a new segment, and then a fence comes first.

### Device, picture, display

| Call | What the chip is told | Good to know |
| --- | --- | --- |
| `Direct3D_SetPushBufferSize` | nothing | sizes for the next device: 1 MB in segments of 32 KB |
| `Direct3D_CreateDevice` | registers, the objects, and all first states | there is only one device |
| `D3DDevice_Reset` | waits until the chip is idle; `SET_FLIP_READ` with 0, 1 and the number of buffers; then as `D3DDevice_SetRenderTarget`, and depth and stencil are cleared | new buffers, another video mode |
| `D3DDevice_Release` | with the last reference: the chip is stopped through its registers | |
| `D3DDevice_PersistDisplay` | copies the front buffer: `SET_OFFSET_SOURCE`, `SET_COLOR_FORMAT`, `SET_PITCH`, `CONTROL_POINT_IN`; then a fence | the picture stays on the screen over a restart |
| `D3DDevice_Swap` | see [above](#the-swap). If each swap copies: the picture is drawn, with states of the library's own, which are put back after it | returns the number of swaps |
| `D3DDevice_SetBackBufferScale` | the target: `SET_SURFACE_FORMAT`, `SET_ANTI_ALIASING_CONTROL`, clip rectangles, viewport; `SET_LINE_WIDTH` if the scale is another | draws into a part of the back buffer, which the swap makes larger |
| `D3DDevice_SetFlickerFilter`, `D3DDevice_SetSoftDisplayFilter` | nothing; the kernel sets the video encoder | only if the value is another |
| `D3DDevice_SetGammaRamp` | registers of the display: 256 values each for red, green and blue | only if the table is another; at once, not at a retrace |
| `D3DDevice_SetVerticalBlankCallback` | nothing | the function is called in the interrupt of each retrace |
| `D3DDevice_GetBackBuffer`, `D3DDevice_GetBackBuffer2`, `D3DDevice_GetDepthStencilSurface` | nothing | each gives a new reference, which the game has to give back |

### Targets and clears

| Call | What the chip is told | Good to know |
| --- | --- | --- |
| `D3DDevice_SetRenderTarget` | `SET_SURFACE_PITCH`, `SET_SURFACE_COLOR_OFFSET`, `SET_SURFACE_ZETA_OFFSET`, twice, with `WAIT_FOR_IDLE` between them; `SET_CONTROL0`, `SET_DEPTH_TEST_ENABLE`, `SET_STENCIL_TEST_ENABLE`, `SET_SURFACE_FORMAT`, `SET_ANTI_ALIASING_CONTROL`, clip rectangles, viewport | without a depth buffer both tests are off, whatever the states say. The viewport becomes the whole target |
| `D3DDevice_SetRenderTargetFast` | only the two addresses, each twice, and the two switches | for a target of the same size, format and pitch |
| `D3DDevice_GetViewport` | nothing | |
| `D3DDevice_SetViewport` | `SET_SURFACE_CLIP_HORIZONTAL`, `SET_SURFACE_CLIP_VERTICAL`, one clip rectangle, `SET_VIEWPORT_OFFSET`, `SET_CLIP_MIN`, `SET_CLIP_MAX`; changed: matrices and points | with a program also `SET_VIEWPORT_SCALE`, unless the game has all constants for itself, as this one: then both methods are left out |
| `D3DDevice_SetScissors` | without rectangles the viewport as the drawing area; else `SET_WINDOW_CLIP_TYPE` and for each rectangle `SET_WINDOW_CLIP_HORIZONTAL`, `SET_WINDOW_CLIP_VERTICAL` | the first and the last column and row, both drawn |
| `D3DDevice_SetDepthClipPlanes` | `SET_CLIP_MIN`, `SET_CLIP_MAX` | with 1 for `flags` the values are kept, with 0 the library calculates them again. The executable does not show this number, only what it does: the sources of halo2-decompiled call with 2, so a port that uses both has to change it |
| `D3DDevice_Clear` | for each rectangle the five methods [above](#the-clear) | the viewport limits the rectangles. For a target with 16 bits the color is brought into its format. A swizzled target is declared to be linear for the clear (`SET_SURFACE_FORMAT`, before and after) |

### Textures and other resources

| Call | What the chip is told | Good to know |
| --- | --- | --- |
| `D3DDevice_CreateTexture2`, `D3DDevice_CreatePalette2`, `D3DTexture_GetSurfaceLevel2`, `D3DResource_Register` | nothing | memory, and a header of 20 or 24 bytes |
| `D3DTexture_LockRect`, `D3DCubeTexture_LockRect`, `D3DVolumeTexture_LockBox`, `D3DSurface_LockRect`, `D3DPalette_Lock2` | nothing, or a fence and a kick if the chip still needs the resource; then the call waits | with the flag 0x20 it does not wait |
| `D3DResource_IsBusy`, `D3DResource_BlockUntilNotBusy` | the same: the first only asks, the second waits | a resource that is set counts as used until now |
| `D3DResource_Release` | nothing; the last reference waits until the chip does not use the memory | |
| `D3DDevice_SetTexture` | `SET_TEXTURE_OFFSET`, `SET_TEXTURE_FORMAT`; for a linear one also `SET_TEXTURE_CONTROL1` (pitch) and `SET_TEXTURE_IMAGE_RECT` (size); `SET_TEXTURE_CONTROL0` if there was none before. For null only `SET_TEXTURE_CONTROL0` with 0 | changed, if the kind of texture is another: the programs of the stages and the combiners |
| `D3DDevice_SetPalette` | `SET_TEXTURE_PALETTE`: address, and the size in bits 2 and 3 | |

### Vertices, programs, draws

| Call | What the chip is told | Good to know |
| --- | --- | --- |
| `D3DDevice_LoadVertexShaderProgram` | `SET_TRANSFORM_PROGRAM_LOAD`, then `SET_TRANSFORM_PROGRAM`, 32 dwords at a time | |
| `D3DDevice_SelectVertexShaderDirect` | `SET_TRANSFORM_PROGRAM_START`; if vertices went by the chip's fixed rules before, with matrices and lights and without a program, also the viewport and `SET_TRANSFORM_EXECUTION_MODE` | |
| `D3DDevice_SetVertexShaderInputDirect` | 16 times `SET_VERTEX_DATA_ARRAY_OFFSET`, 16 times `SET_VERTEX_DATA_ARRAY_FORMAT` | without elements: back to the ordinary streams, which the next draw sends |
| `D3DDevice_SetShaderConstantMode` | for 192 constants without the viewport, as the game has it: nothing. For 96: what the fixed rules need, `SET_TRANSFORM_CONSTANT`, `SET_TEXGEN_PLANE_S`, `SET_FOG_PLANE`, `SET_EYE_POSITION` | |
| `D3DDevice_SetVertexShaderConstant...` | `SET_TRANSFORM_CONSTANT_LOAD` with the first place, `SET_TRANSFORM_CONSTANT` with four floats for each, in pieces of 16 dwords | some also keep a copy in `g_shader_constants` |
| `D3DDevice_SetPixelShaderProgram` | the definition: `SET_COMBINER_...`, `SET_SPECULAR_FOG_FACTOR`, `SET_SHADER_CLIP_PLANE_MODE`, `SET_DOT_RGBMAPPING`, `SET_SHADER_OTHER_STAGE_INPUT`, `SET_TEXTURE_SET_BUMP_ENV_MAT` for three stages; changed: `SET_SHADER_STAGE_PROGRAM` | null: the states of the texture stages make the table |
| `D3DDevice_SetIndices` | nothing | the number that is added to each index moves the addresses of the streams at the next draw |
| `D3DDevice_DrawIndexedVertices` | all changes; `SET_BEGIN_END` with the kind, `ARRAY_ELEMENT16` with two indices in a dword, a last single one in `ARRAY_ELEMENT32`, `SET_BEGIN_END` with 0 | many indices become several commands with up to 1,022 each, laid out so that copying goes 32 bytes at a time |
| `D3DDevice_DrawVertices` | all changes; `SET_BEGIN_END`, `DRAW_ARRAYS` for each 256 vertices (their number - 1 in the highest byte), `SET_BEGIN_END` with 0 | |
| `D3DDevice_Begin`, `D3DDevice_End` | all changes and `SET_BEGIN_END` with the kind; `SET_BEGIN_END` with 0 | |
| `D3DDevice_SetVertexData2f`, `D3DDevice_SetVertexData4f`, `D3DDevice_SetVertexData2s`, `D3DDevice_SetVertexData4ub`, `D3DDevice_SetVertexDataColor` | `SET_VERTEX_DATA2F_M`, `SET_VERTEX_DATA4F_M`, `SET_VERTEX_DATA2S`, `SET_VERTEX_DATA4UB`, each at the place of its input | input 0, or -1 with `SET_VERTEX4F`, is the position and completes the vertex. Of a color red and blue change places |
| `D3DDevice_FlushVertexCache` | `BREAK_VERTEX_BUFFER_CACHE` with 0 | after the game has written to vertices |

The kinds are 1 points, 2 lines, 3 a closed line, 4 a line through all, 5 triangles, 6 a strip and 7 a fan of triangles, 8 quads, 9 a strip of quads and
10 a polygon.

### The push buffer, waiting, counting

| Call | What the chip is told | Good to know |
| --- | --- | --- |
| `D3DDevice_BeginPush`, `D3DDevice_EndPush` | all changes; then what the game writes itself | |
| `D3DDevice_MakeSpace`, `MakeRequestedSpace` | a new segment with a fence and a kick; waits if the chip still reads there | |
| `D3DDevice_KickPushBuffer` | the end of the commands, in a register | |
| `D3DDevice_IsBusy` | nothing: reads two registers | |
| `D3DDevice_InsertCallback` | `WAIT_FOR_IDLE`, `SET_ZSTENCIL_CLEAR_VALUE` with the function, `SET_COLOR_CLEAR_VALUE` with its argument, `NO_OPERATION` with 7 | the processor calls it when the chip gets there |
| `D3DDevice_EndVisibilityTest` | `SET_ZPASS_PIXEL_COUNT_ENABLE` with 0, `GET_REPORT` with the address | the game begins the test itself: `CLEAR_REPORT_VALUE` and `SET_ZPASS_PIXEL_COUNT_ENABLE` with 1 |
| `D3DDevice_GetVisibilityTestResult` | nothing, or a fence and a kick if none has come since the test | an error tells that the chip is not there yet |
| `D3DDevice_SetStipple` | `SET_STIPPLE_PATTERN`, 32 dwords | |

The game also **writes into three tables** of the library itself: `g_render_states`, `g_stage_states` and `g_changes`. For such a state the bit in
`g_changes` (`k_changed_` in [d3d8_lib.h](../include/d3d8_lib.h)) is what counts: the next draw sends the group that it stands for.

## The states

A render state has a number. `D3DDevice_SetRenderStateNotInline` takes any; many also have a function with their name, such as
`D3DDevice_SetRenderState_FogColor`. Those below 57 are the table of the pixel shader and go to the chip at once. The names below are those of
[d3d8_lib.h](../include/d3d8_lib.h).

### Render states that are sent at once

Where the right column is empty, the value goes to the chip as it is. For comparing, blending, filling and the stencil the game uses the chip's own
numbers, which are those of OpenGL.

| Number | State | Method | What the value becomes |
| --- | --- | --- | --- |
| 57 | `_rs_depth_function` | `SET_DEPTH_FUNC` | |
| 58 | `_rs_alpha_function` | `SET_ALPHA_FUNC` | |
| 59 | `_rs_blend` | `SET_BLEND_ENABLE` | |
| 60 | `_rs_alpha_test` | `SET_ALPHA_TEST_ENABLE` | |
| 61 | `_rs_alpha_reference` | `SET_ALPHA_REF` | |
| 62, 63 | `_rs_source_blend`, `_rs_target_blend` | `SET_BLEND_FUNC_SFACTOR`, `SET_BLEND_FUNC_DFACTOR` | |
| 64 | `_rs_depth_write` | `SET_DEPTH_MASK` | |
| 65 | `_rs_dither` | `SET_DITHER_ENABLE` | |
| 66 | `_rs_shade_mode` | `SET_SHADE_MODE` | |
| 67 | `_rs_color_write` | `SET_COLOR_MASK` | a byte each for alpha, red, green, blue |
| 68, 69 | `_rs_stencil_depth_fail`, `_rs_stencil_pass` | `SET_STENCIL_OP_ZFAIL`, `SET_STENCIL_OP_ZPASS` | |
| 70 to 73 | `_rs_stencil_function`, `_rs_stencil_reference`, `_rs_stencil_mask`, `_rs_stencil_write_mask` | `SET_STENCIL_FUNC`, `SET_STENCIL_FUNC_REF`, `SET_STENCIL_FUNC_MASK`, `SET_STENCIL_MASK` | |
| 74 | `_rs_blend_operation` | `SET_BLEND_EQUATION` | |
| 75 | `_rs_blend_color` | `SET_BLEND_COLOR` | |
| 76 | `_rs_swath_width` | `SET_SWATH_WIDTH` | |
| 77, 78 | `_rs_offset_slope`, `_rs_offset_units` | `SET_POLYGON_OFFSET_SCALE_FACTOR`, `SET_POLYGON_OFFSET_BIAS` | floats |
| 79 to 81 | `_rs_offset_points`, `_rs_offset_lines`, `_rs_offset_areas` | `SET_POLY_OFFSET_POINT_ENABLE`, `SET_POLY_OFFSET_LINE_ENABLE`, `SET_POLY_OFFSET_FILL_ENABLE` | |
| 82 | `_rs_depth_clip` | `SET_ZMIN_MAX_CONTROL` | |
| 83 | `_rs_stipple` | 147c, which has no public name in the sources | |
| 137 | `_rs_vertex_blend` | `SET_SKIN_MODE` | the matrices are changed |
| 138 | `_rs_fog_color` | `SET_FOG_COLOR` | red and blue change places |
| 139, 140 | `_rs_fill_mode`, `_rs_back_fill_mode` | `SET_FRONT_POLYGON_MODE`, `SET_BACK_POLYGON_MODE` | without two-sided lighting backs are as fronts |
| 141 | `_rs_two_sided` | `SET_LIGHT_TWO_SIDE_ENABLE`, and as 139 | lights are changed |
| 142 | `_rs_normalize` | `SET_NORMALIZATION_ENABLE` | the matrices are changed |
| 143 | `_rs_depth_test` | `SET_DEPTH_TEST_ENABLE`, `SET_ZMIN_MAX_CONTROL`; from or to 2, by w: also `SET_CONTROL0` and the viewport | 0 without a depth buffer |
| 144 | `_rs_stencil` | `SET_OCCLUDE_ZSTENCIL_EN`, `SET_STENCIL_TEST_ENABLE` | 0 without a depth buffer |
| 145 | `_rs_stencil_fail` | `SET_OCCLUDE_ZSTENCIL_EN`, `SET_STENCIL_OP_FAIL` | |
| 146 | `_rs_front_face` | `SET_FRONT_FACE`, and as 147 | |
| 147 | `_rs_cull_mode` | `SET_CULL_FACE_ENABLE`, `SET_CULL_FACE` | the direction of the corners becomes front (0x404) or back (0x405), by `_rs_front_face` |
| 148 | `_rs_texture_factor` | 16 times: `SET_COMBINER_FACTOR0`, `SET_COMBINER_FACTOR1` | nothing while a pixel shader is set |
| 149 | `_rs_z_bias` | those of 77 to 81 | as floats: the bias gets the value with the other sign, the slope a quarter of that. The switches 79 to 81 are on, or off if the value is 0. So the last call counts: a bias, also one of 0, ends an offset that the game has set with 77 to 81 (the run `shadows`) |
| 150 | `_rs_logic_operation` | `SET_LOGIC_OP_ENABLE`, `SET_LOGIC_OP` | |
| 151 | `_rs_edge_antialias` | `SET_LINE_SMOOTH_ENABLE`, `SET_POLY_SMOOTH_ENABLE` | |
| 152, 153, 158 | `_rs_antialias`, `_rs_multisample_mask`, `_rs_sample_alpha` | `SET_ANTI_ALIASING_CONTROL`; 152 also the viewport | all three in one value |
| 154, 155 | `_rs_multisample_mode`, `_rs_target_multisample_mode` | as `D3DDevice_SetBackBufferScale` | the first for the back buffer, the second for all other targets |
| 156 | `_rs_shadow_function` | `SET_SHADOW_DEPTH_FUNC` | the value - 0x200 |
| 157 | `_rs_line_width` | `SET_LINE_WIDTH` | a float becomes eighths of a pixel, 511 at most |
| 159 | `_rs_noise` | `WAIT_FOR_IDLE`, `NO_OPERATION` with 8 | only for targets with 32 bits, and only if it changes |
| 160 | `_rs_yuv` | `SET_CONTROL0` | a bit in it |
| 161, 162 | `_rs_occlusion_cull`, `_rs_stencil_cull` | `SET_OCCLUDE_ZSTENCIL_EN` | |
| 163, 164, 165 | `_rs_depth_always_read`, `_rs_depth_read`, `_rs_keep_uncompressed` | `WAIT_FOR_IDLE`, and two registers by software commands | debugging bits of the chip |

Two states only wait in the table: 126, the filter of a swap that copies, and 127, how long a picture stays. The next swap reads them. The others between 124
and 135 have no use here.

### Render states that the next draw sends

| Number | State | What is sent |
| --- | --- | --- |
| 92 to 97 | `_rs_fog`, its mode, start, end, density, and whether it goes by distance | `SET_FOG_ENABLE`, `SET_FOG_GEN_MODE`, `SET_FOG_MODE`, `SET_FOG_PARAMS`: a bias and a scale, calculated from start and end or from the density; `SET_COMBINER_SPECULAR_FOG_CW0` |
| 98 to 101 | `_rs_wrap_0` and the three after it | `SET_TEXTURE_ADDRESS` of the stages that use these coordinates |
| 102 to 115 | `_rs_lighting`, `_rs_specular` and what lights and materials need | `SET_LIGHTING_ENABLE`, `SET_SPECULAR_ENABLE`, `SET_LIGHT_CONTROL`; if light is on also `SET_COLOR_MATERIAL`, `SET_SCENE_AMBIENT_COLOR`, `SET_MATERIAL_EMISSION`, `SET_MATERIAL_ALPHA`, `SET_SPECULAR_PARAMS`, the lights |
| 116 to 123 | `_rs_point_size` and what belongs to points | `SET_POINT_PARAMS_ENABLE`, `SET_POINT_SMOOTH_ENABLE`, `SET_POINT_SIZE` in eighths of a pixel; if the size depends on the distance `SET_POINT_PARAMS` |
| 136 | `_rs_texture_programs` | `SET_SHADER_STAGE_PROGRAM`, five bits for each stage |

The matrices (`d3d_set_matrix`) go with the next draw, too, but only for the fixed rules: `SET_MODEL_VIEW_MATRIX`, for light `SET_INVERSE_MODEL_VIEW_MATRIX`
with 12 of the 16 numbers, and `SET_COMPOSITE_MATRIX`, from the object to the target.

### States of the texture stages

There are four stages, and `d3d_set_stage_state` sets a state of one. Only 22 to 30 are sent at once.

| Number | State | What is sent |
| --- | --- | --- |
| 0 to 2 | `_ts_address_u`, `_ts_address_v`, `_ts_address_w` | `SET_TEXTURE_ADDRESS`: across in bits 0 to 3, down in 8 to 11, deep in 16 to 19 |
| 3 to 5 | `_ts_magnify`, `_ts_minify`, `_ts_mip_filter` | `SET_TEXTURE_FILTER`: smaller and between levels in bits 16 to 21, larger in 24 to 27 |
| 6 | `_ts_detail_bias` | a float, in bits 0 to 12 of `SET_TEXTURE_FILTER`, in steps of 1/256. In a scaled target the library adds something |
| 7, 8 | `_ts_first_level`, `_ts_anisotropy` | in `SET_TEXTURE_CONTROL0`: bits 26 to 29; for an anisotropic filter the value - 1 in bits 4 and 5 |
| 9, 11 | `_ts_color_key_mode`, `_ts_alpha_kill` | the lowest bits of `SET_TEXTURE_CONTROL0` |
| 10 | `_ts_color_signs` | the highest four bits of `SET_TEXTURE_FILTER` |
| 12 to 20 | the operations for color and alpha, their arguments, where the result goes | `SET_COMBINER_CONTROL`, and eight values each for `SET_COMBINER_COLOR_ICW`, `SET_COMBINER_COLOR_OCW`, `SET_COMBINER_ALPHA_ICW`, `SET_COMBINER_ALPHA_OCW`. Not while a pixel shader is set. [combiners.cpp](../src/d3d8/combiners.cpp) has the translation |
| 21, 28 | `_ts_transform`, `_ts_coordinates` | `SET_TEXTURE_MATRIX_ENABLE`, `SET_TEXTURE_MATRIX`; 28 at once `SET_TEXGEN_S` for coordinates that the chip makes |
| 22 to 27 | the matrix for bump maps, scale, offset | `SET_TEXTURE_SET_BUMP_ENV_MAT` and the methods after it, of the next stage if there is no pixel shader |
| 29 | `_ts_border_color` | `SET_TEXTURE_BORDER_COLOR` |
| 30 | `_ts_color_key` | `SET_COLOR_KEY_COLOR` |

### The first states

A new device sends a first value for every state. These values are tables of the executable, so they are not on this page.
`python native/run_tests.py --show triangle` prints all of them from your own copy.

## What a port gives

Most ports will write this layer anew and take the tables above. Who wants to keep the library can: it runs on Linux and Windows as it is, if these
are there.

- **A kernel**, 20 functions, and 3 for memory that are not the kernel's: memory, one interrupt with its deferred call, two events, and the video encoder.
  [graphics_console.py](../native/d3d8/tests/graphics_console.py) and [system_kernel.py](../native/system/tests/system_kernel.py) say what each has to do.
  13 more are only for a tool that films the game.
- **Memory at the console's addresses.** The library makes the processor's address of a physical one by adding 0x80000000 or 0xf0000000, and the chip gets
  the lower 28 bits. So the memory of 64 MB has to be there twice.
- **The registers** at 0xfd000000. [graphics_chip.c](../native/d3d8/chip/graphics_chip.c) shows, in 400 lines, what has to happen for the library to go on:
  the read position moves, fences are written to memory, retraces interrupt, a software command waits for the driver, `FLIP_STALL` for a retrace. Whoever
  draws adds the drawing. The program here protects these pages, and notices each access by the error that comes of it:
  [registers.cpp](../native/console/registers.cpp).
- **`round_as_the_console`** of [rounding.h](../native/include/rounding.h) at the start of each thread.

In [a title that uses three other libraries, too](NATIVE_TITLE.md) the same chip stands on the clock that all of them share, and the kernel is that of
the network and the sound: [native/title/console](../native/title/console). There the display goes back to the top when it is time for it. In the runs of
this page it does so at every second look of somebody who waits.

With 64 bits the port also gives `short_address` and `from_short_address`, because the chip reads addresses of 32 bits:
[NATIVE_64_BITS.md](NATIVE_64_BITS.md#one-idea) says how they work, and what is special for this library.

## What the comparison shows

45 runs with made-up calls, in rows that are random but the same each time. After each call these are compared between the original and each build: the
commands that it has written, the registers, the calls of the kernel, the result, all variables of the library, and the memory of the library and of the
game; at the end also the memory that the chip can read. That makes 642,935 entries, and 225 of the 226 functions of the original run meanwhile. Everything is
equal but the last digits of calculated floats.

**Rounding.** [NATIVE.md](NATIVE.md#rounding) says why these differ. Here they stand in matrices, fog, points, light and highlights, and nowhere else. The
largest difference is one part in a million of the largest number beside it, and in inverse matrices, by gcc, one part in 13,000. The limits of the tests are
one in a million and one in 10,000.

**The link.** The original was built with link-time code generation: the compiler saw all functions at once and chose for all together. One could think
that this makes the last digits. It does not: [one_by_one.py](../native/d3d8/tests/one_by_one.py) builds the same sources with the old compiler, but each file
by itself, and in all 45 runs the result is that of the original, to the last bit.

```
python native/d3d8/tests/one_by_one.py           # needs the old compiler, see README.md
python native/run_tests.py --faults d3d8         # puts twenty faults into copies of the library; the runs find each
```

**Around the original.** Some functions that the game calls have no code of their own in the executable, because the compiler put them into the game's
functions: those of [inlined.cpp](../src/d3d8/inlined.cpp) and [palette.cpp](../src/d3d8/palette.cpp). For the comparison clang builds them, around the
original.

**Not compared:**

- what the chip draws. Nothing here draws, and what a method does in the chip is known from public documents, not from this library;
- one function, `d3d_end_mmx_and_stop`: nothing calls it, and behind the stop it has no way back to a caller;
- a device for which there is too little memory. It would need a kernel that says no at each of its calls in turn, and first a look at what the library
  leaves behind each time;
- real time. The chip here goes on when the library looks at it, so that each run is the same on every computer.
