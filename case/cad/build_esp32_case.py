"""Parametric CadQuery enclosure. Millimetres; print meshes are already oriented.

Run with the Python environment in work/cad-env, or Python + cadquery/trimesh.
Board envelope supplied by the owner; internal component proxies are illustrative.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

import cadquery as cq
import numpy as np
import trimesh


DEFAULTS = {
    "body_length": 57.0,
    "body_width": 28.0,
    "antenna_length": 6.2,
    "antenna_width": 18.5,
    "measured_usb_to_lowest_span": 8.4,
    "chip_height_above_pcb": 4.7,
    "usb_edge_gap_reference": 2.8,
    "pcb_thickness_assumed": 1.6,
    "side_clearance": 0.6,
    "end_clearance": 1.0,
    "wall": 2.0,
    "floor": 2.4,
    "lid_thickness": 2.0,
    "under_pcb_clearance": 8.4,
    "chip_headroom": 1.3,
    "lid_fit_gap": 0.25,
    "lid_rim_thickness": 1.2,
    "lid_rim_depth": 2.6,
    "pcb_hold_down_clearance": 0.3,
    "foot_height": 3.0,
    "foot_diameter": 7.0,
}


def block(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1-x0, y1-y0, z1-z0,
        centered=(False, False, False)).translate((x0, y0, z0))


def rounded_rect(x0, x1, y0, y1, z0, z1, radius):
    return block(x0, x1, y0, y1, z0, z1).edges("|Z").fillet(radius)


def capsule(x, y, z, length, width, depth, angle=90):
    return (cq.Workplane("XY", origin=(x, y, z))
            .slot2D(length, width, angle).extrude(depth))


def mesh(shape):
    vertices, faces = shape.val().tessellate(0.06, 0.12)
    return trimesh.Trimesh(np.array([v.toTuple() for v in vertices]),
                           np.array(faces), process=True)


def build(p):
    L, W, A = p["body_length"], p["body_width"], p["antenna_length"]
    total = L + A
    c, e, wall = p["side_clearance"], p["end_clearance"], p["wall"]
    floor, lt = p["floor"], p["lid_thickness"]
    x0, x1 = -e-wall, total+e+wall
    y0, y1 = -W/2-c-wall, W/2+c+wall
    ix0, ix1, iy0, iy1 = -e, total+e, -W/2-c, W/2+c
    pcbz = floor+p["under_pcb_clearance"]
    pcbtop = pcbz+p["pcb_thickness_assumed"]
    H = pcbtop+p["chip_height_above_pcb"]+p["chip_headroom"]
    support_x = [L*0.22, L*0.72]

    outer = rounded_rect(x0, x1, y0, y1, 0, H, 3.0)
    cavity = rounded_rect(ix0, ix1, iy0, iy1, floor, H+1, 1.0)
    base = outer.cut(cavity)

    # Four small ledges bear on the PCB's outer 0.8 mm, not on the antenna.
    # The conservative underside space also accommodates unsurveyed underside parts.
    for x in support_x:
        for side in (-1, 1):
            if side == 1:
                ya, yb = W/2-0.8, iy1+0.15
            else:
                ya, yb = iy0-0.15, -W/2+0.8
            base = base.union(block(x-2.5, x+2.5, ya, yb, floor-0.1, pcbz))

    # One generous front mouth: no assumptions about individual USB centre lines.
    # It reaches the rim; the removable lid forms its roof.
    base = base.cut(block(x0-1, 0.35, iy0, iy1, floor+0.5, H+1))

    floor_vent_x = [18, 23, 28, 33, 48, 53]
    for x in floor_vent_x:
        base = base.cut(capsule(x, 0, -0.5, W-8, 2.4, floor+1))

    side_vent_x = [5.0, 22.0, 31.0, 49.0, 58.0]
    # Rounded horizontal vents at low and high levels on both long sides.
    for x in side_vent_x:
        for z in [floor+2.4, H-3.8]:
            slot = (cq.Workplane("XZ", origin=(x, y1+1, z))
                      .slot2D(6.2, 2.4, 0).extrude((y1-y0)+2))
            # Slot cuts both opposing walls. Positions avoid all four supports.
            base = base.cut(slot)

    foot_points = [(2.0, -W/2+2.0), (2.0, W/2-2.0),
                   (total-2.0, -W/2+2.0), (total-2.0, W/2-2.0)]
    for x, y in foot_points:
        seat = cq.Workplane("XY").center(x, y).circle(1.7).extrude(0.85)
        base = base.cut(seat)

    # Axial restraints stop the PCB moving when a USB cable is inserted/removed.
    # Front corner stops leave a continuous 25.6 mm central USB access opening.
    # Rear restraints act on the body shoulders, never on the 18.5 mm antenna.
    for side in (-1, 1):
        front_y = (W/2-1.2, iy1+0.15) if side == 1 else (iy0-0.15, -W/2+1.2)
        rear_y = (p["antenna_width"]/2+0.7, iy1+0.15) if side == 1 else (
            iy0-0.15, -p["antenna_width"]/2-0.7)
        base = base.union(block(-1.4, -0.2, *front_y, floor-0.1, pcbtop+0.5))
        base = base.union(block(L+0.2, L+1.8, *rear_y, floor-0.1, pcbtop+0.5))

    # Lid model is exterior face down on the print bed; all tabs point upwards.
    lid = rounded_rect(x0, x1, y0, y1, 0, lt, 3.0)
    g, rt, rd = p["lid_fit_gap"], p["lid_rim_thickness"], p["lid_rim_depth"]
    rim = rounded_rect(ix0+g, ix1-g, iy0+g, iy1-g, lt-0.1, lt+rd, 0.7)
    rim_inner = rounded_rect(ix0+g+rt, ix1-g-rt, iy0+g+rt, iy1-g-rt,
                             lt-0.3, lt+rd+1, 0.35)
    rim = rim.cut(rim_inner)
    # Remove front rim and first 5 mm of side rim for USB cable shoulders.
    rim = rim.cut(block(x0-1, 5.0, y0-1, y1+1, lt-0.2, lt+rd+1))
    lid = lid.union(rim)

    clamp_depth = H-(pcbtop+p["pcb_hold_down_clearance"])
    for x in support_x:
        for side in (-1, 1):
            if side == 1:
                ya, yb = W/2-0.65, iy1-g-0.15
            else:
                ya, yb = iy0+g+0.15, -W/2+0.65
            lid = lid.union(block(x-2.5, x+2.5, ya, yb, lt-0.1, lt+clamp_depth))

    # Four small, ramped friction lands. ~0.07 mm nominal interference.
    for x in [22.0, 49.0]:
        for side in (-1, 1):
            b = iy1-g
            yz = [(side*(b-0.2), lt+0.35),
                  (side*(b+0.32), lt+1.35),
                  (side*(b-0.2), lt+2.35)]
            land = cq.Workplane("YZ", origin=(x-2.5, 0, 0)).polyline(yz).close().extrude(5)
            lid = lid.union(land)

    lid_vent_x = [6, 18, 23, 28, 33, 48, 53, 58, 62]
    for x in lid_vent_x:
        lid = lid.cut(capsule(x, 0, -0.5, W-8, 2.4, lt+1))
    # Front finger notch; does not cut into the enclosure's rear antenna space.
    notch = cq.Workplane("XY", origin=(x0-0.1, 0, -0.5)).circle(2.4).extrude(lt+1)
    lid = lid.cut(notch)

    foot = cq.Workplane("XY").circle(p["foot_diameter"]/2).extrude(p["foot_height"])
    foot = foot.faces(">Z").workplane().circle(1.55).extrude(0.75)
    feet = cq.Compound.makeCompound([foot.val().translate(cq.Vector(dx, dy, 0))
                                    for dx, dy in [(0, 0), (10, 0), (0, 10), (10, 10)]])

    # Cheap outline coupon: checks only the PCB outline, not internal component height.
    gauge_outer = rounded_rect(x0, x1, y0, y1, 0, 1.2, 3.0)
    main_open = block(-0.3, L+0.3, -W/2-0.3, W/2+0.3, -1, 3)
    antenna_open = block(L-0.3, total+0.3, -p["antenna_width"]/2-0.3,
                         p["antenna_width"]/2+0.3, -1, 3)
    gauge = gauge_outer.cut(main_open.union(antenna_open))

    pcb = block(0, L, -W/2, W/2, pcbz, pcbtop)
    pcb = pcb.union(block(L-0.1, total, -p["antenna_width"]/2,
                           p["antenna_width"]/2, pcbz, pcbtop))
    chip = block(L-22, L-2, -9.25, 9.25, pcbtop, pcbtop+p["chip_height_above_pcb"])
    # USB proxies are only for visualisation; the common opening is the fit feature.
    shell_w = 8.6
    usb_y = (shell_w+p["usb_edge_gap_reference"])/2
    usb = [block(0, 7.0, yc-shell_w/2, yc+shell_w/2,
                 pcbz-3.6, pcbz+4.8) for yc in [-usb_y, usb_y]]

    lid_assembled = lid.rotate((0,0,0), (1,0,0), 180).translate((0,0,H+lt))
    assembled_feet = [foot.translate((x,y,-p["foot_height"]))
                      for x,y in foot_points]
    return {
        "base": base, "lid": lid, "feet": cq.Workplane("XY").newObject([feet]),
        "gauge": gauge, "pcb": pcb, "chip": chip, "usb": usb,
        "lid_assembled": lid_assembled, "assembled_feet": assembled_feet,
        "dimensions": {"length": x1-x0, "width": y1-y0,
                       "height_without_feet": H+lt,
                       "height_with_feet": H+lt+p["foot_height"],
                       "pcb_z_from_base_bottom": pcbz, "base_height": H},
        "foot_points": foot_points,
        "vent_open_area_mm2": {
            "lid": len(lid_vent_x)*(2.4*(W-8-2.4)+math.pi*1.2**2),
            "floor": len(floor_vent_x)*(2.4*(W-8-2.4)+math.pi*1.2**2),
            "sides": len(side_vent_x)*4*(2.4*(6.2-2.4)+math.pi*1.2**2),
        },
    }


def export(parts, p, out):
    out.mkdir(parents=True, exist_ok=True)
    report = {"dimensions_mm": parts["dimensions"], "parts": {},
              "nominal_vent_area_mm2": parts["vent_open_area_mm2"],
              "physical_fit_tested": False, "thermal_tested": False,
              "lid_fit_gap_mm": p["lid_fit_gap"]}
    for key, name, n in [("base", "01_base",1), ("lid","02_lid_original",1),
                          ("feet","03_feet_4x",4), ("gauge","00_fit_gauge",1)]:
        shape = parts[key]
        if not shape.val().isValid():
            raise RuntimeError(f"Invalid BREP: {name}")
        if len(shape.solids().vals()) != n:
            raise RuntimeError(f"Wrong connected-solid count: {name}")
        cq.exporters.export(shape, str(out/f"{name}.stl"), tolerance=0.035, angularTolerance=0.1)
        m = trimesh.load_mesh(out/f"{name}.stl")
        if not m.is_watertight or not m.is_winding_consistent or m.volume <= 0:
            raise RuntimeError(f"Invalid print mesh: {name}")
        report["parts"][name] = {"watertight": bool(m.is_watertight),
            "volume_mm3": round(m.volume,2), "bounds_mm": m.extents.round(3).tolist(),
            "connected_solids": n, "triangles": len(m.faces)}

    # Check assembled polymer parts have no volumetric collision.
    overlap = parts["base"].intersect(parts["lid_assembled"]).val().Volume()
    board_overlap = parts["base"].intersect(parts["pcb"]).val().Volume()
    lid_board_overlap = parts["lid_assembled"].intersect(parts["pcb"]).val().Volume()
    feet_overlap = sum(parts["base"].intersect(f).val().Volume()
                       for f in parts["assembled_feet"])
    component_overlap = sum(parts["base"].intersect(s).val().Volume()
                            + parts["lid_assembled"].intersect(s).val().Volume()
                            for s in [parts["chip"], *parts["usb"]])
    # The small intentional lid interference is isolated in the four friction lands.
    report["assembled_interference_mm3"] = {
        "base_lid_friction_lands": round(overlap,5),
        "base_pcb_proxy": round(board_overlap,5),
        "lid_pcb_proxy": round(lid_board_overlap,5),
        "feet_base": round(feet_overlap,5),
        "illustrative_components_case": round(component_overlap,5)}
    if max(board_overlap, lid_board_overlap, feet_overlap, component_overlap) > 0.01:
        raise RuntimeError("Board proxy collision")

    assembly = cq.Assembly(name="Case_ESP32_S3")
    assembly.add(parts["base"], name="Base", color=cq.Color(0.12,0.23,0.29))
    assembly.add(parts["lid_assembled"], name="Lid",color=cq.Color(0.15,0.65,0.66))
    for i, f in enumerate(parts["assembled_feet"]):
        assembly.add(f, name=f"Foot_{i+1}", color=cq.Color(0.13,0.16,0.18))
    assembly.export(str(out/"case_assembled.step"))
    step=cq.importers.importStep(str(out/"case_assembled.step"))
    sb=step.val().BoundingBox()
    step_extent=[sb.xlen,sb.ylen,sb.zlen]
    expected=[parts["dimensions"]["length"],parts["dimensions"]["width"],
              parts["dimensions"]["height_with_feet"]]
    if not step.val().isValid() or len(step.solids().vals()) != 6:
        raise RuntimeError("Invalid STEP assembly")
    if any(abs(a-b)>1e-5 for a,b in zip(step_extent,expected)):
        raise RuntimeError("Wrong STEP assembly extents")
    report["STEP_roundtrip"]={"valid": True, "solids": 6,
                              "extents_mm": [round(x,3) for x in step_extent]}
    (out/"parameters.json").write_text(json.dumps(p, indent=2),encoding="utf-8")
    (out/"geometry_checks.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    return report


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--config", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args=parser.parse_args()
    p=DEFAULTS.copy()
    if args.config:
        p.update(json.loads(args.config.read_text(encoding="utf-8")))
    parts=build(p)
    report=export(parts,p,args.out)
    print(json.dumps(report,indent=2))


if __name__ == "__main__":
    main()
