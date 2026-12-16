# PlanarPair

PlanarPair is a custom DIY True Wireless Stereo (TWS) planar-magnetic headphone platform built as a Matura project. Each ear runs an identical custom PCB (Board v5 / V1.24) combining an STM32L476RGT6 microcontroller, an Ezurio Vela IF310 dual-mode Bluetooth 6.0 / LE Audio module (Infineon CYW55310), and a MAX98357A Class-D I2S amplifier driving a 9.6 ohm planar transducer.

## How It Works

- **Bluetooth A2DP + LE Audio TWS Relay:** One ear (the *Phone Ear*) connects to any phone or PC over standard Classic Bluetooth A2DP, plays its own channel locally, and broadcasts the audio to the second ear (the *Listener Ear*) over Bluetooth LE Audio (Auracast BIG/BIS) using the IF310's built-in hardware LC3 codec offload.
- **USB-C 24-bit / 48 kHz DAC:** Plugging a board into a computer over USB-C automatically switches the audio path from Bluetooth to a driverless USB Audio Class 1 (UAC1) 24-bit / 48 kHz stereo DAC and hands control back to Bluetooth on disconnect.
- **Hosted Stack on STM32:** The STM32L476 runs BlueKitchen BTstack in hosted mode over HCI UART (H4 with hardware RTS/CTS and DMA), automatically downloading the 148 KB IF310 PatchRAM image at boot.

## Hardware Summary (Board v5 / V1.24)

| Subsystem | Component | Key Details |
|---|---|---|
| MCU | STM32L476RGT6 (LQFP64) | 1.8 V VDD/VDDIO, 79.872 MHz SYSCLK from 12.288 MHz HSE, 32.768 kHz LSE (`PA2` LSCO -> IF310 `eLPO_IN`) |
| Bluetooth / LE Audio | Ezurio Vela IF310 (CYW55310 / 55500A1) | Hosted H4 HCI over `USART3` DMA (`PB10`/`PC5`/`PA6`/`PB1`, 115200 boot -> 921600 main), `TDM1` (`MXTDM_0`) wired to `SAI1_B` / `SAI2_B` |
| Speaker Amp | MAX98357A (TQFN-16) | Mono I2S Class-D on `SAI2_A` (`PB12`/`PB13`/`PB15`, `PB9` `SD_MODE`), 48.000 kHz exact from `PLLSAI1P` (24.576 MHz), 24-bit in 32-bit slots |
| USB Audio | STM32 USB OTG FS (`PA11`/`PA12`) | Crystal-less 48 MHz MSI auto-calibrated from LSE, `VDDUSB` on 3.3 V |
| Debug | 5-pin SWD (`PA13`/`PA14`/`NRST`) | 1.8 V VTref (STLINK-V3MINIE), no SWO (`PB3` is `SAI1_SCK_B`), live state exposed via `volatile` structs in RAM |

## Current Firmware Status

### Working on Hardware (`main`)
- **Bluetooth A2DP Sink ("PlanarPair A2DP"):** Auto-accept SSP pairing, 44.1 / 48 kHz SBC decoding with a 32 KB compressed-SBC jitter buffer in `SRAM2`, drift-compensated resampling to 48 kHz, and 2M/1M EDR ACL RF optimization.
- **USB-C UAC1 DAC:** 24-bit / 48 kHz stereo playback with automatic source switching between Bluetooth and USB-C.
- **MAX98357A Output Driver:** Circular DMA on `SAI2_A` with volume control, mute, and clean `SD_MODE` power gating.

### Verified on Hardware (`feat/if310-offload-tests`)
- **IF310 Hardware LC3 Offload (Stock `0211` PatchRAM):** Verified live 2-BIS LE 2M Auracast BIG creation and hardware LC3 encoding over both `TDM1` (`0x60`/`0x61`) and HCI PCM (`0x00`) at an exact 10.000 ms frame cadence.
- **TDM1 Clocking:** Confirmed `MXTDM_0` (`0x60`/`0x61`) maps to module `TDM1`, driven by the IF310 as I2S Master at `3.072 MHz` (`64 x 48 kHz`).
- **Hosted Transcoder & UIPC:** Confirmed `0xFC1C` (transcoder + 44.1->48 kHz resampler) and `0xFC8B` UIPC-over-HCI (`OPEN`, `AUDIO_ROUTE_CONFIG`, `AUDIO_CODEC_CONFIG`, `CLOSE`) are supported on Ezurio's stock `0211` PatchRAM.

Full hardware test logs and raw HCI return payloads are documented in [docs/if310-board-offload-results.md](docs/if310-board-offload-results.md).

## Repository Layout

```text
Core/
  Inc/, Src/
    main.c                  STM32CubeMX init (clocks, GPIO, SAI1/2, USART3, USB)
    bt_a2dp_app.c           BTstack H4 DMA port, PatchRAM boot, A2DP Sink, SRAM2 SBC ring
    audio_out.c             MAX98357A SAI2_A circular DMA driver (24-bit / 48 kHz)
    usb_audio.c             USB-C UAC1 24-bit / 48 kHz DAC and source switcher
    if310_offload_probe.c   Automated 24-command HCI / VSC / LC3 / UIPC probe
    if310_bis_test.c        Live BIG/BIS LC3 offload, TDM1 clock measurement, and UIPC tests
Middlewares/
  Third_Party/btstack/      Vendored BlueKitchen BTstack + Ezurio IF310 PatchRAM (.c)
docs/
  if310-board-offload-results.md  Live Board v5 offload, TDM1, and UIPC test results
  if310-vendor-commands.md        IF310 HCI VSC, LTV codec config, and data path reference
  if310-audio-offload-findings.md Architecture options (A / B / C) and MCU CPU budget
  mcu-stm32l476-notes.md          Board v5 pinout, clocking, and CubeMX notes
  bt-page-if310.md                IF310 schematic and power-up sequence notes
  audio-page-max98357a.md         MAX98357A gain, inductor, and firmware notes
```

## Build, Flash & Live Debug

Requires `STM32CubeCLT` (`cmake`, `ninja`, `arm-none-eabi-gcc`, `STM32_Programmer_CLI`) and an ST-LINK that supports 1.8 V VTref (such as `STLINK-V3MINIE`).

```powershell
# Configure (first time only) and build
cmake --preset Debug
cmake --build --preset Debug

# Flash and reset over SWD
STM32_Programmer_CLI -c port=SWD mode=UR freq=1000 -w build/Debug/CUBEMXV2.elf -v -rst

# Inspect live status structs in RAM without halting (after ~16 s PatchRAM boot)
arm-none-eabi-nm -S build/Debug/CUBEMXV2.elf | Select-String "g_bt_status|g_audio_out|g_if310_probe|g_if310_bis_test"
STM32_Programmer_CLI -c port=SWD mode=HotPlug freq=1000 -r8 <hex_addr> <hex_size>
```
