#!/usr/bin/env python3
"""Генерирует реалистичные деревья: ствол (конус с корой) + крона (карточки
с фотолиствой Leaf18). Три варианта: trunk_a/b/c.obj + canopy_a/b/c.obj.
Система координат: основание ствола в (0,0,0), вверх +Y."""
import math, os, random

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "models", "tree")

def quad(lines, voff, p0, p1, p2, p3, uv=((0, 0), (1, 0), (1, 1), (0, 1))):
    idx = []
    for p, (u, w) in zip((p0, p1, p2, p3), uv):
        lines.append(f"v {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}")
        lines.append(f"vt {u} {w}")
        idx.append(voff[0])
        voff[0] += 1
    lines.append("f " + " ".join(f"{i+1}/{i+1}" for i in idx))

def gen_variant(name, seed):
    rng = random.Random(seed)
    lines_t, voff = [], [0]
    # Curved trunk with a broad root flare and separate rings for bark UVs.
    h = rng.uniform(2.9, 3.6)
    lean_a = rng.uniform(0, math.pi * 2)
    lean = rng.uniform(0.02, 0.10)
    lx, lz = math.cos(lean_a) * lean, math.sin(lean_a) * lean
    seg = 12
    rings = []
    for level, radius in ((0.0,0.41),(0.14,0.32),(0.45,0.24),(0.73,0.18),(1.0,0.11)):
        ring = []
        for i in range(seg):
            a = i * math.tau / seg
            variation = 1.0 + 0.09 * math.sin(i*2.7 + seed)
            ring.append((math.cos(a)*radius*variation + lx*h*level*level,
                         h*level,
                         math.sin(a)*radius*variation + lz*h*level*level))
        rings.append(ring)
    apex = (lx*h*1.14, h*1.17, lz*h*1.14)
    for level in range(len(rings)-1):
        for i in range(seg):
            j = (i+1)%seg
            u0,u1 = i/seg*2, (i+1)/seg*2
            quad(lines_t, voff, rings[level][j],rings[level][i],
                 rings[level+1][i],rings[level+1][j],
                 ((u0,level*.35),(u1,level*.35),(u1,(level+1)*.35),(u0,(level+1)*.35)))
    for i in range(seg):
        j=(i+1)%seg
        quad(lines_t,voff,rings[-1][j],rings[-1][i],apex,apex)
    # Tapered roots break the straight cylinder silhouette at ground level.
    for j in range(6):
        angle=j*math.tau/6+rng.uniform(-.12,.12)
        start=(math.cos(angle)*.23,.26,math.sin(angle)*.23)
        end=(math.cos(angle)*rng.uniform(.65,1.05),.015,
             math.sin(angle)*rng.uniform(.65,1.05))
        tangent=(-math.sin(angle),0,math.cos(angle))
        quad(lines_t,voff,
             (start[0]+tangent[0]*.15,start[1],start[2]+tangent[2]*.15),
             (start[0]-tangent[0]*.15,start[1],start[2]-tangent[2]*.15),
             (end[0]-tangent[0]*.035,end[1],end[2]-tangent[2]*.035),
             (end[0]+tangent[0]*.035,end[1],end[2]+tangent[2]*.035))
    # Branches have tapered six-sided geometry, including secondary forks.
    for j in range(11):
        angle = j * 2.39996 + rng.uniform(-0.2, 0.2)
        sy = h * rng.uniform(0.42, 0.98)
        length = rng.uniform(1.0, 1.85)
        start = (lx*sy*sy/h, sy, lz*sy*sy/h)
        end = (start[0]+math.cos(angle)*length,
               sy+rng.uniform(0.22, 0.82), start[2]+math.sin(angle)*length)
        perp = (-math.sin(angle), 0, math.cos(angle))
        for k in range(6):
            a0=k*math.tau/6; a1=(k+1)*math.tau/6
            def ring(c, radius, a):
                return (c[0]+perp[0]*math.cos(a)*radius,
                        c[1]+math.sin(a)*radius,
                        c[2]+perp[2]*math.cos(a)*radius)
            quad(lines_t, voff, ring(start,0.13,a0),ring(start,0.13,a1),
                 ring(end,0.022,a1),ring(end,0.022,a0))
        if j%2==0:
            mid=tuple(start[k]*.35+end[k]*.65 for k in range(3))
            tip=(mid[0]+math.cos(angle+.65)*.64,mid[1]+.44,mid[2]+math.sin(angle+.65)*.64)
            quad(lines_t,voff,
                 (mid[0]+perp[0]*.045,mid[1],mid[2]+perp[2]*.045),
                 (mid[0]-perp[0]*.045,mid[1],mid[2]-perp[2]*.045),
                 (tip[0]-.01,tip[1],tip[2]-.01),(tip[0]+.01,tip[1],tip[2]+.01))
    with open(os.path.join(OUT, f"trunk_{name}.obj"), "w") as f:
        f.write("\n".join(lines_t) + "\n")

    # Крона: вертикальные карточки с листвой, плотный эллипсоид над стволом.
    lines_c, voff = [], [0]
    cx, cy, cz = lx * h * 1.4, h * 1.12, lz * h * 1.4
    rx, ry = rng.uniform(1.85, 2.3), rng.uniform(1.2, 1.6)
    n = 90
    leaf_uv = ((.22,.22),(.88,.22),(.88,1.0),(.22,1.0))
    for i in range(n):
        a = rng.uniform(0, math.pi * 2)
        rr = rng.uniform(0.02, 1.0)**.7
        px = cx + math.cos(a) * rx * rr
        pz = cz + math.sin(a) * rx * rr
        py = cy + rng.uniform(-1.0, 0.87) * ry
        yaw = rng.uniform(0, math.pi)
        s = rng.uniform(1.05, 1.75)
        ux, uz = math.cos(yaw) * s / 2, math.sin(yaw) * s / 2
        vy = s * 0.75
        if i % 5 == 0:
            # Sloped horizontal cards fill the crown from above and below.
            vx,vz=-uz,ux
            quad(lines_c,voff,
                 (px-ux-vx,py,pz-uz-vz),
                 (px+ux-vx,py+.12,pz+uz-vz),
                 (px+ux+vx,py+.18,pz+uz+vz),
                 (px-ux+vx,py+.04,pz-uz+vz),leaf_uv)
        else:
            quad(lines_c, voff,
                 (px - ux, py, pz - uz), (px + ux, py, pz + uz),
                 (px + ux, py + vy, pz + uz), (px - ux, py + vy, pz - uz),leaf_uv)
    with open(os.path.join(OUT, f"canopy_{name}.obj"), "w") as f:
        f.write("\n".join(lines_c) + "\n")

os.makedirs(OUT, exist_ok=True)
for name, seed in (("a", 11), ("b", 22), ("c", 33)):
    gen_variant(name, seed)
    print("wrote variant", name)
