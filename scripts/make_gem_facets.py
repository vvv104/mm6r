"""Makes ui/images/gem_facets.png, the facet map of the glass gem at each face
(render::Canvas::glass): the user's stone of six slanted facets round a flat
table, in the coordinates of their drawing (64 x 104, the middle at 32, 52).

Each pixel holds the slope of its facet (r, g: the x and y of the facet's
normal, y down, 128 for flat), the lines of the facets' edges and of the
outline (b) and the stone's cover (a). Made once, kept beside the game.

Usage: python scripts/make_gem_facets.py [out.png]
"""
import math
import pathlib
import sys

from PIL import Image, ImageChops, ImageDraw

WIDTH, HEIGHT = 64, 104
SUPER = 8  # drawn this many times larger, then reduced: smooth edges
SLANT = math.radians(40.0)  # how far the six facets turn from the viewer

# The silhouette: an elongated hexagon with rounded corners (straight runs
# between the corners, each corner a quadratic curve).
CORNERS = [  # (start of the curve, its control point, its end)
    ((24.4, -31.7), (30.0, -27.5), (30.0, -20.5)),
    ((30.0, 20.5), (30.0, 27.5), (24.4, 31.7)),
    ((5.6, 45.8), (0.0, 50.0), (-5.6, 45.8)),
    ((-24.4, 31.7), (-30.0, 27.5), (-30.0, 20.5)),
    ((-30.0, -20.5), (-30.0, -27.5), (-24.4, -31.7)),
    ((-5.6, -45.8), (0.0, -50.0), (5.6, -45.8)),
]
TABLE = [(0.0, -27.5), (16.5, -15.13), (16.5, 15.13), (0.0, 27.5), (-16.5, 15.13), (-16.5, -15.13)]
FACETS = [  # each from the outer hexagon's corners to the table's
    [(-30.0, -27.5), (0.0, -50.0), (0.0, -27.5), (-16.5, -15.13)],
    [(0.0, -50.0), (30.0, -27.5), (16.5, -15.13), (0.0, -27.5)],
    [(30.0, -27.5), (30.0, 27.5), (16.5, 15.13), (16.5, -15.13)],
    [(30.0, 27.5), (0.0, 50.0), (0.0, 27.5), (16.5, 15.13)],
    [(0.0, 50.0), (-30.0, 27.5), (-16.5, 15.13), (0.0, 27.5)],
    [(-30.0, 27.5), (-30.0, -27.5), (-16.5, -15.13), (-16.5, 15.13)],
]
FACET_LINE = 0.7
OUTLINE = 1.8


def to_pixels(point):
    return ((point[0] + WIDTH / 2) * SUPER, (point[1] + HEIGHT / 2) * SUPER)


def silhouette():
    points = []
    for start, control, end in CORNERS:
        for k in range(17):
            s = k / 16
            points.append(((1 - s) ** 2 * start[0] + 2 * (1 - s) * s * control[0] + s * s * end[0],
                           (1 - s) ** 2 * start[1] + 2 * (1 - s) * s * control[1] + s * s * end[1]))
    return [to_pixels(p) for p in points]


def slope_byte(value):
    return max(0, min(255, round(128 + value * 127)))


def main():
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "ui/images/gem_facets.png")
    size = (WIDTH * SUPER, HEIGHT * SUPER)
    slopes = Image.new("RGB", size, (128, 128, 0))
    draw = ImageDraw.Draw(slopes)
    for facet in FACETS:
        cx = sum(p[0] for p in facet) / len(facet)
        cy = sum(p[1] for p in facet) / len(facet)
        length = math.hypot(cx, cy)
        nx, ny = cx / length * math.sin(SLANT), cy / length * math.sin(SLANT)
        draw.polygon([to_pixels(p) for p in facet], fill=(slope_byte(nx), slope_byte(ny), 0))
    draw.polygon([to_pixels(p) for p in TABLE], fill=(128, 128, 0))

    lines = Image.new("L", size, 0)
    drawn = ImageDraw.Draw(lines)
    for shape in FACETS + [TABLE]:
        points = [to_pixels(p) for p in shape]
        drawn.line(points + [points[0]], fill=255, width=round(FACET_LINE * SUPER), joint="curve")
    outline = silhouette()
    drawn.line(outline + [outline[0]], fill=255, width=round(OUTLINE * SUPER), joint="curve")

    cover = Image.new("L", size, 0)
    ImageDraw.Draw(cover).polygon(outline, fill=255)
    lines = ImageChops.multiply(lines, cover)

    red, green, _ = slopes.split()
    image = Image.merge("RGBA", (red, green, lines, cover))
    image.resize((WIDTH, HEIGHT), Image.LANCZOS).save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
