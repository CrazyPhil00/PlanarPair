# JLCDFM review of V1.23_battery_ledfix (pre-order)

See also pcb-v1.24-order.md, pcb-routing.md and mounting-holes.md.

Status 16.11.2026. Source: the user's `PlanarDriverV1.23_battery_ledfix.eprj2` with their own edits up to 16.11 13:59 (pours rebuilt by EasyEDA in that last entry) and the JLCDFM PCB report generated from its Gerbers. No file was changed in this pass.

**Branch note:** the user kept working on the V1.23 branch. `PlanarDriverV1.24_order.eprj2` was not carried over, so the V1.24 silkscreen pass, the per-value LCSC numbers and the L2/L3 antenna keepouts are not in this file. The user re-did the copper fixes by hand (R26.1, U1.47, R15.2 are connected).

## Board check (decoded file, real EasyEDA pours)
- All nets are one connected piece. 0 shorts. Smallest different-net gap on any layer ≥ 3.9 mil.
- **eLPO_IN:** via (−306, −531) and three bottom tracks are still named `ELPO_IN`. The copper is physically continuous (U1.16 to the IF310 divider), so the board works; EasyEDA DRC shows it as an error pair until renamed.
- **Antenna:** the only keepout is the top-layer PROHIBIT region (x −769…−369, y −1208…−1011). L3 is 98 % covered there by the +5V pour (POUR7). L2 is 5 % covered, top 0 %. Bottom: LED_CH14–16 arcs clip the SW strip (accepted earlier).
  - Subtracting the keepout + 14 mil from POUR7 leaves the +5V pour in one piece touching all its vias, so copying the region to L3 (and L2) and pressing Shift+B is enough; no re-route needed.
- Dead-end +5V via at (1043.8, −47.6): touches L3 only. Harmless.
- Floating GND pour islands: two on top (POUR3), one on L2 (L2_GND_2).
- BOM: the generic 0805 parts have an empty `Supplier Part` override in this file (matters only for JLC assembly).

## DFM report items, traced to the board
| Report item | What it is | Verdict |
|---|---|---|
| Pad spacing 0.1 mm (51 danger), soldermask bridge 0.1 mm (50 danger), mask opening with multiple segments (50) | IF310 pads: 0.4 mm pads at 0.5 mm pitch, mask expansion 0 in the footprint | Footprint as designed; mask dams between the pads are at JLC's limit |
| Via to pad 0.06 mm (2 danger) | Same-net: +VBAT via (1048, 231) at Q1.2; GND via (0, −1253) overlapping D1.2 | OK |
| Solder mask opening exposing trace 0.03 mm (2 danger) | Same-net tented vias next to their own pad: GND via (−405, −263) at R6.1, $3N18 via (727, −557) at R2.1 | OK |
| Slot width 0.6 mm (4 danger) | USB1 shell slots 0.6 × 1.2 and 0.6 × 1.5 mm, plated | Within JLC limits (min plated slot 0.5 mm, length ≥ 2 × width); 0.6 × 1.2 is exactly 2× |
| tht to smd 1.58 mm (5 danger) | Through-hole pad to SMD pad distance | Only relevant for wave soldering |
| Trace spacing 0.1 mm (86 warn), pad to line 0.15 mm | 4 mil gaps in the LED bundle, I2C, USB CC | OK for JLC 4-layer (min 3.5 mil) |
| Via in pad (26 warn) | U8 EP 3×3 and U7 EP 2×2 thermal vias | Accepted (some solder wicking) |
| Silkscreen to pad / hole (100 each), line width 0.1 mm (4 danger, 88 warn) | Labels on pads; 4 mil strokes (IF310 outline, RX/TX/RTS/CTS strings) | Cosmetic; JLC clips silk on pads, strokes under 6 mil may print faint |
| Missing PTH (1), PTH without pad (8), unconnected via (2) | Back-to-back SMD pads; NPTH locating holes; the dead-end +5V via | OK |

## Final-version check (user's edits 13:59 → 21:03, 16.11.2026)
User calls this the final version; user reports EasyEDA DRC 0 errors. No file was changed in this pass.
- **Antenna keepout** is now one Multi-Layer (12) COPPER region (was top only). Stored pours: 0 % inside it on every layer. Still inside it as tracks (unchanged, not flagged by DRC): bottom LED_CH14–16 arcs, two short bottom $3N17 / $3N18 segments, one top GND stub + GND via at the region's east edge (≈ −372, −1168).
- **Mounting holes:** two Multi-Layer FILL circles, Ø 2.0 mm, at (−681.25, 968.76) and (738.66, −1032.87) (proposal #1 shifted ~0.5 mm, #3 as proposed; proposal was Ø 1.8 mm). Pours keep 13.6 mil. Hole 1: nearest track/via edge 1.27 mm (+3V3). Hole 3: +3V3 L3 track 0.30 mm from the hole edge, LED_CH18 bottom arc 0.62 mm (an M1.6 head reaches ~0.6 mm past the hole edge).
- **Power tracks widened:** $3N55 and $3N56 6 → 24 mil, $3N21 6 → 10 mil, +5V and +VBAT stubs at the charger 16 → 24 mil, new 24 mil +5V top stub to (1043.75, −47.56). $3N70 re-routed slightly, GND stub + via near (−974, −5) moved.
- **Removed:** GND via (637.5, 825), after the last pour rebuild (17:33) → press Shift+B once more before exporting Gerbers.
- **Silkscreen:** designators hidden for CN1, PLED1, PLED3, R34, R43, H1; new labels PWR, CHRG, NTC, BAT (Bahnschrift 50), PRG, 3V3 (stroke 4 mil). Several designators nudged. 105 silk art polylines at 0.1 mm.
- **Top solder-mask art:** 426 polylines on layer 5, 0.1 mm wide, exposing 26.7 mm² of top GND pour (POUR3); none inside the antenna keepout. One art stroke near (−868, 442) mil = (−22.0, 11.2) mm grazes the SAI1_SD_A track (≈ 0.4 mil² sliver).
- 0.1 mm silk and mask-opening lines are under JLC's 0.15 mm guideline: art may come out faint or broken. Cosmetic.
- Not changed: `ELPO_IN` name, empty per-value Supplier Parts in the BOM.
- A second board (Board2 / PCB2, scratch) exists in the project: export PCB1 only.

## Notes for future scripts
- **History replay:** key records by `id` alone, not (type, id). EasyEDA reuses the id when a POLY is converted to a POUR; keeping both leaves a ghost 10 mil +5V outline on the top layer.
- **pourFill entries with `fill: false`** are thermal spokes: polylines with strokeWidth 1 (= 10 mil after the ×10 scale). Without them the IF310 GND pads (G1–G4, 61–78) look unconnected.
- Bottom-side footprint transform confirmed: mirror local y, then rotate by the component angle.
- Per-pad mask expansion is in the footprint PAD (`topSolderExpansion`); null means the rule value (2 mil). Vias are tented (rule −1000).
- ARC records use `angle` (sweep, degrees) with startX/Y, endX/Y. Layer ids: 1 top, 2 bottom, 3 top silk, 5 top mask, 11 outline-type, 12 multi-layer, 15 L2, 16 L3.
