# PCB placement v5 (PlanarDriverV1.2_routed) — STM32 / IF310 / amp critical routing

Status 27.10.2026: written directly into a copy of the project (new history entry, original untouched). Needs the schematic pin swap below before "Update PCB".

## Why no rotation worked
Both chips are numbered counter-clockwise on the top layer, so rotation never changes pin order around a part. Old assignment: SAI1_A (TDM2) used PC3 / PB10 / PB9 = three different LQFP sides; on LQFP64 SAI1_A has no other pins (ST open pin data). Amp lines (PA4, PB3, PB5) were interleaved with the IF310 lines. Single-layer routing was impossible.

## New assignment (U-layout)
| Function | STM32 pin | Net (PCB) | Far end |
|---|---|---|---|
| TDM1_SCK | PB3 SAI1_SCK_B (55) | SAI1_SCK_B via R18 | IF310 46 |
| TDM1_WS | **PB6** SAI1_FS_B (58) | SAI1_FS_B via R25 | IF310 44 |
| TDM1_DI | PB5 SAI1_SD_B (57) | SAI1_SD_B via R17 | IF310 43 |
| TDM1_DO | PC12 SAI2_SD_B (53) | SAI2_SD_B via R19 | IF310 47 |
| Amp LRCLK | PB12 SAI2_FS_A (33) | SAI2_FS_A via R23 | U7 14 |
| Amp BCLK | PB13 SAI2_SCK_A (34) | SAI2_SCK_A via R22 | U7 16 |
| Amp DIN | PB15 SAI2_SD_A (36) | SAI2_SD_A via R21 | U7 1 |
| HCI TX | **PB10** USART3_TX (29) | USART2_TX | IF310 8 |
| HCI RX | PC5 USART3_RX (25) | USART2_RX | IF310 10 |
| I2C1_SCL | **PB8** (61) | I2C1_SCL | LP5024 |
| SD_MODE | **PB9** (62) | SD_MODE | amp |
Freed: PA4, PC3, PC4. TDM2 (IF310 29/30/32/33) only on test pads. R20/R24/R42/R38 deleted (parked off-board).
Firmware: SAI1_B = TDM1 TX (master or slave), SAI2_B = TDM1 RX synchronised externally to SAI1 (SAI1 SYNCOUT = block B, SAI2 SYNCIN = SAI1), SAI2_A = amp master TX. Data path ID must target the MXTDM that is module TDM1 (confirm on DVK).

## Placement
- U1 (STM32) 0° at (−15.6, 0.6): side A (crystals) faces the IF310, side D (west) = TDM1, side B (east) = UART, side C (north) = amp. Decoupling/crystal group rotated rigidly with it.
- U3 (IF310) 180° at (−14.6, −22.6), TDM1 on its west edge, UART on its east edge.
- U7 unchanged (−8.23, 18.17).
- Unavoidable order inversions solved with the 33 Ω resistors as zero-via bridges: R25 (WS) bridges DI; R21 (SD), R23 (FS), R22 (SCK) form a 3-stage crossbar to the amp.
- All 16 critical tracks top layer, 6 mil, no vias; own DRC (6 mil clearance) 0 errors. Old 30 test tracks deleted.
- Moved out of the lanes: R12/R13 (eLPO divider, now at pin 55), C16 +0.23 mm, OSC1/C30/R33 + SAI1_FS_A test point parked off-board.

## Left for bottom layer / vias (slow)
CTS/RTS (IF310 pin 9 is boxed in between RX and TX: via at about (−7.9, −21.35)), BT_REG_ON, wakes, eLPO, USB, SWD, GLYPH_EN, pins 59–62, IF310 VBAT/VDDIO caps (2 mm left between module and UART lanes).
