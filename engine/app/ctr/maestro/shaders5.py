"""Emit crossed grass cards. v0 = xyz/radius; v1 = axis.xy/height/wind."""
from pathlib import Path


def generate(cull):
    s = [".gsh point c13", ".entry expand", ".out pos position", ".out tint color",
         ".proc expand"]
    if cull:
        for plane in range(4,10):
            s += [f"    dph r0.x, v0, c{plane}", "    cmp r0.x, lt, lt, -v0.w",
                  "    jmpc cmp.x, finish"]
    s += ["    dph r0.w, v0, c3",
          "    mov r1, v0", "    mul r2.x, c10.w, v1.w",
          "    mul r2.y, c12.x, v1.y", "    add r2.x, r2.x, r2.y",
          "    add r1.x, r2.x, r1.x", "    add r1.y, v1.z, r1.y",
          "    mov r3, c11.xxxx", "    mov r3.x, v1.x", "    mov r3.z, v1.y",
          "    mov r4, c11.xxxx", "    mov r4.x, -v1.y", "    mov r4.z, v1.x",
          "    add r5, r3, r4", "    mul r5, c10.z, r5"]
    for card in range(3):
        if card:
            s += [f"    cmp c10.{'xy'[card-1]}, lt, lt, r0.w", "    jmpc cmp.x, finish"]
        for slot, top, sign, prim in [(0,False,"-",False),(1,False,"",False),
                                      (2,True,"",True),(1,True,"-",True)]:
            s += [f"    setemit {slot}" + (", prim" if prim else ""),
                  f"    add r6, {'r1' if top else 'v0'}, {sign}r{card+3}"]
            s += [f"    dph pos.{k}, r6, c{i}" for i,k in enumerate("xyzw")]
            s += ["    mov tint, c11.xyzw" if top else "    mov tint, c11.zyxw", "    emit"]
    return "\n".join(s+["finish:", "    end", ".end", ""])


if __name__ == "__main__":
    for name in ("expand5","cull5"):
        Path(name+".g.pica").write_text(generate(name=="cull5"))
