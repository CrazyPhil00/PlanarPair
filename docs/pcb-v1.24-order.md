# PCB V1.24: order-ready pass

See also pcb-routing.md (V1.21 passes) and battery-cutout.md (V1.23). This is the current board state; the "V1.21 final" section in pcb-routing.md was never carried into V1.22/V1.23 and is superseded by this pass.

## ORDERED 18.11.2026: 10 boards (42 €)
- Ordered file: `PlanarDriverV1.24_BESTELLT_18_11_2026.eprj2` (uploaded by the user 18.11.2026). Last history entry #408, 18.11.2026 10:13.
- The ordered file is **not** the same as the V1.24 delivery below. The user made about 75 more history entries on their own between 15.11 and 18.11.2026 (#334–#408). The DRC run on 16.11 (0 errors) came before the edits made on 17.11 and 18.11. The copper and BOM checks below cover the 09.11 delivery only. They have not been repeated on the ordered file.
- Do next: order the IF310 modules (not in the assembly BOM) and the through-hole parts BAT, H1 and NTC. Check footprints 1:1 when the parts arrive. Bring-up: current-limited bench supply first, check +1V8 and +5V, then the battery, then flash over H1. Watch for solder wicking at the U7 thermal vias.

---

Status 09.11.2026. Source: `PlanarDriverV1.23_battery.eprj2` (unchanged since delivery). Delivered: `PlanarDriverV1.24_order.eprj2` (one new history entry, 549 records: PCB 144, schematic pages 405), `PlanarDriverV1.24_BOM_JLCPCB.xlsx`, silkscreen previews. Pours must be rebuilt in EasyEDA with Shift+B: the stored pour fills were emptied on purpose so no stale fill can be exported.

## Copper
- **eLPO_IN:** via (−306, −531) and three bottom tracks renamed ELPO_IN → eLPO_IN. U1.16 now reaches the IF310 sleep-clock divider.
- **R26.1 (+1V8):** L3 16 mil track extended (723.25, 1066.12) → (731.25, 1074.12) → via (731.25, 1108.12).
- **U1.47 (VSS):** its top stub ended in a top-pour island with no via (the old via was removed when BT_REG_ON was routed on the bottom at y 312.5). New GND via at (−742, 291), 6.5 mil clear of that track.
- **R15.2:** 10 mil stub + GND via at (−350, 410).
- **IF310 antenna:** `IF310_ANTENNA_KEEPOUT` PROHIBIT regions (prohibitType COPPER, same style as the user's top region) on layers 1, 15, 16, shaped like the U3 footprint keepout. +5V L3 32 mil track rerouted around the east side: (−500, −1227.57) → (−383, −1227.57) → (−345, −1189.57) → (−345, −960) → (−500, −805) → (−500, −593.75). Bottom layer unchanged (LED_CH14–16 still clip the SW strip).

## Checks (re-decoded file, pours recomputed)
- 99 nets, all fully connected, 0 shorts, no dangling copper.
- No new clearance pairs; smallest track-to-track gap 4.016 mil (rule 4.0157), nothing closer than 10 mil to the edge or cutout.
- No copper or pour inside the antenna keepout on top, L2, L3.
- EasyEDA DRC after Shift+B: run by the user 16.11.2026, 0 errors.

## Silkscreen
- All 119 designators visible. 71 of the user's placements kept; 48 re-placed (21 were hidden: LEDs, R37/R39/R40; 3 were parked off-board: SAI1_*; the rest sat on pads, on outlines or on each other).
- New labels: H1 pin names (1V8 / DIO / CLK / RST / GND), "+" / "-" beside the BAT pins (pin 1 = +), SPK+ / SPK-, "PlanarDriver V1.24".
- Sizes: 45/6 for most; 40 or 36 for long test-point names. Stroke is 6 mil everywhere.
- Left as is: the IF310 footprint outline is 4 mil wide (footprint document, not edited).

## BOM
- The generic 0805 devices (NM0805B104K101CDDN, SCR0805F10K) carried one LCSC number for every value. Each instance now has its own Supplier Part / Manufacturer Part in the schematic ATTRs and in the PCB COMPONENT attrs (both, so "Update PCB" keeps them).
- Caps: 100nF C49678, 1uF C28323, 10uF C15850, 22uF C45783, 18pF C1797, 8.2pF C1840.
- Resistors (UNI-ROYAL 0805 1 %): 0Ω C17477, 1k C17513, 5.1k C27834, 10k C17414, 16.2k C17481, 36.5k C35928, 47k C17713, 100k C149504, 680k C17797, 1M C17514.
- Part numbers checked against lcsc.com / jlcpcb.com on 09.11.2026 (value, package, number); stock not checked. Other parts keep the numbers already in the project.
- Not in the assembly BOM: U3 (IF310, no LCSC part), BAT / H1 / NTC (through-hole), R15 and R43 (DNP by design).

## Order decision (16.11.2026)
- Options: 5 boards 36€ or 10 boards 42€. Recommendation: 10 (extra 5 cost 6€; reorder ≈ 30€ + 1–2 weeks). **Chosen: 10.**
- Rough risk estimate for an unfixable fault: ~10–20% before checks; below ~10% with DRC clean + footprints checked 1:1. Main remaining risk: footprints (IF310, STM32, U7, connectors).

## Still open
- Schematic and PCB designators differ for BAT/CN1, BTN/U9, CHRG/PLED3, NTC/R34, CTS/RTS/RX/TX (as of 09.11; may have changed in the user's 15.–18.11 edits).
- No mounting holes. U7 thermal vias sit in the pad (order filled vias or accept wicking).
- Footprints not checked against physical parts.

## Notes for future scripts
- **Designator text model, measured on EasyEDA's own PCB thumbnail** (`project_images`, WebP, bottom view, 0.394 px/mil): origin LEFT_BOTTOM; glyph box is u ∈ [0, 0.65·S·(n−1) + 0.55·S], v ∈ [0.16·S, 0.87·S] above the origin (S = fontSize). Top layer: rotate CCW by `angle`. Bottom layer: rotate, then mirror X, so text runs toward −x at angle 0.
- PCB COMPONENT `attrs` holds only per-instance overrides (Value, Supplier Part, …); everything else comes from the DEVICE doc.
- STRING record (PCB): partitionId, groupId, layerId, x, y, text, fontFamily, fontSize, strokeWidth, bold, italic, origin, angle, reverse, expansion, mirror, locked, zIndex.
- Multi-document history entry: one EDIT_HEAD, then per document a DOCHEAD (ticket after all record tickets) followed by its records; `project_structures` gets a new row with the last ticket and updated version/updateTime for each touched pcb / sheet / schematic.
- PROHIBIT regions with prohibitType ["COPPER"] do keep pours out (the stored top pour is empty inside the user's region).
- History table in the ordered file: `project_history_f00a233153fe4c7d8363c5e45498081d`; `history_data.dataStr` is encoded and has to be decoded before checking.
