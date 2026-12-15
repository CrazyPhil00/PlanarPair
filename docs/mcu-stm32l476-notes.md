# MCU page: STM32L476RGT6 (LQFP64)

Status 27.10.2026: pin swap v5 for single-layer routing (see pcb-placement.md). Schematic + CubeMX still to be updated by hand. Previous state 13.10.2026: schematic drawn and reviewed. EasyEDA Schematic1, pages BT / MCU / PSU / AUDIO / IO (LED driver now on IO page). PSU/IO details in psu-io-pages.md.

## Supplies
- VDD (19, 32, 64), VDDA (13), VBAT (1): +1V8 (whole digital side 1.8 V because IF310 I/O is 1.8 V only)
- VDDA via ferrite BLM18AG601SN1D (LCSC C19330), 1 µF + 100 nF at the pin; VSSA (12) → GND
- VDDUSB (48): +3V3, 100 nF. Firmware: HAL_PWREx_EnableVddUSB() before USB start
- VBAT tied to +1V8 (1 µF), no coin cell
- 100 nF per VDD pin + 10 µF bulk C19 (e.g. Samsung CL21A106KAYNNNE, LCSC C15850)
- NRST: 100 nF (C16, at the SWD header). BOOT0: 10 kΩ pull-down

## Clocks
- HSE 12.288 MHz NDK NX3225GA (LCSC C519811), 2 × 8.2 pF C0G, pads 2/4 (case) → GND
- CubeMX (corrected 13.10): PLLM /1 (shared by all PLLs), main PLL ×13 /R2 → 79.872 MHz SYSCLK (System Clock Mux = PLLCLK).
- PLLSAI1 ×14 /P7 → 24.576 MHz (= 512 × 48 kHz, exact) for SAI1 + SAI2 (both muxes = PLLSAI1P). The old plan ×28 /P7 → 49.152 MHz is INVALID: VCO 12.288 × 28 = 344.064 MHz > 344 MHz max. PLLSAI1P can only divide by 7 or 17, so 49.152 MHz is not reachable from 12.288 MHz.
- ADC Clock Mux = SYSCLK (79.872 MHz, ≤ 80 MHz). Not PLLSAI1R (CubeMX default gave 172 MHz → red).
- HCLK must be ≥ 14.2 MHz when USB OTG FS is enabled (red HCLK in CubeMX when SYSCLK is still MSI 4 MHz).
- 44.1 kHz (iPhone A2DP): resample 44.1→48 on STM or clock SAI from IF310 TDM MCK via SAI_EXTCLK. Decide after DVK test. (v5: TDM2_MCK only on a test pad.)
- LSE 32.768 kHz YXC X321532768KGD2SI (LCSC C620155), CL 12.5 pF, 2 × 18 pF C0G, LSE drive HIGH (thin gm margin; a 6–7 pF crystal would be more robust)
- IF310 sleep clock: LSCO on PA2 → eLPO_IN (divider on BT page)
- USB 48 MHz: CLK48 Mux = MSI, MSI RC = 48000 kHz, MSI auto-calibration from LSE (crystal-less USB)
- Boot order: LSE → LSERDY → LSCO on → BT_REG_ON high
- Do not press CubeMX "Resolve Clock Issues" (it picks its own PLL values, SAI no longer exact 48 kHz)

## Pins (v5, 27.10.2026; changed rows in bold)
| Pin | Net | Use |
|---|---|---|
| **PB10** / PC5 / PA6 / PB1 | USART2_TX / _RX / _CTS / _RTS | IF310 HCI UART (peripheral is USART3; net names USART2_* on both pages). TX moved from PC4. |
| PC8 / PC7 / PC6 | BT_REG_ON / BT_DEV_WAKE / BT_HOST_WAKE | IF310 control, HOST_WAKE = EXTI6 |
| PA2 | eLPO_IN | LSCO 32 kHz |
| **PB3 / PB6 / PB5** | SAI1_SCK_B / _FS_B / _SD_B | **IF310 TDM1** SCK / WS / DI (STM TX), 33 Ω each. FS_B moved from PA4. |
| PC12 | SAI2_SD_B | IF310 TDM1_DO (STM RX). SAI2_B synchronous to SAI1 (external sync) |
| **PB13 / PB12 / PB15** | SAI2_SCK_A / _FS_A / _SD_A | **MAX98357A** BCLK / LRCLK / DIN, 33 Ω each |
| **PB9** | SD_MODE | amp enable/shutdown (moved from PB8) |
| **PB8** / PB7 | I2C1_SCL / I2C1_SDA | 10 kΩ to +1V8, LP5024 glyph LED driver (SCL moved from PB6) |
| PB4 | GLYPH_EN | LP5024 EN (100 kΩ pull-down) |
| PC13 / PA0 / PA5 | BTN1 / BTN_CW / BTN_CCW | jog switch, active low; PC13 = WKUP2, PA0 = WKUP1 |
| PA1 | CHG | BQ21040 CHG# via DNP 0 Ω (fit 0 Ω OR PLED3+1k, never both), internal pull-up |
| PA3 | VBUS_DET | +5V via 100k/47k divider (≈1.6 V). USB VBUS sensing OFF in CubeMX (ST expects PA9) |
| PC0 | BAT_VOLTAGE | 1 MΩ / 680 kΩ + 100 nF → 4.2 V reads 1.70 V, ~2.5 µA |
| PA12 / PA11 | USB_+ / USB_- | USB FS |
| PA13 / PA14 | SWDIO / SWCLK | no SWO (PB3 used by SAI) |

Removed: SAI1_A (PC3 / PB9 / PB10 to IF310 TDM2) — on LQFP64 SAI1_A only exists on those three pins, on three different package sides, which made single-layer routing impossible. TDM2 pins go to test pads only; R20/R24/R42/R38 deleted.
Free: PA4, PA7, PA8, PA9, PA10, PA15, PB0, PB2, PB11, PB14, PC1, PC2, PC3, PC4, PC9, PC10, PC11, PD2 (CubeMX: "Set all free pins as analog").
EXTI rule: one interrupt per line number across ports (used: 0, 1, 3, 5, 6, 13).

## CubeMX changes for v5
- SAI1 Block A: disable. SAI1 Block B: TDM1 TX (same master/slave role SAI2_A had), FS_B on PB6 (Ctrl+click PA4 → PB6). SynchroExt = SAI_SYNCEXT_OUTBLOCKB_ENABLE.
- SAI2 Block A: amp, Master TX, I2S, 2 × 32-bit, 48 kHz (old SAI1_B settings). SAI2 Block B: Slave RX, Synchro = SAI_SYNCHRONOUS_EXT_SAI1.
- USART3_TX → PB10. I2C1_SCL → PB8. SD_MODE GPIO → PB9. DMA: drop SAI1_A, add SAI2_B RX.
- Code: amp uses hsai_BlockA2; TDM1 TX hsai_BlockB1, RX hsai_BlockB2; enable SAI2_B (slave) before SAI1_B.

SWD header H1 (2.54 mm, 5 pin): 1 +1V8 (VTref), 2 SWDIO, 3 SWCLK, 4 NRST, 5 GND. Needs a genuine ST-LINK that follows VTref.

## Open items (MCU page)
- 33 Ω series resistors and DNP 0 Ω show no value/designator → set value, annotate
- No status LED on a GPIO (PA7/PB0 free)
- Confirm on DVK that TDM1 works in both directions (MXTDM index of module TDM1)

## App / BLE
- Companion app via BLE GATT custom service alongside Classic A2DP (dual-mode IF310, BTstack GATT server)
