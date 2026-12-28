#!/usr/bin/env python3
"""Golden-master сравнение сцены: tools/compare_scene.py <actual.json> <golden.json>
Сравнивает множества объектов (порядок не важен) с допуском 1e-4 по координатам.
Выход 0 — совпало, 1 — расхождение (детали в stdout)."""
import json, sys

TOL = 1e-4

def load(path):
    with open(path) as f:
        items = json.load(f)
    norm = set()
    for it in items:
        key = (it["kind"], it["skin"], it["collides"]) + tuple(
            round(v / TOL) for v in it["pos"] + it["size"])
        norm.add(key)
    return norm

def main():
    if len(sys.argv) != 3:
        print("usage: compare_scene.py <actual.json> <golden.json>", file=sys.stderr)
        return 2
    a, g = load(sys.argv[1]), load(sys.argv[2])
    if a == g:
        print(f"scene ok: {len(g)} objects match")
        return 0
    only_a, only_g = a - g, g - a
    print(f"scene MISMATCH: only_actual={len(only_a)} only_golden={len(only_g)}")
    for k in sorted(only_a)[:10]: print("  +", k)
    for k in sorted(only_g)[:10]: print("  -", k)
    return 1

if __name__ == "__main__":
    sys.exit(main())
