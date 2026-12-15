# Headband, sliders and yokes (mechanical plan)

Status 05.11.2026: concept → CAD v1 → CAD v2 (real DriverV3 cup) → CAD v2.1 (head width 160 mm, softer crown, Ø1.5 wire) → CAD v2.2 (hidden swivel) → **v2.3: TPU 95A leaf-spring cushion** replaces the foam. Latest package: `headband_cad_v2_3.zip`. Newer sections override older ones. Nothing printed yet.

## TPU 95A cushion (v2.3, 05.11.2026)
`cushion_tpu.py` → `cushion_tpu.step`, `cushion_tpu_print.stl`, `cushion_tpu_coupon_print.stl` (3-row test piece).
- Prints flat: 141 × 27 × 10 mm (liner arc × width), ~7 g. Base skin 0.8 (liner side), **52 single-line V leaf springs** (13 rows × 4 across, 3 mm wide, legs 40° from vertical, apex offset 3.5 mm, spring height 8.4), **13 separate head-side tiles** 8.4 × 27 × 0.8 with 1.6 mm gaps (head side must shorten ~11 mm when bent into the arch).
- Springs alternate direction in a checkerboard so each tile sinks straight down (no shear).
- Modelled for slicer line width 0.5 → true sloped wall 0.38 mm. Estimate with E = 26 MPa: 32 mN/mm per spring, 0.13 N/mm per tile, **~1.7 N/mm whole cushion** (≈ softer than memory foam; ~2.4 mm sink at 4 N), bottoms out at 8.4 mm.
- Tuning: TPU stiffness varies by brand → print the coupon first; softer `ANGLE` 42 / `TAB_B` 2.5, firmer `ANGLE` 36 / `TAB_B` 3.5.
- Slicer: Arachne (Orca/Prusa) or Cura "Print Thin Walls", 0.4 nozzle, line width 0.5, layer 0.2, 1 wall, 4 top/bottom, 0 % infill, no supports, 20–30 mm/s, low/no retraction, bridging fan (tile undersides bridge ~4 mm), dry filament.
- Goes inside the same sewn cover/pillow; hook-and-loop or glue on the base.

## CAD v2.2 (04.11.2026): hidden swivel
The user disliked the round knuckle (looked like a spool between tongue and yoke).
- **Yoke crest:** the halo top rises 7 mm into a lofted crest (9 mm wide like the yoke, 16 mm long at the top, flaring along the ring; base buried in the ring so there is no lip).
- **Tongue** runs straight down into the crest top (horizontal end face, 0.5 mm gap for a PTFE/TPU washer 6.4 × 12 × 0.5).
- **Swivel pin** Ø6 on the tongue end turns in a Ø6.3 bore inside the crest; M3 × 8 button head comes up from inside the ring (flush recess) into a Ø2.6 hole in the pin (thread-forming). 2 mm floor under the pin. Swivel ±20° checked free.
- Band geometry: arc R 124.1, centre 18.9 above ear level; wire ~139 mm + hooks, Ø1.5 bent to R ≈ 78; clamp 3 N at 160 mm, 1.9 / 4.1 N at 145 / 175 mm head; relaxed ~121 mm. All interference checks pass. Tongue print: flat, support under the pin only.

## CAD v2.1 (02.11.2026)
CadQuery `headband.py` / `build.py` / `spring_calc.py`, STEP for Fusion 360, print STLs, 1:1 wire template, cushion pattern, README, `cup_ref/` = cup shell + pad extracted from `DriverV3 (Baugruppe).step`.
- **Head:** width 160 mm (user measured, pad face to pad face); ear canal → top of head still assumed 130 mm (not measured yet).
- **The CAD shows the worn state** (pads 160 mm apart). Off the head it relaxes to ~121 mm with Ø1.5 wires (~131 mm with Ø1.8), because the shell is printed in the worn shape and holds partly open. The wires are bent tighter than the groove (R ≈ 78 vs ~125) and pull the band closed.
- **Real cup:** ellipse 74 (front/back) × 93 mm, 21.7 mm deep; Bose pad face 24.5 mm in front of the rim; 8 × M1.6 perimeter screws incl. two at the side at z = 0 → **pivots at z = +7 mm**.
- **Yoke = elliptical halo** around the cup outline: 3.5 mm gap, 5 mm thick at the sides, 7 mm at the top, 9 mm wide, Ø12 pivot hubs. Pivot at cup mid-depth (10.85 mm behind the rim) → pad face → pivot 35.35 mm.
- **Band:** circular arc, tapered 30 → 21 mm wide, rounded section. **Crown only 3.8 mm deep** (just enough for the wire). Slider housings 17 mm deep, plunger inside, mouth edges filleted.
- **Slider:** curved tongue 14 × 4, 28 mm travel / 8 clicks / 4 mm; M4 ball plunger tapped from the head side; Ø2 × 14 stop pin. Cup moves ±13 mm in height, yoke tilts ±6.5°.
- **Cup needs:** Ø8 boss with M3 insert on front and back at z = +7, mid-depth, standing to 3.0 mm from the wall (+0.5 washer). 3.5 mm free around the upper cup outline.
- **Checks:** no interference with cup, pad, bosses at shortest/mid/longest slider; min gaps yoke–cup 2.9, yoke–pad 3.9, yoke–boss 0.5 (washer).
- **Wire length history (user was annoyed by it):** first estimate ~400 mm (assumed a full semicircle before any design), v1 236 mm (wire through the sleeves), v2+ ~139 mm (only the crown flexes; housings are rigid). The 400 mm rods still work (2–3 wires per rod).

| Wires | Bend wire to | Clamp at 160 mm | Relaxed gap | Clamp at 145 / 175 mm | Stress at 200 mm gap |
|---|---|---|---|---|---|
| **2 × Ø1.5 (recommended)** | R ≈ 78 | 3 N | ~121 mm | 1.9 / 4.1 N | ~520 MPa |
| 2 × Ø1.8 | R ≈ 97 | 3 N | ~131 mm | 1.4 / 4.6 N | ~520 MPa |

- Not modelled yet: tilt stops, swivel end stops, fold detent, decorative details. Option for later: print the shell in a more closed shape for a ~110 mm relaxed gap.

## Inputs
- Nothing electrical crosses the band: each ear has its own board + battery, the listener ear gets the Auracast broadcast. → headband is pure mechanics.
- Head size ranges for reference: head breadth means ~151–158 mm, range roughly 130–179 mm; bitragion coronal arc means ~354–364 mm (Chinese adult surveys).
- Clamp target ~2.5–3.5 N at the user's head width (vendor guidance for light headphones 1.5–2.5 N; planar cups are heavier).

## Concept
Printed arch shell around **two hidden spring-steel wires**, sewn cushion underneath, **curved sliding tongues with ball detents**, **yokes** with tilt pivot and swivel. Steel sets the clamp; printed plastic alone creeps and PLA softens around 55–60 °C. Round wire: easy to buy, cut and hook (no drilling), stainless avoids rust.

Wire forming: springback is touchy; use the 1:1 template, bend in small steps around a pipe, bend hooks last. Bend-test wire on arrival (must spring back). Purchase options looked at: RowGlow 304 "spring" rods (sizes 1.5 × 400 / 2 × 400), BBYPP assortment (several sizes incl. 1.4, 1.8, 2.0 mm, 40 cm).

## Hardware (v2.2+)
- 2 × spring wire Ø1.5 (or Ø1.8), ~139 mm + hooks
- 2 × M4 ball spring plunger, 2 × stop pin Ø2 × 14 mm
- Brass tube 4 mm OD: 4 × 5.2 mm (pivot hubs)
- M3 heat-set inserts ×4 (cup bosses), M3 × 10 button head ×4, M3 washers ×4
- Swivel: 2 × M3 × 8 button head (thread-forming into the pin), 2 × washer 6.4 × 12 × 0.5 (PTFE or TPU), silicone grease
- 3 × M2 × 4 self-tapping (liner)

## TPU uses (discussed 02.11.2026)
Good for: the cushion (now the v2.3 leaf-spring lattice), pivot/swivel washers, bumpers/stops, soft-touch inlays. Not for shell, yokes, tongues (creep).

## Soft goods / cushion cover (sewing)
- Core: TPU leaf-spring cushion (v2.3) or a flat ~141 × 28 × 10 mm memory foam piece; both bend into the arch when mounted.
- Cover options: (a) simple wrap, no sewing; (b) boxed cover (pattern `cushion_pattern_A4.pdf`: head-side panel shorter than the core because it is on the inside of the curve); (c) user's preference: fully sewn closed pillow (two panels or panel + boxing strip, ladder stitch to close), attached to the liner with hook-and-loop so it is removable. Make the pillow ~2 mm smaller than the core.
- Materials: PU / protein leather 0.8–1.0 mm with knit backing, or any fabric; polyester thread.
- Machine: Teflon/roller or walking foot, leather or microtex 90/14, stitch 3–3.5 mm, clips instead of pins.

## Yoke / pivots / radio
- Pivot = M3 screw through a brass tube in the yoke hub into the insert in the cup boss; washer between.
- Swivel (v2.2) = Ø6 pin on the tongue end in a Ø6.3 bore in the yoke crest, M3 screw from inside the ring.
- Radio: IF310 antenna end of the board toward the cup top; keep screws/steel ≥ ~15 mm from it; no carbon fibre near the cups. Check ear-to-ear link with the band fitted.

## Casting option (discussed 02.11.2026)
Yokes and tongues are good candidates for silicone-mould casting from printed masters (PU or glass-filled epoxy). Shell optional. Cast inserts/tubes in place.

## Clean look
One fillet radius family, no visible screws, matte filament, 0.12 mm layers on visible parts, seam on hidden edges; optional sanding + primer + satin/soft-touch paint; one accent colour.

## Build order
1. Measure ear canal → top of head → `HEAD_TOP`, re-export if it differs from 130 mm.
2. Add the pivot bosses to the cup in Fusion.
3. PLA fit mockup with the real cups (pads seating, tilt, travel, swivel). Print the TPU cushion coupon and tune.
4. Form wires, print final parts, clamp check with a luggage scale at 160 mm pad gap (~300 g ≈ 3 N); re-bend wires, never the plastic.
5. Print the TPU cushion, sew the cover, finish, wear a week, re-check clamp and the ear-to-ear link.

## Alternatives considered
All-printed band (mockup only), suspension strap (AKG/HiFiMan style), leather-wrapped steel band (Momentum style).

## Sources
- Bose QC35 pad size listings: mediamarkt.be / walmart.com replacement pad pages
- Clamp force guidance (vendor): https://avantree.com/blogs/knowledge/how-to-make-headphones-more-comfortable-to-wear
- Head dimensions: https://pmc.ncbi.nlm.nih.gov/articles/PMC3897424/table/pone-0085299-t002 , https://proc.3dbody.tech/papers/A2012/a12101_07ball.pdf
