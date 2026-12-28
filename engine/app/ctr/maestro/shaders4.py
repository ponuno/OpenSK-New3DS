"""One 4x4 cell per point. LOD boundaries follow complete quads."""
from pathlib import Path


def generate(reject):
    lines = [".gsh point c16", ".entry expand", ".out pos position",
             ".out tint color", ".proc expand"]
    if reject:
        lines += ["    cmp c15.x, lt, lt, v0.x", "    jmpc cmp.x, finish"]
    for q in range(8):
        if q in (1, 4):
            threshold = "y" if q == 1 else "z"
            lines += [f"    cmp c15.{threshold}, lt, lt, v0.z", "    jmpc cmp.x, finish"]
        a = q//2*3 + q%2
        # Two triangles share the diagonal. Each new quad resets all slots.
        for slot, offset, prim in [(0,0,False),(1,1,False),(2,4,True),(1,3,True)]:
            lines += [f"    setemit {slot}" + (", prim" if prim else ""),
                      f"    add pos, c{a+offset}, v0", "    mov tint, c15.wwww", "    emit"]
    return "\n".join(lines + ["finish:", "    end", ".end", ""])


if __name__ == "__main__":
    for name in ("clip4", "reject4"):
        Path(name+".g.pica").write_text(generate(name == "reject4"))
