"""Generate matched GS programs in the build directory (picasso syntax)."""
from pathlib import Path


def emit(slot, position):
    flag = ", prim" if slot == 2 else ""
    return f"""    setemit {slot}{flag}
    mov pos, {position}
    mov tint, k.xyxy
    emit
"""


def save(name, layout, body, constants=""):
    Path(name + ".g.pica").write_text(f""".gsh {layout}
.entry generate
.constf k(0,1,-0.5,0)
{constants}
.out pos position
.out tint color
.proc generate
{body}    end
.end
""", encoding="ascii")


for name, layout, a, b, c in [
    ("f2", "fixed c3 c0 3", "c0", "c1", "c2"),
    ("p2", "point c0", "v0", "v1", "v2"),
    ("v2", "variable c10 2", "c1", "c2", "c3"),
]:
    # b0 selects reuse. The second triangle has a positive z marker.
    body = f"""    mov r0, {c}
    cmp k.x, lt, lt, r0.z
    jmpu !b0, edge
    jmpc cmp.x, corner
edge:
"""
    body += emit(0, a) + emit(1, b) + "corner:\n    mov r0.z, k.z\n" + emit(2, "r0")
    save(name, layout, body)

# Point expansion, all offsets in exact multiples of 1/32 clip units.
for name, offsets in [
    ("blade", [(-2, -3), (1, 3), (2, -3), (0, 3)]),
    ("burst", [(-1, -1), (1, 1), (-1, 1), (1, -1)]),
]:
    constants = "\n".join(f".constf d{i}({x/32},{y/32},0,0)" for i, (x, y) in enumerate(offsets))
    setup = "".join(f"    add r{i}, d{i}, v0\n" for i in range(4))
    edge = emit(0, "r0") + emit(1, "r1")
    if name == "blade":
        save(name, "point c0", setup + edge + emit(2, "r2") + emit(2, "r3"), constants)
    else:
        for n in (1, 4, 16):
            body = setup + edge + emit(2, "r2")
            for i in range(1, n):
                body += f"    jmpu b0, next{i}\n" + edge + f"next{i}:\n" + emit(2, f"r{2+i%2}")
            save(name+str(n), "point c0", body, constants)
