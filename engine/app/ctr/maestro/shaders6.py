"""Expand three or four independent textured quads from one point."""


def generate():
    lines = [".gsh point c37", ".entry expand", ".out pos position", ".out tint color",
             ".out uv texcoord0", ".proc expand", "    mul r2.x, c4.x, v0.w"]
    for i in range(16):
        if i==12:
            lines.append("    jmpu b0, finish")
        c = 5+2*i
        slot = (0,1,2,1)[i%4]
        lines += [f"    setemit {slot}"+(", prim" if i%4>=2 else ""),
                  f"    add r0, c{c}, v0", f"    mul r1.x, c{c}.w, r2.x",
                  "    add r0.x, r0.x, r1.x"]
        lines += [f"    dph pos.{k}, r0, c{j}" for j,k in enumerate("xyzw")]
        lines += [f"    mov tint, c{c+1}.zzzw", f"    mov uv, c{c+1}", "    emit"]
    return "\n".join(lines+["finish:", "    end", ".end"])


if __name__=="__main__":
    print(generate())
