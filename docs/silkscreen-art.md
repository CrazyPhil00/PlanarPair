# Silkscreen artwork

See also pcb-v1.24-order.md (designator silkscreen) and dfm-review-v1.23-ledfix.md.

## Top side: vibration-mode contour pattern (current)

Status 16.11.2026. Source: the user's `PlanarDriverV1.23_battery_ledfix.eprj2` (edits up to 16.11 17:33). Delivered: `PlanarDriverV1.23_battery_ledfix_topsilk.eprj2` (one new history entry on PCB1, 238 POLY records on top silkscreen layer 3, nothing else changed, bottom side empty again) and `PlanarPair_top_silk_pattern.dxf`. Not opened in EasyEDA yet.

### Decision
- The user rejected the bottom-side dot-matrix dial (below) as too close to the Nothing look and asked for something unique on the top layer, plus a DXF.
- Chosen: contour lines of a Chladni plate mode (the pattern of a vibrating plate, i.e. the planar diaphragm), drawn across the whole board and broken wherever parts, pads or existing silk are.

### Geometry
- Field: f = cos(3πx′)·cos(5πy′) − cos(5πx′)·cos(3πy′), with x′, y′ running 0…1 across the board's bounding box (2519.6 × 3267.8 mil).
- Contour levels every 0.2 from −1.8 to +1.8. Lines 6 mil wide, fragments under 45 mil dropped. 238 polylines, 1.1 m total.
- Worst-case centre spacing between neighbouring levels is about 16 mil (gradient bound); typical spacing is 40–80 mil.

### Checks (re-decoded file)
- ≥ 8 mil to top pads, ≥ 12 mil to holes and the cutout, ≥ 14 mil to the board edge, ≥ 12 mil to existing top silk (designators, footprint outlines, user strings, logo).
- No lines inside component bodies (convex hull of each part's pads).
- All other documents and all old PCB records identical after replay.

### DXF
- Millimetres, origin = board centre, top view. Layer `TOP_SILK_ART`: 238 LWPOLYLINEs (const width 0.1524 mm). Layer `BOARD_OUTLINE_REF`: outline and battery cutout, for alignment only.

### Limits
- Q1, U4, U5, F2, PLED1, PLED3 and USB1 footprints are not stored in the project file (library references only). They are covered by keepouts (circle r 110 mil; USB1 430 × 360 mil), not real pads.
- Text extents of existing strings and designators use the text-box model from pcb-v1.24-order.md; non-default fonts are estimated at 0.62 × font size per character.

## Bottom side: dot-matrix frequency dial (rejected 16.11.2026)

`PlanarDriverV1.23_battery_ledfix_silk.eprj2`: 1069 FILL dots and 103 POLY lines on bottom silk (layer 4): log frequency dial 20 Hz–20 kHz inside the LED ring, dot numerals between the LEDs, bezel words, "PLANAR / PAIR" title. Not carried into the top-side file.

## Notes for future scripts
- Bottom-view art: design in view coordinates (u = −x, v = y) and map back; no mirror flag needed for geometry.
- Silk line: `POLY`, layerId 3 or 4, `path [x, y, "L", …]`, polyType NORMAL. Silk dot: `FILL`, `path [["CIRCLE", x, y, r]]`, width 0.2.
- New entry: project_history row (parent = previous uuid, new 16-byte key), history_data row (uuid = nonce), project_structures row with the DOCHEAD ticket, branches.history_uuid for `main`.
- A sparse single-level (nodal lines only) Chladni figure looks like scratches on this dense board; many levels are needed for the pattern to read.
