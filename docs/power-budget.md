# Power budget and playtime (STM32L476 + MAX98357A)

Updated 12.10.2026. Datasheet currents × duty cycles derived from packet timing; not yet measured. Same model as Headphone_Power_Budget_F411.xlsx (27.09.2026).

Method: battery power = 3V3 power / buck-boost 85 % + direct battery loads; playtime = mAh × 90 % usable / (battery current at 3.7 V × 1.10 margin).

## Current design
- Common block, phone ear (A2DP in + Auracast out): IF310 41 mW + STM32L476 incl. 1V8 LDO dropout 35.3 mW at 3V3 → ~90 mW at battery. Listener ear (broadcast in) ~53 mW.
- MAX98357A from battery: Iq 2.4 mA at 3.7 V ≈ 9 mW (model used 2.6 mA → real result ~0.7 mW better) + P_out / 0.85
- Driver: 9.6 Ω planar, target 1–25 mW average on the ear (test rig without real magnets/seal needed ~1.5 W)
- IO parts (DRV5032 removed, ST25DV open, LSCO divider, battery divider) < 1 mW

| P_out | Phone ear | 200 mAh | 600 mAh | Listener ear | 600 mAh |
|---|---|---|---|---|---|
| 1 mW | 101 mW | 6.0 h | 18.1 h | 64 mW | 28.6 h |
| 10 mW | 111 mW | 5.4 h | 16.3 h | 74 mW | 24.5 h |
| 25 mW | 129 mW | 4.7 h | 14.1 h | 92 mW | 19.8 h |

Pair playtime is set by the phone ear.

## Sensitivities (phone ear, 10 mW, 600 mAh)
- Each mA of STM32 current ≈ 3.9 mW at the battery (1V8 LDO from 3V3, then buck-boost). STM 6 mA → ~19.6 h, 10.7 mA → 16.3 h, 14 mA → ~14.7 h
- Codec load (16.10.2026, `aac-vs-sbc.md`): at fixed SYSCLK each MHz of work ≈ +75 µA (run 112 − sleep 37 µA/MHz, DS10198 Table 4). AAC instead of SBC +8.4 MHz → +0.63 mA → ~15.9 h. Resampling 44.1→48 on the STM32 (11–16 MHz) → ~15.6–15.8 h.
- PLED1 left fitted (+3V3, 1 kΩ, ~1.3 mA): +5 mW → ~15.6 h. Planned DNP.

## Rejected output stages (07.10)
- PCM5102A + analog class D: +124 mW → 600 mAh ~8 h (PCM5102A can't drive 9.6 Ω anyway)
- Class A single-ended: 600 mAh 3.8–7.7 h

## Levers
- Small buck (~2.1 V) ahead of the 1V8 LDO (now mostly STM32 only)
- STM32: SYSCLK below 80 MHz (PLLSAI1 makes SAI clocks independent), WFI between DMA buffers
- Codec hot code in SRAM2 (0x10000000): SBC needs ~20 MHz from flash at 4 WS vs 12.8 MHz from zero-wait memory
- Broadcast 1 BIS / 2 transmissions when nobody else listens
- Amp SD_MODE low during pause (0.6 µA instead of 2.4 mA)

## 200 mAh cell notes
- Charger ISET ~5.6 kΩ (~96 mA, 0.5 C); 600 mAh → 1.8 kΩ (300 mA)
- Small cells have higher internal resistance: check sag under IF310 TX peaks near cut-off

## Open items
- Measure L476 current with real firmware. Estimated codec load (emulated Cortex-M4F, 16.10.2026): SBC decode 12.8 MHz, AAC 21.2 MHz, resampling 11–16 MHz, LC3 decode 14 MHz (≥ 120 octets). LC3 encode of 2 BIS (47–71 MHz) is too heavy for the STM32 → IF310 encodes (option C), see `if310-audio-offload-findings.md`.
- Measure IF310 VBAT current on the DVK (controller processing assumed 3 mA / 1.5 mA)
- TPS63900 efficiency at 30–60 mA assumed 85 % (likely better): check datasheet curves
- Measure planar sensitivity (dB/mW) on the ear after real magnets → fixes the 1–25 mW range
