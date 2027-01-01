# d3d8: pictures

This library draws the game. It is Direct3D 8 together with the driver of the console's graphics chip. The game (*the title* in the
comments) makes the one device with `Direct3D_CreateDevice` (3f5240). For each picture it usually clears with `D3DDevice_Clear` (3f9fc0),
sets textures and states, draws with calls such as `D3DDevice_DrawIndexedVertices` (3fafa0), and shows the result with `D3DDevice_Swap`
(3f9d00).

## Start here

1. The head of [d3d8_lib.h](../../include/d3d8_lib.h) explains how the library speaks to the chip, and the words that all files use. For the
   driver, that of [d3d8_miniport.h](../../include/d3d8_miniport.h) explains the chip.
2. `D3DDevice_DrawVertices` ([push_buffer.cpp](push_buffer.cpp)) is the shortest function that draws.
3. `d3d_send_changes_and_streams` ([state_changes.cpp](state_changes.cpp)) runs before each draw that reads its vertices from memory.
4. `d3d_set_fence` and `d3d_wait_for_fence` ([push_buffer.cpp](push_buffer.cpp)) are how the processor waits for the chip.

## How it works

**A triangle, from the draw call to the chip.**

1. The processor never draws. It writes commands into the *push buffer*, a ring in memory, and the chip reads them there on its own. A
   command is a header, which names a *method* and a count, and as many values.
2. Before the draw the game sets states. A function such as `D3DDevice_SetRenderState_FogColor` ([render_states.cpp](render_states.cpp))
   writes its command at once. Others only mark in `g_changes` what has to be sent before the next draw.
3. `D3DDevice_DrawIndexedVertices` ([push_buffer.cpp](push_buffer.cpp)) begins with `d3d_send_changes_and_streams`
   ([state_changes.cpp](state_changes.cpp)). For the marks `d3d_send_changes` calls the functions that write the states, such as
   `d3d_send_combiners` ([combiners.cpp](combiners.cpp)). Stream or base index changes send vertex addresses unless streams are direct.
4. After pending changes, `push_1` writes the first word of the primitive itself, the `NV097_SET_BEGIN_END` header (0x000417fc).
   The kind follows (5 for triangles), then commands for the indices and the end. The chip reads the vertices from their own memory.
5. If the push buffer has no room, `d3d_make_space` begins a new segment. It waits if the chip still needs those words. While recording,
   it goes back to the start of the recording instead.
6. `d3d_kick` tells the chip how far it may read. The driver calls it for new segments and ordinary fences. A wait may need no new fence.

**What lies outside of the picture.** The library cuts no triangle at the edge: that is the chip's work. It only says where the edges are.
`D3DDevice_SetViewport` ([textures_and_viewport.cpp](textures_and_viewport.cpp)) limits the right and bottom edges and clears the scissors.
`D3DDevice_SetScissors` sends the viewport or up to eight rectangles. It can also exclude them.
`d3d_push_viewport` ([render_states.cpp](render_states.cpp)) sends how near and how far a point may be.

**A program for the vertices.** The chip has room for 136 instructions of four dwords each. `d3d_load_shader`
([shaders_and_targets.cpp](shaders_and_targets.cpp)) sends the instruction at which loading begins (`NV097_SET_TRANSFORM_PROGRAM_LOAD`),
then the shader's commands with constants and instructions, just as they are in its record. `d3d_remember_shader` keeps a copy of both,
unless the game has asked for a device without copies. `d3d_set_vertex_shader` chooses between such a program and the chip's fixed rules.

**A texture, from the memory of the game to the chip.** The library never sorts pixels: the file, or the game, must have put them as the chip wants them. In most
formats they are *swizzled*: in the place of a pixel the bits of column and row take turns, the column's first, and what is left of the longer side stands above.
`D3DDevice_SetTexture` sends the address and the format, whose number says how the pixels lie, and the chip reads them when it draws.

**A picture, from the swap to the screen.**

1. `D3DDevice_Swap` ([swap_and_clear.cpp](swap_and_clear.cpp)) normally sets a *fence*, a command that makes the chip write a number to memory.
   It waits for the fence from two swaps back if present. A copy can span calls and starts a picture at the draw or target step.
2. `d3d_swap_by_flip` passes the memory of the back buffer, into which the game draws, to the front buffer, which the screen shows. For
   scaling, multisampling or a requested copy, `d3d_swap_by_copy` makes the front buffer the target. With `k_swap_draw` it draws the
   picture. With `k_swap_target` alone it leaves that to the game.
3. A *software command* uses the no-operation method with a value that stops the chip and interrupts the processor. A flip sends it,
   as does a copy before drawing with two buffers or at the finish with three.
4. The interrupt leaves the work to `d3d_handle_deferred` ([interrupts.cpp](interrupts.cpp)), which gets to `s_miniport::run_command`. That
   decides at which *retrace* the picture may appear, the moment when the display goes back to the top.
5. At that retrace `s_miniport::show_due_pictures` gives the address to the display (`s_miniport::show_picture` in
   [video_mode.cpp](video_mode.cpp)). A late picture waits for the next retrace unless `k_show_at_once` is set.

## The files

| File | What it does |
| --- | --- |
| **Device and buffers** | |
| [device.cpp](device.cpp) | Opens the device in order: push buffer, driver, picture buffers, video mode, first states. |
| [push_buffer.cpp](push_buffer.cpp) | Room in the push buffer, fences, waiting. Draw calls. References to resources. |
| [swap_and_clear.cpp](swap_and_clear.cpp) | Chooses between exchanging and copying at a swap. Clears. Sets the pixel shader. |
| [formats.cpp](formats.cpp) | How large a texture or surface is, and where each of its smaller levels lies. |
| [math.cpp](math.cpp) | Matrices, roots and powers. |
| [inlined.cpp](inlined.cpp) | Functions that exist in the executable only inside the game's own: opening a texture for writing, buffers, single states. |
| [palette.cpp](palette.cpp) | The same for the colors of a palette. |
| [small_functions.cpp](small_functions.cpp) | Functions that the executable has twice, inside the game's own and at a place of their own: vertices given one by one, depth test, stipple. |
| [d3d8.cpp](d3d8.cpp) | Lists the files in the order in which they must be linked. |
| **State of a draw** | |
| [render_states.cpp](render_states.cpp) | Makes the device. Fog, blending, smooth edges and other states, and how textures are read. |
| [shaders_and_targets.cpp](shaders_and_targets.cpp) | Who computes a vertex: the chip's fixed rules or a program. Constants, and the targets of drawing. |
| [textures_and_viewport.cpp](textures_and_viewport.cpp) | Textures, palettes, matrices, viewport, scissors, and counting visible pixels. |
| [state_changes.cpp](state_changes.cpp) | Sends before a draw what was only marked: points, fog, lights, matrices, vertex addresses. |
| [texture_matrices.cpp](texture_matrices.cpp) | The same for the matrices of texture coordinates. |
| [combiners.cpp](combiners.cpp) | The same for the color of a pixel: turns texture states into a program of the chip's combiners. |
| **The driver** | |
| [miniport.cpp](miniport.cpp) | Starts and stops the chip. Makes the records that say which memory it may use. |
| [chip_setup.cpp](chip_setup.cpp) | First values of the registers. |
| [interrupts.cpp](interrupts.cpp) | Interrupts, software commands, and which picture is due. |
| [video_mode.cpp](video_mode.cpp) | Chooses the video mode by cable, region, size and settings of the console. The address of the picture, and the gamma table. |
| [patches.cpp](patches.cpp) | Repairs recorded commands before they run again. Prints for the debugger. |
| **For development** | |
| [film.cpp](film.cpp) | Captures pictures for a tool or a file. Also plays pictures from a file. |

## Good to know

- Memory that the chip still reads must not change. `d3d_wait_for_resource` waits for the last use recorded on the resource or a surface's
  parent. If the device still holds either, it waits for all drawing so far. The functions that give the game a texture's address do that
  by themselves, unless it asks them not to.
- A resource counts the game's references and the device's own apart. It is freed when both are 0.
- The device begins with `put` and `limit`: the next free place in the push buffer, and where to ask for room. `begin_push` returns `put`
  after that test. Outside a recording a function may then write 128 dwords (`k_push_room`).
- `D3DDevice_Begin` lets the vertices come one by one, through the push buffer.
- A texture that comes from a file has only a distance in place of its address. `D3DResource_Register` ([inlined.cpp](inlined.cpp)) makes the
  address of it, and `D3DDevice_SetTexture` ([textures_and_viewport.cpp](textures_and_viewport.cpp)) sends that to the chip.
- For another graphics chip not only the driver has to be written anew. Commands of this chip (`METHOD` with a name that begins with `NV`)
  stand in most of the files, and the numbers of the formats are the chip's, too. The game itself also writes commands, into the room that it
  gets from `D3DDevice_BeginPush` ([push_buffer.cpp](push_buffer.cpp)) or `D3D::MakeRequestedSpace` ([inlined.cpp](inlined.cpp)). What a new
  library has to offer are the functions that the game calls: those with public names, such as `D3DDevice_Swap`, and the few at the end of
  [inlined.cpp](inlined.cpp).
- [NATIVE_GRAPHICS.md](../../docs/NATIVE_GRAPHICS.md) follows one triangle from the calls to the words that the chip reads, and lists what each
  call and each state tells it.
- The library was compiled in one link with the game, so the order of files and functions is part of the result. Do not move any.
- Four functions that write constants, the one for simple states, and most of [math.cpp](math.cpp) are assembly in the original.
  [in_c/d3d8](../../in_c/d3d8) has them in C.
