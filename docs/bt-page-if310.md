# BT page: Vela IF310 (453-00390C)

Status 12.10.2026: schematic complete. Hosted mode: STM32L476 runs BTstack and downloads the IF310 patch over HCI UART at every boot (no NOR flash on SMIF).

## Parts (as drawn)
- U3 Vela IF310 453-00390C (integrated antenna). Module at board edge, antenna keep-out on all layers.
- VBAT 19, 20 → +3V3: 10 µF + 100 nF per pin (C20/C22, C23/C24)
- VDDIO 13 → +1V8: 10 µF + 100 nF (C25/C26)
- eLPO pin 55: 10 kΩ series from eLPO_IN (PA2 LSCO) + 100 kΩ to GND → ~1.64 Vpp (spec 200–1800 mVpp), ~8 µA
- BT_REG_ON pin 21: 100 kΩ pull-down (not the 10 kΩ pull-up from the Ezurio ref; host starts LSCO first)
- 33 Ω series resistors for the TDM lines sit on the MCU page (all except SAI1_SCK_A)

## Pin map
| IF310 pin | Signal | Net | STM32L476 |
|---|---|---|---|
| 8 | BT_UART_RXD (in) | USART2_TX | PC4 |
| 10 | BT_UART_TXD (out) | USART2_RX | PC5 |
| 9 | BT_UART_RTSn (out) | USART2_CTS | PA6 |
| 11 | BT_UART_CTSn (in) | USART2_RTS | PB1 |
| 21 | BT_REG_ON | BT_REG_ON | PC8 |
| 57 | BT_DEV_WAKE (in) | BT_DEV_WAKE | PC7 |
| 56 | BT_HOST_WAKE (out) | BT_HOST_WAKE | PC6 (EXTI6) |
| 55 | eLPO_IN | eLPO_IN via divider | PA2 LSCO |
| 46 / 44 | TDM1_SCK / TDM1_WS | SAI2_SCK_A / SAI2_FS_A | PB13 / PB12 |
| 43 | TDM1_DI (into IF310) | SAI2_SD_A | PB15 |
| 47 | TDM1_DO (out of IF310) | SAI2_SD_B | PC12 |
| 29 / 30 | TDM2_SCK / TDM2_WS | SAI1_SCK_A / SAI1_FS_A | PB10 / PB9 |
| 32 | TDM2_DO (A2DP I²S out) | SAI1_SD_A | PC3 |
| 1, 12, 26, 28, 58, 60, 61–80, G1–G4 | GND | GND | |
| rest | GPIO, LHL_GPIO, MIC_P, SMIF, DMIC, BT_ST, TDM MCK, TDM2_DI | NC | |

## Optional / open
- Test pads: UART ×4, BT_REG_ON, +1V8, GND, TDM1_MCK (45), TDM2_MCK (31), TDM2_DI (33), DMIC_CK/DQ (41/42)
- 33 Ω footprint on SAI1_SCK_A (only SAI line without one)
- DNP 0 Ω option to move SAI2 from TDM1 to TDM2: BTstack data path 0xA0 = "TDM1 – second TDM unit" may be datasheet TDM2 → decide after DVK test
- Designator C20 must be unique across pages (run annotate)

## Layout
- 100 nF closest to pins 19, 20, 13, the 10 µF right next to it
- eLPO: both divider resistors at pin 55, so the divider node is only a few mm. Long run from PA2 can be several cm, over solid GND, away from TDM/SAI clocks, UART and antenna keep-out. PA2 at low GPIO speed.
- LSE crystal on PC14/PC15 must be short: crystal and 18 pF caps right at the STM, GND guard, no signals underneath

## Notes
- UART: 4 Mbaud from 79.872 MHz with OVER8 → 3.9936 Mbaud (−0.16 %). Use DMA.
- Power-up: VDDIO must not come before VBAT. OK because the 1V8 LDO is fed from 3V3.
- Boot: LSE ready → LSCO on → BT_REG_ON high → ≥ 65.5 ms → HCI.
- Bring-up: hold STM in reset (pins Hi-Z) and drive the IF310 from a PC with a 1.8 V USB-UART on the test pads.
- PDM mic: if calls are needed later, put it on the STM32 DFSDM rather than IF310 DMIC (BTstack does not use the IF310 mic path).
