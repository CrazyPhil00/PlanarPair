# AUDIO page: MAX98357A I²S class D → 9.6 Ω planar

Status 12.10.2026: schematic drawn and reviewed. One amp per ear, mono. Values from MAX98357A/B datasheet Rev 16 (2/26). Replaces PCM5102A + separate amp.

## Parts (as drawn)
| Ref | Part | Value / note |
|---|---|---|
| U7 | MAX98357AETE+T, TQFN-16 3×3, EP | LCSC C910544. A-version = I²S (B = left-justified) |
| C17 | VDD bulk | 10 µF X5R ≥10 V, 0805 (DC bias), at pins 7/8 |
| C18 | VDD HF | 100 nF X7R, closest to pins 7/8 |
| R gain | GAIN_SLOT → +VBAT | 100 kΩ ±5 % → +3 dB |
| R gain DNP | GAIN_SLOT → GND | DNP, allows other gains (never fit both) |
| R 0 Ω | SD_MODE series | left mode. Alt: 69.8 kΩ = right, 300 kΩ = (L+R)/2 at 1.8 V GPIO |
| L2, L3 | one per output leg | YNR4030-220M: 22 µH ±20 %, DCR 0.225 typ / 0.292 max Ω, Isat 1.30 A, 1.0 A, shielded, 4×4×3 mm. Land pattern: pads 1.1 × 3.7 mm, gap 1.9 mm. Alt: DDY SFE4030A-220M-F-HF (C22464081, pads 1.4 × 3.5 mm, gap 1.4 mm) |

Gain options (GAIN_SLOT): 100k to VDD = 3 dB, VDD = 6 dB, open = 9 dB, GND = 12 dB, 100k to GND = 15 dB.

## Pin map (TQFN-16)
| Pin | Name | Net |
|---|---|---|
| 1 | DIN | SAI1_SD_B (PB5, 33 Ω on MCU page) |
| 2 | GAIN_SLOT | 100 k to +VBAT, DNP to GND |
| 3, 11, 15, EP | GND | GND, EP with ≥4 vias |
| 4 | SD_MODE | SD_MODE (PB8) via 0 Ω; internal 100 k pull-down |
| 5, 6, 12, 13 | N.C. | open |
| 7, 8 | VDD | +VBAT (after Q1) |
| 9 / 10 | OUTP / OUTN | L3 → AUDIO_OUT_P / L2 → AUDIO_OUT_N |
| 14 | LRCLK | SAI1_FS_B (PA4, 33 Ω) |
| 16 | BCLK | SAI1_SCK_B (PB3, 33 Ω) |

## Why these values
- VDD on +VBAT, not 3V3: no buck-boost loss, more headroom (3.0–4.2 V), switching peaks stay off the IF310/LDO rail. Level does not depend on VDD (only clipping does); PSRR 77 dB at 1 kHz.
- Iq 2.4 mA at 3.7 V, shutdown 0.6 µA, standby (no BCLK) 340 µA. Logic VIH 1.3 V / VIL 0.6 V → 1.8 V fine. SD_MODE: > 1.4 V left, < 0.16 V shutdown.
- Output (dBV) = dBFS + 2.1 + gain → at 3 dB full scale 1.80 Vrms → $P = 1.8^2/9.6 \approx 0.34\,\text{W}$. 25 mW ≈ −11 dBFS, 1 mW ≈ −25 dBFS. Volume in STM firmware.
- Supply ceiling $P_{max} \approx V_{DD}^2/(2R)$: 0.47 W at 3.0 V, 0.9 W at 4.2 V. 5.5 V max on this chip → ~1.3–1.5 W even with a boost; more than that needs a different amp (boosted smart amp).
- 6 dB gain (0 Ω to VDD) if more peak headroom is needed: full scale 0.67 W, clips below ~3.6 V battery.
- Noise 22.8 µVrms → about −18 dB SPL at 85 dB/mW: inaudible.
- Inductors: filterless modulation needs > 10 µH series inductance, the planar is (assumed) purely resistive. $\tau = L/R = 44\,\mu\text{H}/9.6\,\Omega \approx 4.6\,\mu\text{s}$ vs. 3.3 µs switching period. Treble: −3 dB at $R/(2\pi L) \approx 35\,\text{kHz}$, −0.35 dB at 10 kHz, −1.2 dB at 20 kHz (±20 % L: −0.8 … −1.7 dB). Exact value uncritical (20–50 µH total). DCR loss ≈ −0.4 dB.

## Firmware notes
- SAI1_B: master TX, I²S Philips, 2 × 32-bit slots, BCLK = 64 × fs (3.072 MHz at 48 kHz). Only 8/16/32/44.1/48/88.2/96 kHz.
- Each ear plays its channel in the left slot (SD_MODE high = left).
- Turn-on 7 ms after SD_MODE high. Stop: ramp data to 0 → SD_MODE low → stop SAI. Never stop LRCLK while BCLK runs (large DC output).
- Pause/silence: SD_MODE low (0.6 µA), not standby (340 µA).

## Layout
- C18 at pins 7/8, C17 next to it, short return to pins 3/11/15 and EP.
- Inductors right at pins 9/10, then wide short traces to the speaker pads; keep them away from the planar's magnets (core saturation), the IF310 antenna keep-out, LSE crystal and eLPO trace.
- No caps on OUTP/OUTN before the inductors or to GND: $\Delta I = V_{DD} \cdot 300\,\text{kHz} \cdot C$ (1 nF ≈ +1.1 mA).

## Open items
- Add DNP 220 nF footprint (C_A3) across AUDIO_OUT_P/N after the inductors ($f_0 \approx 51\,\text{kHz}$, $Q \approx 0.68$)
- Speaker connector/pads for AUDIO_OUT_P/N not drawn yet (unless on page 6)
- LCSC number for YNR4030-220M into Supplier Part field
- Measure on the ear: max level at 3 dB, hiss, 300 kHz ripple; optional planar inductance with LCR meter at ~100 kHz with magnets fitted
