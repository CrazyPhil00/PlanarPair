# Mounting holes for M1.6 (proposal)

See also dfm-review-v1.23-ledfix.md. Status 16.11.2026: proposal only, nothing placed in the file yet. Checked on the user's `PlanarDriverV1.23_battery_ledfix.eprj2` (edits up to 16.11 13:59).

Coordinates are the file's own (origin = board centre, x right, y up, seen from the top side).

| # | mm | mil | Where | Nearest part / copper |
|---|---|---|---|---|
| 1 | (−17.0, +25.0) | (−669, 984) | upper left, left of U4 / L2 | part 3.5 mm, copper 2.5 mm |
| 2 | (+25.4, −8.2) | (1000, −323) | right side, next to R9 / R10 | part 2.4 mm, copper 2.3 mm |
| 3 | (+18.8, −26.2) | (740, −1031) | right of the cutout's bottom corner, next to PLED1 | part ~2.0 mm, cutout edge 3.6 mm |
| 4 (optional) | (−16.0, +13.1) | (−630, 516) | between SWD header and C4 | part 2.3 mm, copper 2.2 mm |

Other free spots: (−10.7, +30.9), (−4.8, +33.7), (−3.3, +3.5).

- Distances are from the hole centre to the nearest pad of a part and to the nearest track/via/pad on any layer (pours excluded).
- Hole: 1.8 mm non-plated. M1.6 heads are 3.0–3.2 mm, so every spot has room for the head and a ~4 mm boss.
- Simulated the holes with 14 mil pour clearance: no pour connection breaks (GND, +5V, +VBAT, +1V8 stay one piece each). Shift+B after placing.
- **No free spot in the lower-left third** (MCU, IF310, USB-C) without re-routing. A metal screw there would also sit near the antenna. Plan a plastic ledge or post in the cup for that side, and a stop behind the USB-C connector.
- Search criteria: ≥ 1.6 mm to outer-layer copper, ≥ 1.25 mm to inner-layer copper, ≥ 1.7 mm to parts on either side, ≥ 1.9 mm to board edge and cutout.

## Effect on the L3 +5V pour (user's question, 16.11)
- **5 V path:** USB vias at (−12, −31.5) → strip under the battery cutout → up the right side → charger vias at (25.4 / 26.5, −1.2) and (23.0, 2.9). No path around the north of the cutout. The strip's narrowest section is at x ≈ 5 mm: 1.97 mm of copper in total, widest single channel 1.0 mm (vias pinch it). Charge current is 0.54 A with ISET 1 kΩ.
- **Hole 3** sits where that strip turns north. At the first spot (17.8, −26.5) it cut the passage's widest channel from 1.74 to 0.97 mm; at (18.8, −26.2) it stays 1.74 mm. Position changed for that reason.
- **Hole 4** sits in a 3.3 mm wide +5V strip between the +1V8 pour and the L3 +3V3 track; hole plus clearance takes ~2.5 mm of it. The strip is a dead end: it stops at the horizontal +3V3 track at y ≈ 6.7 mm, slitting it cuts off only 15 mm² with no +5V via or pad, and there is no +5V via or pad anywhere at x < 0, y > 5 mm. No current flows there.
