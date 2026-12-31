# Ventilated ESP32-S3 enclosure — V4

Print the complete set from `stl/`:

| File | Quantity | Description |
| --- | --- | --- |
| `base.stl` | 1 | Matching base, with side vents and USB openings. |
| `lid_v4.stl` | 1 | Full latest V4 lid, larger snap teeth and a slightly wider friction skirt. |
| `feet_4x.stl` | 1 file | Four separate feet already arranged together. |

The V4 lid is the full part, not a fit test. It has 2.4 mm flexure beams, 1.6 mm nominal latch engagement, and small friction lands. The design uses the measured base inner width of 29.2 mm and vent upper edge 2.8 mm below the rim.

## Board dimensions

All dimensions are millimetres. This case was drawn for a 57 × 28 PCB, excluding a 6.2 mm antenna extension that is 18.5 mm wide. USB connectors are flush with the PCB end; the measured gap between them is 2.8 mm. Maximum USB-to-lowest-board span is 8.4 mm, with no soldered pin headers. Chip height above the PCB is 4.7 mm. Component proxy dimensions include assumptions; check your actual board before printing. Different boards sold as N16R8 may not fit.

## Suggested printing

- PLA Tough+ or a similarly suitable material; dimensions were adjusted for this material after earlier PLA lids had little retention.
- 0.20 mm layers, at least three walls, with the supplied flat outer face of the lid on the build plate.
- Enable supports as needed under latch teeth. Inspect the slicer preview and remove supports carefully without forcing the flexures.
- Keep ventilation slots open. Fit the board without stressing its antenna or USB connectors, then fit the lid evenly. The feet raise the base for airflow.

Mesh validity and CAD interference checks are provided, but physical latch retention and temperatures are **not certified**. Printer tolerances and PLA creep can affect fit. Do not bend cold PLA latches excessively. Ventilation is passive; do not enclose the case in insulation or place it against a hot surface.

## Editable model

`cad/lid_v4.py` builds the V4 lid and matching assembly, importing the parametric `build_esp32_case.py`. Run from the repository root:

```powershell
py -m pip install cadquery trimesh numpy
py case/cad/lid_v4.py --out build/case
```

Use the V4 entry point to regenerate the complete current set; the base builder also contains the original lid for design history. The supplied STL files are the actual latest print assets. `SHA256SUMS.txt` identifies them.
