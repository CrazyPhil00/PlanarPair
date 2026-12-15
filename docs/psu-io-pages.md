# PSU + IO pages

Status 13.10.2026: final all-sheet check on project PlanarDriverV1.1 (see "Final check" at the end). Pin assignments in mcu-stm32l476-notes.md.

## PSU as drawn
- USB-C GT-USB-7014A01: CC1/CC2 5.1 kΩ to GND, VBUS → F2 0805L110 (1.1 A) → +5V, U12 SMF12A TVS, USBLC6-2SC6 on D+/D− → USB_+/USB_-
- Battery CN1 → F1 MF-FSMF050X (0.5 A hold) → Q1 AO3401A reverse-polarity FET (drain at F1, source at +VBAT, gate 100 kΩ to GND) → +VBAT
- Charger U6 BQ21040DBVR: VIN +5V (C27 1 µF), OUT +VBAT, TS → R34 NTC → GND, ISET 1 kΩ (user keeps for now), CHG# → PLED3 + 1 kΩ to VBAT
- Buck-boost U2 TPS63900: 36.5k / 0 / 16.2k → 3.3 V, 2.2 µH, C1 10 µF on VBAT, C2 22 µF at VOUT, PLED1 + 1 kΩ at VOUT, then DNP 0 Ω "EN" bring-up jumper → +3V3
- LDO U4 TPS7A2018: +3V3 → +1V8 directly (1V8 jumper removed), C3/C4 1 µF

## IO page as drawn
- U9 WS-003DB jog switch: C and pin 5 → GND, contacts → BTN1 / BTN_CW / BTN_CCW, 3 × 100 kΩ to +1V8, active low. BTN_CW mapping handled in firmware.
- LP5024 (U8): 20 LEDs from +VBAT to OUT0–OUT19, EN = GLYPH_EN (100 kΩ pull-down), ADDR0/1 → GND, C29 1 µF VCC, C28 1 µF VCAP (fixed), IREF 100 kΩ (≈0.7 mA max per LED)

## Firmware (buttons / charger)
- Inputs with pull-up, falling-edge EXTI, 10–20 ms debounce
- Push: short = play/pause, long = power on/off (Standby wake on PC13 falling edge)
- CW/CCW: volume up/down, repeat while held
- CHG low = charging; CHG high + VBUS_DET high = full; VBUS_DET → start USB/DFU

## History 13.10.2026
User decisions: ISET stays 1 kΩ, speaker = solder pads, BTN_CW mapping in firmware, CHG default = LED (0 Ω at PA1 DNP).
Done: PC4 = USART2_TX, PB4 = GLYPH_EN, VBUS_DET divider at PA3, CHG DNP 0 Ω at PA1, C29, PLED2 removed, C20 duplicate gone, TDM2_DI (33) → DNP 0 Ω → SAI2_SD_A, TDM2_MCK test point, Q1 mirrored, LP5024 VCAP → C28 → GND, CubeMX pinout + clock tree verified, IF310 backup oscillator OSC1 (SCTF SX1M32.768KM10F30TNN, DNP) + C30 100 nF + DNP 0 Ω to eLPO_IN, 3V3 bring-up jumper with C2 on the regulator side, 1V8 jumper removed.
STM32 rule (datasheet 3.9.1): when VDD < 1 V, VDDUSB/VDDA/VDDIO2 must stay below VDD + 300 mV (short overlaps OK if energy < 1 mJ). Normal power-up (1V8 ~1 ms after 3V3) is fine; never run with 3V3 present and 1V8 missing.

## Final check 13.10 (all 5 sheets, PlanarDriverV1.1)
Must fix:
1. MCU: the 0 Ω between PA2 and eLPO_IN is marked DNP → must be fitted (default sleep-clock source; OSC1 is DNP too). Separate it from the CHG 0 Ω (bodies touch).
2. MCU: 33 Ω series resistors (PB9, PB5, PB3, PC12, PC3, PB15, PB13, PB12, PA4) show no value → set 33 Ω or BOM is empty.
3. AUDIO: AUDIO_OUT_P/N end in net labels only → add a pad part (2 test pads or 2-pin pad/connector footprint), otherwise no copper for the speaker wires.
Check: AUDIO GAIN_SLOT 100 kΩ still crosses the SD_MODE wire (no junction dot) → highlight SD_MODE or move the resistor.
Remember: 3V3 "EN" jumper is DNP → board has no 3V3/1V8 until soldered after the first power test.
Small: R34 value (10 k NTC), U5 → L4 with Isat ≥ 2 A, LED3 numbering gap (annotate), IREF 100 kΩ = dim, LSE crystal CL 12.5 pF with 18 pF caps (7 pF crystal + ~8 pF caps more robust), PLED1 draws ~1.3 mA always (also when "off": 600 mAh ≈ 3 weeks) → DNP for normal builds.
Verified OK: Q1, USB-C/ESD, TPS63900 config, LDO, charger pins, IF310 pins incl. OSC1 hookup, STM32 pins/AFs, MAX98357A pins, LP5024 pins + VCAP/IREF/VCC, jog switch.
