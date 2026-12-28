# Primitive Engine: how long does the emitted edge survive?

Run `wsl bash engine/app/ctr/maestro/build.sh` from the repository root.
Open `build/ctr-maestro/primitive.3dsx` in Azahar or Homebrew Launcher.
The program replaces `sdmc:/OpenSK-primitive.txt`, flushes each observation
and waits for START. Record the console model or emulator version alongside
the whole file. An incomplete log is inconclusive. The reuse case depends
on unverified hardware state; save other work before trying it on a console.

## What is already public

[Picasso](https://github.com/devkitPro/picasso/blob/master/Manual.md#gsh)
documents Point, Fixed Primitive and Variable Primitive. The project's
[Test 32](../../../gfx/ctr/README.md) already uses Variable Primitive
for subdivision. The question here concerns **Fixed Primitive** and the
lifetime of the three output slots across shader invocations.

Azahar's [emitter](https://github.com/azahar-emu/azahar/blob/master/src/video_core/pica/shader_unit.cpp)
stores a vertex by slot and submits all three on `prim`. Its
[geometry pipeline](https://github.com/azahar-emu/azahar/blob/master/src/video_core/pica/geometry_pipeline.cpp)
sets b15 after each invocation. [Citro3D draw calls](https://github.com/devkitPro/citro3d/blob/master/source/drawElements.c)
issue a primitive restart and clear the vertex cache. The test asks whether
the emitted edge and b15 survive that sequence independently. It cannot
attribute a change to an individual register in that sequence.

## Method and Azahar 2126.2 result

Each invocation consumes three positions. Two triangles cover a 64×64
square. Slots 0 and 1 form the black diagonal. Slot 2 is red if b15 is
clear, green if set. Clear b15 before the first draw of each case.

* `full`: emit all three slots both times.
* `reuse`: supply a degenerate dummy edge and skip its two EMITs on the
  second invocation. Only slot 2 changes. Culling is disabled.
* `negative`: emit the dummy edge. The second triangle must disappear.

| Draw boundary | Full vs reuse, differing RGBA pixels | Red / green pixels above 128 (both) | Negative differences |
|---|---:|---:|---:|
| One indexed draw | 0 | 496 / 496 | 2080 |
| Two indexed draws | 0 | 496 / 496 | 2080 |
| Two draws, explicitly clear b15 again | 0 | 992 / 0 | 2080 |

`MATCH` means all reuse images equal their full controls. `DIFFERENT`
means at least one pair differs. `INVALID` indicates a failed control or
interrupted capture. Interpret the b15 colors separately. The emulator
retained the edge even when b15 was explicitly cleared. This gives a
hardware prediction, with no claim of novelty or console confirmation.

## Remaining questions

1. Reproduce the table on Old and New 3DS. If only `single` matches,
   initialize the edge at every draw. If it fails, keep reuse inside
   one invocation. Test winding with culling before using this for ribbons.
2. Compare Point and Variable Primitive with equivalent controls. Check
   whether a program switch changes the result. A match here says nothing
   about those modes, frame boundaries or suspending the application.
3. Azahar explicitly leaves two questions open in `geometry_pipeline.cpp`:
   non-integral ratios of GS inputs to VS outputs in Point mode, and GS
   routing with unit 3 outside GS mode. Both violate emulator assumptions.
   Neither is exercised by this binary. A TODO alone does not establish
   that a hardware mode exists or that nobody has studied it.

For spell trails, compare a long strip against ordinary indexed triangles.
This probe saves two EMITs on the second triangle but keeps all six input
indices. Measure GPU time on hardware before adopting the technique.
