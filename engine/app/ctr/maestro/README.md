# PICA200 lab

[Сводные выводы по MAESTRO-G, аппаратные замеры и план проверки в порте](FINDINGS.ru.md)

[Lab 6: Tamriel grass, vertex vs geometry shader wind and program switches](LAB6.ru.md)
builds with `wsl bash engine/app/ctr/maestro/build6.sh`. Requires installed game packs.

[Lab 5: one run for grass instancing, wind, camera, sphere culling and LOD](LAB5.ru.md)
builds with `wsl bash engine/app/ctr/maestro/build5.sh`. Press A once.

[Lab 4: conditional EMIT, culling and dynamic LOD](LAB4.ru.md)
builds with `wsl bash engine/app/ctr/maestro/build4.sh`. Start with `probe`.

[Lab 3: indexed meshes vs full and incremental GS emission](LAB3.ru.md)
builds with `wsl bash engine/app/ctr/maestro/build3.sh`.

[Lab 2: microtriangles, EMIT, vertex reuse, grass and GS transitions](LAB2.ru.md)
builds separately with `wsl bash engine/app/ctr/maestro/build2.sh`.

Start with the [Primitive Engine lab manual (Russian)](LAB.ru.md).
`lab.3dsx` covers three geometry shader modes. `primitive.3dsx` is a
smaller fixed-mode reproducer and `maestro.3dsx` covers TEX3.

## Procedural texture probe

The same build also produces the [Primitive Engine experiment](primitive.md).

From the repository root in WSL:

```sh
DEVKITPRO="$HOME/devkitpro" bash engine/app/ctr/maestro/build.sh
```

Set `DEVKITPRO` to the installation containing devkitARM, libctru, Citro3D
and picasso. Run `build/ctr-maestro/maestro.3dsx` in Azahar or through the
Homebrew Launcher. Each run replaces `sdmc:/OpenSK-maestro.txt`. The bottom
screen shows the result; START exits. A missing final PASS means the run
did not establish success. No converted data or changes to the game required.

## What passed in Azahar 2126.2

Seven offscreen draws, 128 samples per draw from the middle row. TEX3 reads
texcoord1; texcoord0 stays zero. The color table starts at index 33, with
33 stops and linear filtering. `peak` is the maximum absolute channel error
against the CPU reference for modes 0, 1 and 4 (limit 3/255).

| Mode | Input and check | Observed |
|---|---|---|
| 0 | U ramp, V=0.375, alpha=V² | peak 1 |
| 1 | RGB coordinate min(1, sqrt(U²+V²)), same alpha | peak 1 |
| 4 | U ramp with V=1−U, independent alpha=V² | peak 1 |
| 2 twice | Perturb U, preserve blue, alpha and R+G; require ≥32 red samples to change by >3 | 70 changed; identical repeats |
| 3 | Disable TEX3 and select a TEV constant | exact RGBA 11 22 33 FF |
| 0 again | Rebind tables and restore first ramp | bit-identical |

Noise checks repeatability and channel isolation, not the exact noise
function. The radial case covers one slice. Hardware results, command
buffer use in a game scene and frame time remain unknown.

## First port experiment to try

`../maestro96.h` uses a 64×8 TEX1 image for RGB only. In `../dynfx92.h`
the two palette coordinates differ: red × emissive red × tint red for
color, alpha × material alpha × tint alpha × fade for opacity. TEX3 can
accept them as U and V in one draw. Start with unlit effects without
falloff or animated gain. Keep TEX0 for the base image and multiply its
alpha by the TEX3 alpha in TEV. Use the existing CPU path as reference.
Sample the 33-stop opacity curve at i/128 for the 129 alpha-map inputs.
Remove the TEX1 half-texel offset and half-scale from the palette uniforms.
Compare bright boundaries and translucent edges: lookup after rasterization
can differ from interpolating the results of vertex lookups.

Seven full ramps fit in 256 colors. Citro3D emits 512 words for a dirty
color/difference table and 128 per dirty mapping table, plus headers.
Changing the offset alone can reuse resident colors. Separate alpha maps
still need rebinding when the curve changes. Count distinct curves, table
uploads, eligible vertices and command buffer high-water mark along the
same walk before deciding whether to integrate. Test radial masks on
billboards separately; a projected circle cannot replace view-normal falloff.

References: [Citro3D table packing and uploads](https://github.com/devkitPro/citro3d/blob/master/source/proctex.c),
[devkitPro TEX3 example](https://github.com/devkitPro/3ds-examples/blob/master/graphics/gpu/proctex/source/main.c).
