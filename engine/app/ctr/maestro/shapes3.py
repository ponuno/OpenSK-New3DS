"""Schedule eight distinct triangles into the three output slots of PICA."""
from pathlib import Path


def quad(i):
    return [(i, i+1, i+2), (i, i+2, i+3)]


shapes = {
    "cards": [t for i in range(0, 16, 4) for t in quad(i)],
    "fan": [(0, i+1, (i+1) % 8+1) for i in range(8)],
    "strip": [(i, i+1, i+2) for i in range(8)],
    "grid": [(j, j+3, j+1) if half == 0 else (j+1, j+3, j+4)
             for j in (0, 1, 3, 4) for half in range(2)],
}


def generate(name, triangles, textured=True):
    slots = [None]*3
    indices = []
    emitted = 0
    shader = [""".gsh point c32
.entry expand
.out pos position
.out tint color"""]
    if textured:
        shader.append(".out uv texcoord0")
    shader.append(".proc expand")
    for i, face in enumerate(triangles):
        assert len(set(face)) == 3 and max(face) < 16
        retained = [s for s, v in enumerate(slots) if v in face]
        fresh = [s for s in range(3) if s not in retained]
        incoming = [v for v in face if v not in slots]
        assert len(fresh) == len(incoming) and fresh
        for s, v in zip(fresh, incoming):
            slots[s] = v
        assert set(slots) == set(face)
        # Match the exact submitted order, including winding, in the VS control.
        indices.extend(slots)
        emitted += len(fresh)
        if retained:
            shader.append(f"    jmpu b0, fresh{i}")
        for s in retained + fresh:
            if retained and s == fresh[0]:
                shader.append(f"fresh{i}:")
            reg = 2*slots[s]
            shader.extend([f"    setemit {s}" + (", prim" if s == fresh[-1] else ""),
                           f"    add pos, c{reg}, v0",
                           f"    mov tint, c{reg+1}.zzzw"])
            if textured:
                shader.append(f"    mov uv, c{reg+1}")
            shader.append("    emit")
    Path(name+".g.pica").write_text("\n".join(shader)+"\n    end\n.end\n", encoding="ascii")
    return "{%d,%d,{%s}}" % (max(indices)+1, emitted, ",".join(map(str,indices)))


if __name__ == "__main__":
    table = [generate(name, faces) for name, faces in shapes.items()]
    solid = [generate(name+"solid", faces, False) for name, faces in shapes.items()]
    assert table == solid
    Path("shapes3.h").write_text("static const Shape shapes[]={\n"+",\n".join(table)+"\n};\n", encoding="ascii")
