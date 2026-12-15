# PCB routing

## V1.23 battery: LED bus re-routed around the enlarged voice-coil pads (current)

Status 15.11.2026. Source: the user's `PlanarDriverV1.23_battery.eprj2`. The voice-coil pads AUDIO_OUT_P/N are now 138 mil with a 69 mil hole (they were 100 mil). AUDIO_OUT_P sits at (6.25, 1535.43). The old dip of the bottom LED bus (CH7–CH16) overlapped it.

Delivered file: `PlanarDriverV1.23_battery_ledfix.eprj2`. It is one new history entry: 99 old LED_CH7–16 arcs/lines deleted and 72 new ones added on the bottom layer. Nothing else was touched. Press Shift+B to rebuild pours.

### Geometry
- Every lane is an exact offset of one reference chain built only from arcs, at 10.5 mil pitch and 6 mil width:
  - Right side: oval arcs centred (−47.39, 521.98) and (−8.16, 616.70).
  - Transition arc: radius 300 for CH7, down to 205.5 for CH16.
  - Concentric arc around the pad: 80 mil from the pad centre for CH7 (8 mil to the copper), 174.5 for CH16.
  - Left side: mirrored transition, then the oval arcs centred (8.16, 616.70) and (47.40, 521.98).
- The left side leaves the dip one pitch further out, so CH8–16 meet the existing (128.88, 400.03) arcs directly. The old separate S-shift after LED8 is gone.
- CH7 taps LED8.2 with a 20 mil fillet and a radial line.
- Kept unchanged: the right-hand reversal arc at (520.45, 1431.21) and everything beyond both junctions.

### Checked
- CH7–16 are each still one connected piece from U8 to their LED.
- The new copper on the bottom layer meets the 4.0157 mil track-to-track and 5.98 mil track-to-pad/via rules, with no edge violations.
- EasyEDA's own DRC has not been run yet.

---

## V1.21 final: last GND pins, net-name fix, antenna keepout, silkscreen

Status 01.11.2026. Built on `PlanarDriverV1.21_power.eprj2` as a second history entry. Delivered file: `PlanarDriverV1.21_final.eprj2`. Press Shift+B in EasyEDA to rebuild the pours.

### Result (checked on the re-decoded file, with the pours recomputed)
- Every net is fully connected:
  - GND: 41 → 1
  - +VBAT: 13 → 1
  - +1V8: 9 → 1
  - +3V3: 2 → 1
  - eLPO_IN: 2 → 1
  - +5V was already complete and still is.
- 0 clearance violations on the whole board.
- No copper on top, L2 or L3 inside the IF310 antenna keepout.

### Copper changes in this pass
- **D1.2:** GND via at (0, −1318) in the pocket under the pin, with a 10 mil stub from the pin.
  - The L3 $3N11 (VBUS) track now dips to y −1350 under it.
  - The R37/R39/R40 1V8 bottom run was re-routed to y −1291.6.
- **U3.12:** BT_REG_ON jogs west to x −409.8 between y −751 and −811. The freed spot gets an 8 mil stub plus a GND via at (−388, −781.5).
- **eLPO_IN:** the via at (−306, −531) and three bottom tracks were renamed from ELPO_IN to eLPO_IN.
- **Antenna keepout:**
  - Added `IF310_ANTENNA_KEEPOUT` PROHIBIT regions (COPPER + FILL) on layers 1, 15 and 16, shaped like the U3 footprint's keepout polygon.
  - The +5V L3 track from (−500, −1227.6) now goes around its east side: x −410, then back to (−500, −593.75).
  - The bottom layer has no region. LED_CH14–16 lanes clip the keepout's south-west strip, and moving them would mean threading the bus between LED15 and the board edge.

### Silkscreen
- 109 designators are now visible, on top of the 9 the user had placed (theirs were left untouched).
  - New ones use origin CENTER_MIDDLE at angle 0 or 90.
  - Font 45/6 where it fits; 38 or 32 in tight spots (28 for two test-pad names).
  - Positions came from a CP-SAT solve: no text on pads, no text on other parts' silk or bodies, inside the board, out of the cutout.
- Only SAI1_FS_A stays hidden; there is no room for that name.
- A few placements are ambiguous because of crowding: C12 sits under C15; also X3, and some SAI/USART test-pad names.
- Five labels sit over tented vias.
- New STRING labels:
  - SWD pin names at H1 (1V8 / DIO / CLK / RST / GND);
  - CN1 "+" / "−";
  - "SPK+" / "SPK−" at the AUDIO_OUT_P/N pads;
  - "PlanarDriver V1.21" north of the battery cutout.
- Text sizes are estimated from an advance of 0.75 × the font size (conservative).
- The user's R1/R2 bottom labels may touch, depending on how EasyEDA mirrors bottom text.

### Not checked yet
- EasyEDA's own DRC after Shift+B.
- U7 EP thermal vias: order them filled/capped, or accept some solder wicking.
- Footprint/pinout against the real parts.
- Mechanical fit.

---

## V1.21 power/GND fix

Status 01.11.2026. Source: the user's `PlanarDriverV1.21LEDs.eprj2` (their edits up to 01.11 18:49). The request was to fix the remaining unconnected power and GND only, then check for errors.

Delivered file: `PlanarDriverV1.21_power.eprj2`. It is one new history entry with 109 tracks and 33 vias added. No existing record was changed. Press Shift+B in EasyEDA to rebuild the pours.

### What was added
- **GND:** a stub plus via to L2 for every isolated pad. Stubs into the module's inner pour for U3.1/26/28/58/60. U7 EP gets 2×2 thermal vias, and pins 3/11/15 tie inward to the EP. The C12–C16/X2 top-pour island gets one via. The bottom parts (R1–R3, C5–C8, C10, C21, R28, R30, R6, R11, U9) get vias. USB GND pins tie to the shell pads.
- **+VBAT:** L3 is mostly +5V now, so VBAT exists only in the outer ring. Every VBAT consumer is tied to the ring with an L3 track.
  - Amp trunk: 32 mil, from the user's VBAT via at (−231, 775) north-west to the ring.
  - Q1.2, U2, U6.2, C29.1 and U8.27: 24 mil L3 hops to the east/NE ring. U8.27 is reached through the user's own via at (756, 750).
  - C1.2 and U2.1/2.2/2.10 are linked on top. R10, R14 and R29 come in by bottom/L3 links.
- **+1V8:** bottom links on the west side. R37/R39/R40 run along the south edge on bottom into the 1V8 tail. R26/R27 get a 16 mil L3 track around the north of the battery cutout into the 1V8 block corner at (−198, 746).
- **+3V3:** R43.1 (the TPS63900 output link) to the 3V3 rail. 16 mil on bottom: under the cutout, then up to the 3V3 via near C20.

The items left open after this pass (U3.12, D1.2, eLPO_IN, the antenna keepout) were fixed in the final pass above.

### Notes for future scripts
- **Bottom-side footprint transform:** mirror Y in local coordinates first (y → −y), then rotate by the component angle. The old "rotate then mirror X" is only right at 90°/270°.
- **POURED fills** are stored at 1/10 scale (multiply coordinates and strokeWidth by 10).
- **Measured pour clearances:** 14 mil to foreign copper, 18.1 mil pour-to-pour, about 14 mil to edge/cutout.
- **Pour priority:** lower "order" fills first. The VBAT pour (order 7) gets whatever is left over.
- **Record formats seen in this file:**
  - REGION keepout: regionType "PROHIBIT", prohibitType ["COPPER", "FILL"], name, path as a list of rings.
  - Designator ATTR fields: x, y, origin, angle, fontSize, strokeWidth, valueVisible.
  - Deleting a record: write the header line with an empty body (`{"type":"ARC","ticket":N,"id":"…"}||`).

---

## V1.21: LED routing on the user's cleaned-up file

Status 31.10.2026. The user cleaned up the hand-routed WIP themselves (`PlanarDriverV1.21.eprj2`) and asked for the LEDs only, in the round/concentric style.

Delivered file: `PlanarDriverV1.21_LEDs.eprj2`. It is one new history entry on top of the user's file. No parts were moved and no pours were changed.

### What was added
- **CCW and CW LED buses:** concentric 6 mil lanes at 10.5 mil pitch on the bottom, with filleted taps into each cathode.
  - The S-shifts after LED10 and LED11 start right at the tap, so the bundle clears the relocated H1 SWD header.
- **U8 (LP5024) fan-out:**
  - top ribbon → via field at x 760/781.5 → bottom lanes;
  - CH18–20 vias north of U8, then the CW bundle east at y 489.5–531.5;
  - CH1/CH2 vias at (783,565) and (813,560);
  - CH5 on top over the CH7 lane to LED6.
- U8 GND pins 25/26 tied into the EP, with 3×3 EP vias.
- One +VBAT anode via per LED. LED7 and LED18 are left out on purpose.

### User copper that was changed
- **GLYPH_EN:** the hop via moved from (750,800) to (750,760).
- **$6N29 / $6N30** (VCAP / IREF): redrawn as a nested pair west of U8.
- **BT_REG_ON / BT_HOST_WAKE / BT_DEV_WAKE west runs:** they now run inside the bus as offsets of its innermost lane, at 13, 25 and 37 mil.

### Note
- I2C1_SDA to GLYPH_EN spacing is exactly 4.0157 mil. This is the user's own geometry.

---

## v1.2 hand-routed WIP (superseded by V1.21)

Status 31.10.2026: re-routed by hand, with explicit 45° geometry and arcs. The user rejected the autorouted v1 from 29.10, then cleaned this WIP up themselves (it became V1.21).

File: `PlanarDriverV1.2_handrouted_wip.eprj2`. L3 split used there:
- **VBAT:** outer ring, east block, amp area.
- **3V3:** IF310 island, west crescent, U4.
- **1V8:** the rest.
