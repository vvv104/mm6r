"""Makes ui/models/gem.json, the cut stone at each face (ui::GemModel): the
user's outline of the stone (an elongated hexagon, 64 x 104 units, the middle
at 0, 0; x right, y down) cut as a step-cut gem: a flat table the outline's
shape at TABLE_SHARE of its size, CROWN units above the girdle; the crown's six
facets from the table's edges down to the girdle; a girdle BAND units thick;
the pavilion's six facets from the girdle down to a keel KEEL_SHARE of the
outline, PAVILION units below; the light it gives of itself (GLOW, a share of
its colour). And its materials: the light a stone of THICKNESS units lets
through (photos of the stones) and their refractive indices.

Usage: python scripts/make_gem.py [out.json]
"""
import json
import math
import pathlib
import sys

OUTLINE = [(0.0, -50.0), (30.0, -27.5), (30.0, 27.5), (0.0, 50.0), (-30.0, 27.5), (-30.0, -27.5)]
EXTENT = (64.0, 104.0)
TABLE_SHARE, CROWN, BAND, PAVILION, KEEL_SHARE = 0.55, 8.0, 1.2, 26.0, 0.12
THICKNESS = 30.0
GLOW = 0.25  # the user's wish: a small glow from inside
MATERIALS = {
    "emerald": {"colour": [0.10, 0.80, 0.42], "refraction": 1.58},
    "topaz": {"colour": [0.95, 0.70, 0.08], "refraction": 1.62},
    "ruby": {"colour": [0.85, 0.04, 0.16], "refraction": 1.77},
    "clear": {"colour": [0.97, 0.98, 1.00], "refraction": 2.0},
}


def sub(a, b):
    return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def unit(v):
    length = math.sqrt(dot(v, v))
    return [c / length for c in v]


def face(normal, point, outward):
    """The face through `point` with `normal` turned to `outward`."""
    n = unit(normal)
    if dot(n, outward) < 0:
        n = [-c for c in n]
    return [round(c, 6) for c in n] + [round(dot(n, point), 6)]


def faces():
    result = [[0.0, 0.0, 1.0, CROWN]]  # the table
    for i, a in enumerate(OUTLINE):
        b = OUTLINE[(i + 1) % len(OUTLINE)]
        edge = [b[0] - a[0], b[1] - a[1], 0.0]
        middle = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0.0]
        corner = [a[0], a[1], 0.0]
        result.append(face([edge[1], -edge[0], 0.0], corner, middle))  # the girdle
        table = [a[0] * TABLE_SHARE, a[1] * TABLE_SHARE, CROWN]
        result.append(face(cross(edge, sub(table, corner)), corner, [middle[0], middle[1], 1.0]))  # crown
        low = [a[0], a[1], -BAND]
        keel = [a[0] * KEEL_SHARE, a[1] * KEEL_SHARE, -BAND - PAVILION]
        result.append(face(cross(edge, sub(keel, low)), low, [middle[0], middle[1], -1.0]))  # pavilion
    return result


def main():
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "ui/models/gem.json")
    out.parent.mkdir(parents=True, exist_ok=True)
    model = {"extent": list(EXTENT), "faces": faces(), "thickness": THICKNESS, "glow": GLOW,
             "materials": MATERIALS}
    # A face to a line.
    faces_text = ",\n".join("    " + json.dumps(f) for f in model["faces"])
    materials_text = ",\n".join(f"    {json.dumps(k)}: {json.dumps(v)}" for k, v in MATERIALS.items())
    text = (f'{{\n  "extent": {json.dumps(model["extent"])},\n  "faces": [\n{faces_text}\n  ],\n'
            f'  "thickness": {THICKNESS},\n  "glow": {GLOW},\n  "materials": {{\n{materials_text}\n  }}\n}}\n')
    json.loads(text)
    out.write_text(text, encoding="utf-8")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
