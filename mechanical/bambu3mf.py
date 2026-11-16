"""Write a 3MF that Bambu Studio opens as one object made of named, coloured parts.

Plain 3MF has no per-part filament, so this writes the parts with their filament slot in
Bambu's model_settings.config. A Bambu project also needs a full printer and filament
config, which is hundreds of keys that change between versions, so the local Bambu Studio
CLI builds that from its own P2S presets and the filament colours are set afterwards.
Without Bambu Studio installed the file still has the parts and slots, just no colours.
"""

import json
import os
import shutil
import subprocess
import tempfile
import zipfile

import MeshPart

BED = 256.0  # Bambu P2S
FLATPAK_ID = "com.bambulab.BambuStudio"
PRESET_DIRS = (
    "~/.config/BambuStudio/system/BBL",
    f"~/.var/app/{FLATPAK_ID}/config/BambuStudio/system/BBL",
)
PRINTER = "machine/Bambu Lab P2S 0.4 nozzle.json"
PROCESS = "process/0.20mm Standard @BBL P2S.json"
FILAMENT = {
    "PLA": "filament/Bambu PLA Basic @BBL P2S.json",
    "PETG": "filament/Bambu PETG Basic @BBL P2S 0.4 nozzle.json",
}

CONTENT_TYPES = ('<?xml version="1.0" encoding="UTF-8"?>\n'
                 '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                 '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                 '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>'
                 "</Types>")
REL_TYPE = "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"
NS = ('xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
      'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p"')
PARTS_FILE = "3D/Objects/parts.model"


def _rels(targets):
    rows = "".join(f'<Relationship Target="/{t}" Id="rel-{i + 1}" Type="{REL_TYPE}"/>' for i, t in enumerate(targets))
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            f"{rows}</Relationships>")


def _write_parts(meshes, path, object_name):
    """meshes is a list of (name, (points, facets), slot). Slots count from 1."""
    pts = [p for _, (points, _), _ in meshes for p in points]
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    # centre on the bed and stand on it
    shift = (BED / 2 - (lo[0] + hi[0]) / 2, BED / 2 - (lo[1] + hi[1]) / 2, -lo[2])

    objects = []
    for i, (_, (points, facets), _) in enumerate(meshes):
        verts = "".join(f'<vertex x="{p.x:.4f}" y="{p.y:.4f}" z="{p.z:.4f}"/>' for p in points)
        tris = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in facets)
        objects.append(f'<object id="{i + 1}" type="model"><mesh><vertices>{verts}</vertices>'
                       f"<triangles>{tris}</triangles></mesh></object>")
    parts_model = (f'<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" {NS}>'
                   f'<resources>{"".join(objects)}</resources><build/></model>')

    top_id = len(meshes) + 1
    comps = "".join(f'<component p:path="/{PARTS_FILE}" objectid="{i + 1}" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>'
                    for i in range(len(meshes)))
    move = f"1 0 0 0 1 0 0 0 1 {shift[0]:.4f} {shift[1]:.4f} {shift[2]:.4f}"
    # not labelled as a Bambu project, or Bambu Studio expects the full config and crashes without it
    main_model = (f'<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" {NS}>'
                  '<metadata name="Application">lamp_stand</metadata>'
                  f'<resources><object id="{top_id}" type="model"><components>{comps}</components></object></resources>'
                  f'<build><item objectid="{top_id}" transform="{move}" printable="1"/></build></model>')

    part_cfg = "".join(f'<part id="{i + 1}" subtype="normal_part">'
                       f'<metadata key="name" value="{name}"/>'
                       '<metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>'
                       f'<metadata key="extruder" value="{slot}"/></part>'
                       for i, (name, _, slot) in enumerate(meshes))
    model_settings = ('<?xml version="1.0" encoding="UTF-8"?>\n<config>'
                      f'<object id="{top_id}"><metadata key="name" value="{object_name}"/>'
                      f'<metadata key="extruder" value="1"/>{part_cfg}</object></config>')

    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", CONTENT_TYPES)
        z.writestr("_rels/.rels", _rels(["3D/3dmodel.model"]))
        z.writestr("3D/3dmodel.model", main_model)
        z.writestr("3D/_rels/3dmodel.model.rels", _rels([PARTS_FILE]))
        z.writestr(PARTS_FILE, parts_model)
        z.writestr("Metadata/model_settings.config", model_settings)


def _bambu_cli():
    """Command that runs Bambu Studio, installed natively or as a flatpak, or None."""
    for name in ("bambustudio", "bambu-studio"):
        exe = shutil.which(name)
        if exe:
            return [exe]
    flatpak = shutil.which("flatpak")
    if flatpak and subprocess.run([flatpak, "info", FLATPAK_ID], capture_output=True).returncode == 0:
        return [flatpak, "run", FLATPAK_ID]
    return None


def _bambu_project(raw, path, filaments):
    """Let Bambu Studio wrap the parts in a full P2S project, then set the filament colours."""
    cli = _bambu_cli()
    presets_dir = next((d for d in map(os.path.expanduser, PRESET_DIRS) if os.path.isdir(d)), None)
    if cli is None or presets_dir is None:
        return "Bambu Studio not found, written without colours"
    presets = ";".join(os.path.join(presets_dir, p) for p in (PRINTER, PROCESS))
    fils = ";".join(os.path.join(presets_dir, FILAMENT[m]) for _, m in filaments)
    # next to the output, because the flatpak can see the home folder but not /tmp
    with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(path))) as tmp:
        baked = os.path.join(tmp, "baked.3mf")
        run = subprocess.run(cli + ["--load-settings", presets, "--load-filaments", fils, "--export-3mf", baked, raw],
                             cwd=tmp, capture_output=True, timeout=300)
        if run.returncode != 0 or not os.path.exists(baked):
            return f"Bambu Studio CLI failed ({run.returncode}), written without colours"
        with zipfile.ZipFile(baked) as src, zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as out:
            for name in src.namelist():
                data = src.read(name)
                if name == "Metadata/project_settings.config":
                    cfg = json.loads(data)
                    cfg["filament_colour"] = [c for c, _ in filaments]
                    cfg["filament_type"] = [m for _, m in filaments]
                    data = json.dumps(cfg, indent=4)
                out.writestr(name, data)
    return "coloured"


def write_coloured(parts, path, object_name="assembly"):
    """parts is a list of (name, shape, filament) where filament is (colour hex, material)."""
    filaments = []
    for _, _, f in parts:
        if f not in filaments:
            filaments.append(f)
    meshes = []
    for name, shape, f in parts:
        mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.03, AngularDeflection=0.15, Relative=False)
        meshes.append((name, mesh.Topology, filaments.index(f) + 1))

    raw = path[:-4] + "_parts.3mf"  # Bambu Studio picks the reader by extension
    _write_parts(meshes, raw, object_name)
    result = _bambu_project(raw, path, filaments)
    if result == "coloured":
        os.remove(raw)
    else:
        os.replace(raw, path)
    print(f"{path}: {len(meshes)} parts on {len(filaments)} filaments, {result}")
