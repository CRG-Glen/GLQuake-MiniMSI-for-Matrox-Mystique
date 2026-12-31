# MiniMSI

**GLQuake, hardware accelerated on a Matrox Mystique.**

<p>
  <img src="docs/mystique-start.png" width="49%" alt="Quake's start map running on a Matrox Mystique">
  <img src="docs/mystique-base.png" width="49%" alt="A Quake base level running on a Matrox Mystique">
</p>

*Captured from a real Mystique at 640x480.*

As far as we know, the Mystique (1996) never had an OpenGL driver that could
run GLQuake. MiniMSI is an `opengl32.dll` that takes the OpenGL calls GLQuake
makes and turns them into calls to Matrox's own 3D library for the card, the
Matrox Simple Interface (MSI). It works the way 3dfx's MiniGL did for the Voodoo: put
the DLL next to `glquake.exe` and run the game.

- Textured, Z-buffered and lit by Quake's own lightmaps
- Animated water and sky, light from shots and explosions (with GLQuake's
  `gl_flashblend 0`), and flashes for damage and pickups
- Matrox's own splash screen at start-up, as the MSI manual asks for
- Written for speed on an original Pentium

## What you need

- A Matrox Mystique (MGA-1064SG). Tested with 4 MB. MSI also supports the
  Mystique 220 (MGA-1164SG), but MiniMSI has not been tried on one.
- Windows 95 or 98 with Matrox's driver and DirectX, and the desktop in 16-bit
  colour.
- GLQuake and the Quake game data.
- `Msi95.dll`, Matrox's MSI library, which is in the release zip.

## Install

1. Download the latest zip from **Releases**.
2. Copy `opengl32.dll` and `Msi95.dll` into the Quake folder, next to
   `glquake.exe`. Do **not** put them in the Windows folder.
3. Run GLQuake at 640x480, for example `glquake -width 640 -height 480`.

MSI supports 640x480, 640x400 and 512x384. 512x384 is the fastest. Any other
size is drawn in the nearest of these, scaled.

If you get "invalid format" when starting, the DLL was damaged in copying.
Compare its size with the one in the zip.

## Speed

`timedemo demo1` on real hardware with a 4 MB Mystique, against WinQuake's
software rendering on the same PC. MiniMSI has its lighting on.

| Processor | Resolution | WinQuake (software) | GLQuake with MiniMSI | Gain |
|---|---|---|---|---|
| Pentium 100 | 512x384 | 13.5 fps | **20.0 fps** | 48% |
| Pentium 100 | 640x480 | 10.8 fps | **18.7 fps** | 73% |
| Pentium 200 | 512x384 | 18.3 fps | **27.7 fps** | 51% |
| Pentium 200 | 640x480 | 14.8 fps | **22.1 fps** | 49% |

## Keys and options

| Key | What it does |
|---|---|
| F11 | Lighting on or off. Off is a little faster. |
| F12 | Screen flash on or off |

GLQuake's own use of these two keys is replaced.

The options are small files in the Quake folder, read when GLQuake starts.
Watch that Windows does not add `.txt` to the name.

| File | What it does |
|---|---|
| `MINIMSI.NOSPLASH` | Empty file: skips the splash screen, which adds about 9 seconds. |
| `MINIMSI.LIGHT` | `1` = simpler lighting, about 4% faster. `0` = simplest and least accurate. `2` = full (the default). |
| `MINIMSI.FLASH` | Strength of the screen flash, `0.1` to `10` (default `3`), or `0` for off. A second number sets the underwater colour (default `1`, `0` = none). |
| `MINIMSI.STATS` | Empty file: writes frame rates and timings to `minimsi_stats.txt`. Costs about 0.3 fps. |

## Limits

- No texture filtering: the Mystique cannot do it.
- Lighting is worked out at the corners of each surface, and in the middle
  where it helps, so a sharp shadow inside a large surface looks soft.
- Full-screen flashes are a tint, because the card cannot blend a see-through
  colour over the picture.
- GLQuake's `screenshot` command does not work.
- `gl_texsort` must stay at 1, GLQuake's default, or the lighting is lost.
- Only written for and tested with GLQuake. Other OpenGL games will not work
  without changes.

## How it works

- **The Mystique only draws triangles**, so every vertex is transformed,
  clipped and projected on the CPU. The inner loops are hand-written Pentium
  FPU code.
- **Lighting.** GLQuake draws the world twice: textures first, then a lightmap
  blended on top. MSI has no such blend. MiniMSI holds the first pass back,
  matches each surface to its lightmap, reads the light from it, and draws the
  surface once with that light in its vertices.
- **Frames are recorded first** and sent to MSI at the buffer swap, so the CPU
  prepares one frame while the card draws the previous one.
- **Drawing order.** The world is drawn nearest first, so the card writes
  fewer hidden pixels.
- **Textures** are stored as 8-bit with one shared palette. Quake's textures
  all come from one 256-colour palette, so the colours are exactly the same
  in half the memory.

This is how close the lighting comes to real OpenGL:

![The same views in real OpenGL and in MiniMSI](docs/lighting.png)

*Two views in LibreQuake, drawn on a PC: real OpenGL on the left, MiniMSI with
a software stand-in for the card on the right.*

`minimsi.c` is commented throughout.

## Building

You need [Open Watcom v2](https://github.com/open-watcom/open-watcom-v2)
(Linux-hosted), Python 3, and `msi95.h` and `Msi95.lib` from the
`MSI95` folder of this [copy of the MSI SDK](https://github.com/kytulendu/MSISDK). Put those two next to `minimsi.c`, then:

```sh
WATCOM=/path/to/open-watcom sh build.sh
sh tests/run_tests.sh     # logic tests, natively with gcc
```

The code has to stay C89.

## Credits

- **Glen (CRG-Glen)**: idea, direction, and all the testing on real hardware.
- **Claude**, Anthropic's AI model: wrote the code, tests and documentation.
- **Matrox Graphics** for MSI, and **kytulendu** for preserving the SDK.
- **id Software** for releasing GLQuake's source, which showed exactly what
  the game asks of OpenGL.
- The lighting comparison uses maps and textures from
  [LibreQuake](https://github.com/lavenderdotpet/LibreQuake), under
  [its own licence](docs/LIBREQUAKE-COPYING.txt).

## Licence

MIT, see [LICENSE](LICENSE). It covers this project's own files, not the
game artwork in the pictures (Quake is id Software's), and not `Msi95.dll`. That file is Copyright
1996 Matrox Graphics Inc. and is supplied unchanged in the release zip because
MiniMSI cannot run without it.

This is an unofficial hobby project. It is not connected with or endorsed by
Matrox or id Software. Matrox, Mystique, Quake and the other names belong to
their owners.
