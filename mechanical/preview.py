"""Shaded preview images of the assembly, drawn with matplotlib from the FreeCAD meshes."""

import os

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from mpl_toolkits.mplot3d.art3d import Poly3DCollection  # noqa: E402

COLOURS = {
    "base": "#f2f2f2",
    "lid": "#f2f2f2",
    "leaf": "#f2f2f2",
    "carriage": "#f2f2f2",
    "slider": "#f2f2f2",
    "knuckle": "#f2f2f2",
    "head": "#f2f2f2",
    "knob": "#1a1a1a",
    "heatsink": "#8c8c8c",
    "diffuser": "#fafaf0",
}
# one small part per arm carries the colour of that arm's LED, the rest stays white
ACCENT_PART = "slider"
ACCENTS = ("#d62828", "#2a9d4b", "#1f5fd1")


def colour_of(name):
    """Colour for an assembly part name like slider_1, where the number is the arm."""
    key = name.split("_")[0]
    arm = name.rsplit("_", 1)[-1]
    if key == ACCENT_PART and arm.isdigit():
        return ACCENTS[int(arm) % len(ACCENTS)]
    return COLOURS.get(key, "#888888")
LIGHT = np.array([0.4, -0.5, 0.8])


def _triangles(shape, tolerance=0.4):
    pts, tris = shape.tessellate(tolerance)
    pts = np.array([[p.x, p.y, p.z] for p in pts])
    return pts[np.array(tris)] if tris else np.zeros((0, 3, 3))


def _shade(tri, colour):
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    k = 0.45 + 0.55 * np.abs(n @ (LIGHT / np.linalg.norm(LIGHT)))
    rgb = np.array(matplotlib.colors.to_rgb(colour))
    return np.clip(rgb[None, :] * k[:, None], 0, 1)


def render_plate(placed, bed, out_dir):
    """Top and angled views of the print plate, to check the layout."""
    fig = plt.figure(figsize=(14, 7), dpi=110)
    for i, (elev, azim) in enumerate(((90, -90), (35, -60))):
        ax = fig.add_subplot(1, 2, i + 1, projection="3d")
        for name, shape in placed:
            tri = _triangles(shape, 0.6)
            ax.add_collection3d(Poly3DCollection(tri, facecolors=_shade(tri, COLOURS.get(name.split("_")[0], "#888")),
                                                 edgecolors="none"))
        ax.plot([0, bed, bed, 0, 0], [0, 0, bed, bed, 0], [0] * 5, "r--", lw=1)
        ax.set_xlim(0, bed)
        ax.set_ylim(0, bed)
        ax.set_zlim(0, bed)
        ax.set_box_aspect((1, 1, 1))
        ax.view_init(elev=elev, azim=azim)
    fig.tight_layout()
    path = os.path.join(out_dir, "demo_plate.png")
    fig.savefig(path)
    print(f"plate preview written to {path}")


def render(world, out_dir, footprint=(200.0, 150.0)):
    meshes = []
    for name, shape in world.items():
        tri = _triangles(shape)
        meshes.append((tri, _shade(tri, colour_of(name))))
    allpts = np.concatenate([m[0].reshape(-1, 3) for m in meshes])
    lo, hi = allpts.min(axis=0), allpts.max(axis=0)
    centre = (lo + hi) / 2
    span = (hi - lo).max() / 2 * 1.05

    views = [("iso", 25, -60), ("front", 0, -90), ("side", 0, 0), ("top", 90, -90)]
    fig = plt.figure(figsize=(16, 12), dpi=110)
    for i, (title, elev, azim) in enumerate(views):
        ax = fig.add_subplot(2, 2, i + 1, projection="3d")
        for tri, col in meshes:
            ax.add_collection3d(Poly3DCollection(tri, facecolors=col, edgecolors="none"))
        if title == "top":
            fx, fy = footprint[0] / 2, footprint[1] / 2
            xs = np.array([-fx, fx, fx, -fx, -fx]) + centre[0]
            ys = np.array([-fy, -fy, fy, fy, -fy]) + centre[1]
            ax.plot(xs, ys, np.full(5, hi[2] + 1), "r--", lw=1)
        ax.set_xlim(centre[0] - span, centre[0] + span)
        ax.set_ylim(centre[1] - span, centre[1] + span)
        ax.set_zlim(centre[2] - span, centre[2] + span)
        ax.set_box_aspect((1, 1, 1))
        ax.view_init(elev=elev, azim=azim)
        ax.set_title(title)
        ax.set_xlabel("x")
        ax.set_ylabel("y")
        ax.set_zlabel("z")
    fig.tight_layout()
    path = os.path.join(out_dir, "preview.png")
    fig.savefig(path)
    print(f"preview written to {path}")
