# Battery cutout tolerance (PCB V1.23)

See also pcb-routing.md (V1.21 routing passes this builds on).

Status 08.11.2026. Source: the user's `PlanarDriverV1.22_power.eprj2`. Delivered file: `PlanarDriverV1.23_battery.eprj2`, one new history entry (117 records: 89 LINE, 19 ARC, 6 VIA, 1 FILL, 2 ATTR; 3 lines deleted). Press Shift+B in EasyEDA to rebuild the pours.

### Decision
- The cutout was drawn at exactly the battery size (15.0 × 60.0 mm). The board has copper right up to it on all four sides.
- The user chose the ~+0.7 mm option over the full +1.0 mm (which would need the LED bundle corner, the C17/C18 area and the BTN/3V3 lanes re-routed).
- **New cutout: 15.7 × 60.7 mm**, 1.0 mm (39.37 mil) corner radius. EasyEDA record: `["R", -18.9663, 1268.0103, 618.1112, 2389.7647, 0, 39.3701]`.
- Growth per side (mil): W 19.36, E 8.2, N 2.4, S 25.16. The battery sits ~0.14 mm west and ~0.29 mm south of the old centre.
- Limits: N is held by LED_CH16 (12.6 mil clear before); E by LED_CH7 vs the LED5.1 pad and the +VBAT via at LED5; W by SDA vs C17/C18 and the SD_MODE via.

### Copper changes
- **West, top:** GLYPH_EN / SCL / SDA verticals −13.72 mil (to x −32.47 / −44.97 / −57.47). USB_− / USB_+ −7.17 mil. The USB_+ length-match bumps keep their outer leg at −61.02, so the bumps are 7 mil shallower (irrelevant at USB FS).
- **West via cluster:** GLYPH_EN via → (−41.5, 372.5), USB_− via → (−43, 336), USB_+ via → (−53.5, 306.57). 45° entries rebuilt; bottom corners moved to (−112.75, 443.75) and (−72.81, 365.81).
- **East, bottom:** the whole LED_CH7–16 vertical bundle +6.1 mil, with corner and tap arcs translated. The +VBAT via at LED5 moves to (727.43, 1284.44).
- **+3V3 south run:** bottom down x 693.75 to −1040, 45° around the SE corner to y −1144, via at (535, −1144), then **L3** 16 mil at y −1144 west. It dips to −1173 under the BTN_CCW via at (243.4, −1145.8), then 45° up to a via at (−151.25, −1105.66) on the old bottom diagonal. The via sits west of the SE +5V-pour neck so the east +5V pour stays connected (it got cut off when the L3 run started at the SE corner).
- Deleted the 8 mil +1V8 L3 overhang stub west of x 625 at y 1058.
- C17 / C18 designators moved 14 mil west, clear of the new edge.

### Checks (re-decoded file)
- All copper ≥ 10 mil from the new cutout, or at least its old clearance.
- No new spacing violations (new spacing ≥ min(5.98, old) for every moved item).
- Trackless net connectivity unchanged. L3 +5V/+VBAT/+1V8 and L2 GND pours each stay one connected piece (approximate pour model).
- Not done: EasyEDA DRC after Shift+B.

### Notes for future scripts
- **eprj2 decode:** `AESGCM(bytes.fromhex(project_history.key)).decrypt(bytes.fromhex(history_data.uuid.split('-')[0]), b64decode(dataStr), None)`, then gunzip. The key is per history entry and the nonce is the history uuid.
- The battery cutout is the Multi-layer (12) FILL `5f574aceec12a0d0`, path `["R", x, yTop, w, h, rot, cornerRadius]`.
- A general least-squares shove dragged the concentric LED bundle around the board. The explicit shift + 45°-re-intersection approach worked: shifted lanes, translated arcs, fixed via positions; every other neighbour keeps its direction.
