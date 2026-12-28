"""Point GS for the 3/4-card layouts verified by MAESTRO Lab 6."""
print(""".gsh point c52
.entry expand
.out pos position
.out tint color
.out uv texcoord0
.proc expand""")
for i in range(16):
    if i == 12:
        print("    jmpu b0, finish")
    c = 4 + 3*i
    print("    setemit", str((0, 1, 2, 1)[i%4]) + (", prim" if i%4 >= 2 else ""))
    for r, k in enumerate("xyz"):
        print(f"    dp4 r0.{k}, c{c}, v{r}")
    for r, k in enumerate("xyzw"):
        print(f"    dph pos.{k}, r0, c{r}")
    print(f"    mul tint, c{c+2}, v3\n    mov uv, c{c+1}\n    emit")
print("finish:\n    end\n.end")
