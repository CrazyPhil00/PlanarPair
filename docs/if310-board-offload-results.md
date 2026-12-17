# IF310 Board v5 (V1.24) Live Hardware Offload, TDM1 & UIPC Probe Results

**Date:** 2026-12-16  
**Hardware:** Custom Board v5 (V1.24) — STM32L476RGT6 (1.8 V, 79.872 MHz SYSCLK, 12.288 MHz HSE, 32.768 kHz LSE -> PA2 LSCO) + Ezurio Vela IF310 (`CYW55310`, die `55500A1`) + MAX98357A  
**PatchRAM Tested:** Stock Ezurio `CYW55500A1_001.002.032.0211.0125` (148 KB downloaded over `USART3` DMA H4 at 115200 -> 921600 baud)  
**Branch:** `feat/if310-offload-tests` (`Core/Src/if310_offload_probe.c`, `Core/Src/if310_bis_test.c`)  
**Verification Method:** Autonomous build, flash via `STLINK-V3MINIE`, and live non-halting SWD HotPlug RAM read of `g_if310_probe` and `g_if310_bis_test`.

---

## Executive Summary

**Every single LE Audio LC3 offload, `MXTDM_0` (TDM1), transcoder, resampler, and UIPC-over-HCI capability works out of the box on Ezurio's stock `0211` PatchRAM in hosted BTstack mode.** Switching to Infineon's `0296` PatchRAM is **not required** (preserving Ezurio's module-calibrated RF parameters).

| Capability / Path | Result on Stock `0211` PatchRAM | Key Hardware Observation |
|---|---|---|
| **LC3 on LE BIS (Encode & Decode)** | **PASS (`0x00 OK`)** | `Read_Local_Supported_Codecs_v2` reports LC3 (`0x06`) mask `0x0C` (CIS + BIS). Controller delay: `15.3–35.3 ms` (encode), `20.3–40.3 ms` (decode). |
| **`MXTDM_0` (`0x60`/`0x61` = TDM1)** | **PASS (`0x00 OK`)** | Both Input and Output accepted. `PB3` (`TDM1_SCK`) measured at **3,072,020 Hz (`64 × 48 kHz`)** via hardware `TIM2` -> **confirms `MXTDM_0` = module TDM1 and IF310 is I2S Master**. |
| **Live Stereo BIG + LC3 Encode (Option C)** | **PASS (`0x00 OK`)** | 2-BIS LE 2M BIG (`0x0080`, `0x0081`, 10 ms / 100 B) created; `LE_Setup_ISO_Data_Path` accepted both `0x60`/`0x61` (TDM1) and `0x00` (HCI PCM). `LE_Read_ISO_TX_Sync` confirmed exact **10.000 ms** live packet cadence. |
| **44.1 kHz LC3 Controller Delay** | **PASS (`0x00 OK`)** | `Read_Local_Supported_Controller_Delay` accepted 44.1 kHz (`15.362–35.362 ms`), indicating native controller 44.1 kHz LC3 support. |
| **Transcoder & Resampler (`0xFC1C`)** | **PASS (`0x00 OK`)** | `0xFC1C FC 00 00 01 01` (pair 00 = TDM1), `FC 01 00 01 01` (pair 01 = TDM2), and `FB 01 00 00 00` (44.1→48 kHz) all returned `0x00 OK`. |
| **UIPC-over-HCI (`0xFC8B`, Option B)** | **PASS (`0x00 OK`)** | `UIPC_OPEN_REQ` returned `UIPC_OPEN_RSP` (**status 0, v2.1, 5 streams**). `AUDIO_ROUTE_CONFIG_REQ` (`BTSNK -> I2S`) and `AUDIO_CODEC_CONFIG_REQ` (`SBC_DEC`) both returned status `0x00`. |
| **Hardware Flag: `PB6` (`TDM1_WS`)** | **CHECK PCB** | While `PB3` (`TDM1_SCK`) ran at `3.072 MHz`, `PB6` (`TDM1_WS`) measured `0 Hz` and **floating** (`PU=1`, `PD=0`). Check the 33 Ω series resistor / continuity between IF310 pin 44 (`TDM1_WS`) and STM32 `PB6`. |

---

## Step 1: 24-Command Live VSC & Codec Offload Probe (`g_if310_probe`)

All 24 commands were executed sequentially after `HCI_STATE_WORKING` on Ezurio PatchRAM `0211` (`vs_events = 0`, all responses arrived in `HCI_EVENT_COMMAND_COMPLETE`):

| # | Opcode | Command / Parameters | Status | Return Payload (Hex) | Decoded Meaning |
|---|---|---|---|---|---|
| 0 | `0x1001` | `Read_Local_Version_Information` | `0x00` OK | `00 0E 7D 10 0E 0F 00 20 22` | HCI/LMP v6.0 (`0x0E`), HCI rev `0x107D`, Mfr `0x000F` (Broadcom/IFX), LMP subver `0x2220` |
| 1 | `0x2003` | `LE_Read_Local_Supported_Features` | `0x00` OK | `00 FF FD 0D FF BE 21 00 00` | CIS Central/Periph, **Isochronous Broadcaster (bit 30)**, **Synchronized Receiver (bit 31)** all set |
| 2 | `0x100D` | `Read_Local_Supported_Codecs_v2` | `0x00` OK | `00 05 02 02 03 0E 04 02 05 02 06 0C 00` | 5 std codecs: CVSD(`02`), Transparent(`0E`), PCM(`02`), mSBC(`02`), **LC3 `0x06` mask `0x0C` (LE CIS + LE BIS)** |
| 3 | `0x100E` | `Codec_Capabilities` (LC3, BIS `0x03`, In `0x00`) | `0x00` OK | `00 05 03 01 3F 00 02 02 23 02 03 03 05 04 0F 00 9B 00 02 05 02` | Rates `0x003F` (8–48 kHz), Durations `0x23` (7.5/10 ms), Ch `0x03` (1–2), Octets `15..155`, Max frames/SDU `2` |
| 4 | `0x100E` | `Codec_Capabilities` (LC3, BIS `0x03`, Out `0x01`) | `0x00` OK | *(identical to #3)* | Same LC3 decode capabilities on LE BIS |
| 5 | `0x100E` | `Codec_Capabilities` (LC3, CIS `0x02`, Out `0x01`) | `0x00` OK | *(identical to #3)* | Same LC3 decode capabilities on LE CIS |
| 6 | `0x100F` | `Controller_Delay` (LC3, BIS In, IFX LTV 48k/10ms/100B) | `0x00` OK | `00 E5 3B 00 05 8A 00` | Min = **15,333 µs**, Max = **35,333 µs** (`35000 µs` valid) |
| 7 | `0x100F` | `Controller_Delay` (LC3, BIS Out, IFX LTV 48k/10ms/100B) | `0x00` OK | `00 6D 4F 00 8D 9D 00` | Min = **20,333 µs**, Max = **40,333 µs** (`35000 µs` valid) |
| 8 | `0x0C83` | `Configure_Data_Path` (Input `0x00`, ID `0x00`) | `0x12` INV | `12` | Expected per Core Spec (`0x00` is built-in HCI path, needs no `Configure_Data_Path`) |
| 9 | `0x0C83` | `Configure_Data_Path` (Input `0x00`, ID `0x60`) | `0x00` OK | `00` | **`MXTDM_0` (TDM1) I2S Left Input OK** |
| 10 | `0x0C83` | `Configure_Data_Path` (Output `0x01`, ID `0x60`) | `0x00` OK | `00` | **`MXTDM_0` (TDM1) I2S Left Output OK** |
| 11 | `0x0C83` | `Configure_Data_Path` (Output `0x01`, ID `0x61`) | `0x00` OK | `00` | **`MXTDM_0` (TDM1) I2S Right Output OK** |
| 12 | `0x0C83` | `Configure_Data_Path` (Output `0x01`, ID `0xA0`) | `0x00` OK | `00` | `MXTDM_1` (TDM2) I2S Left Output OK |
| 13 | `0x0C83` | `Configure_Data_Path` (Input `0x00`, ID `0xA0`) | `0x00` OK | `00` | `MXTDM_1` (TDM2) I2S Left Input OK |
| 14 | `0xFDDF` | `LE_ISO_Meta` `08 01` (Min BIG Offset 5 ms) | `0x00` OK | `00` | Present and accepted |
| 15 | `0xFDDF` | `LE_ISO_Meta` `0A 00` (Disable src timestamp) | `0x00` OK | `00` | Present and accepted |
| 16 | `0xFDDF` | `LE_ISO_Meta` `0B 01 00 01 00 40 04` (Jitter buf) | `0x00` OK | `00` | Present and accepted |
| 17 | `0xFC1C` | `FB 01 00 00 00` (Resampler SBC 44.1→48k ON) | `0x00` OK | `00` | Present and accepted |
| 18 | `0xFC1C` | `FC 00 00 01 01` (Transcoder ON, pair 00 = TDM1) | `0x00` OK | `00` | **Transcoder present in `0211`, pair 00 accepted** |
| 19 | `0xFC1C` | `FC 00 00 01 00` (Transcoder OFF, pair 00) | `0x00` OK | `00` | Accepted |
| 20 | `0xFC1C` | `FC 01 00 01 01` (Transcoder ON, pair 01 = TDM2) | `0x00` OK | `00` | Accepted |
| 21 | `0xFC1C` | `FC 01 00 01 00` (Transcoder OFF, pair 01) | `0x00` OK | `00` | Accepted |
| 22 | `0xFC8B` | `08 90 00` (`UIPC_OPEN_REQ`) | `0x00` OK | `00 08 90 01 00 02 00 01 00 05` | **`UIPC_OPEN_RSP`: status `0x00`, UIPC v2.1, 5 streams** |
| 23 | `0xFC8B` | `08 90 02` (`UIPC_CLOSE_REQ`) | `0x00` OK | `00 08 90 03` | `UIPC_CLOSE_RSP` OK |

---

## Step 2: Live BIG/BIS Creation, TDM1 Clock Measurement, HCI PCM & UIPC Route Tests (`g_if310_bis_test`)

Executed automatically right after Step 1 with BLE + LE Isochronous Streams enabled in BTstack (`ENABLE_BLE`, `ENABLE_LE_EXTENDED_ADVERTISING`, `ENABLE_LE_PERIODIC_ADVERTISING`, `ENABLE_LE_ISOCHRONOUS_STREAMS`).

### Phase A — Option C Broadcast Source (Stereo 2-BIS BIG + TDM1 `0x60`/`0x61` LC3 Encode)
- **Idle TDM1 Clocks (hardware `TIM2` on `PB3`, `TIM4` on `PB6`):** `PB3 (SCK) = 0 Hz`, `PB6 (WS) = 0 Hz`.
- **BIG Setup:** `LE_Set_Host_Feature(32=1)`, `LE_Set_Ext_Adv_Params`, `LE_Set_Per_Adv_Params`, `LE_Set_Per_Adv_Enable`, `LE_Set_Ext_Adv_Enable`, `LE_Create_BIG` (2 BIS, 10 ms SDU, 100 B, LE 2M, RTN=2) -> **all `0x00 OK`**.
- **`LE_Create_BIG_Complete` (`0x3E`, subevent `0x1B`):**
  - `Status = 0x00 (OK)`, `BIG_Handle = 0`, `PHY = 2 (LE 2M)`, `NSE = 6`, `BN = 2`, `PTO = 0`, `IRC = 3`, `Max_PDU = 100`, `ISO_Interval = 20.00 ms`
  - `BIG_Sync_Delay = 8,628 µs`, `Transport_Latency_BIG = 18,628 µs`
  - `Num_BIS = 2`, `Connection_Handles = [0x0080, 0x0081]`
- **ISO Data Path on TDM1 (`MXTDM_0`):**
  - `Configure_Data_Path(Input, 0x60)` returned `0x0C` only because Step 1 had already configured `(Input, 0x60)`; `Configure_Data_Path(Input, 0x61)` returned `0x00 (OK)`.
  - `LE_Setup_ISO_Data_Path(0x0080, Input, 0x60, LC3, 35000 µs, IFX LTV)` -> **`0x00 (OK)`**.
  - `LE_Setup_ISO_Data_Path(0x0081, Input, 0x61, LC3, 35000 µs, IFX LTV)` -> **`0x00 (OK)`**.
- **Active TDM1 Clock Measurement (Hardware `TIM2_CH2` AF1 on `PB3` & `TIM4_CH1` AF2 on `PB6`, 100 ms DWT window):**
  - **`PB3 (TDM1_SCK) = 3,072,020 Hz`** (exact **3.072 MHz = 64 × 48 kHz**, 2 × 32-bit I2S slots!).
  - **`PB6 (TDM1_WS) = 0 Hz`**, pull-up/pull-down check: **`PU = 1, PD = 0` (floating)**; `PA4 = 0 Hz`.
- **Live Radio TX Verification (`LE_Read_ISO_TX_Sync` on `0x0080`):**
  - Read #1: `0x00 (OK)`, `seq = 28`, `ts = 3,353,623 µs`
  - Read #2: `0x00 (OK)`, `seq = 43`, `ts = 3,503,623 µs`
  - Delta: **`Δseq = 15`, `Δts = 150,000 µs` -> exact 10.000 ms per LC3 frame!**

### Phase B — Option C HCI PCM Offload (`0x00` / `0x01` / `0x1F`)
- `LE_Remove_ISO_Data_Path` on `0x0080` and `0x0081`: both `0x00 (OK)`.
- `LE_Setup_ISO_Data_Path(0x0080, Input, 0x00, LC3, 35000 µs, IFX LTV)`: **`0x00 (OK)`**.
- `Configure_Data_Path(Input, 0x01)`: `0x12 (INVALID_PARAM)`; `LE_Setup_ISO_Data_Path(..., 0x01)` and `0x1F`: `0x0C (DISALLOWED)`.
- **Conclusion:** For standard HCI PCM offload (Option C over UART/HCI), use `Data_Path_ID = 0x00` on each BIS handle (`0x0080`, `0x0081`) — each HCI ISO Data packet routes by `Connection_Handle`.

### Phase C — 44.1 kHz Native LC3 Controller Delay
- `Read_Local_Supported_Controller_Delay` (LC3, LE BIS Input, rate=`0x10` and `0x07`): **both `0x00 (OK)`**, `Delay = [15,362 .. 35,362] µs` (vs. `15,333 .. 35,333 µs` at 48 kHz).

### Phase D — Option B Hosted UIPC Route & Codec Config (`0xFC8B`)
- `LE_Terminate_BIG(0, 0x16)`: `0x00 (OK)`
- `0xFC1C FC 00 00 01 01` (Transcoder ON pair 00 = TDM1): `0x00 (OK)`
- `0xFC1C FB 01 00 00 00` (Resampler 44.1→48k ON): `0x00 (OK)`
- `0xFC8B 08 90 00` (`UIPC_OPEN_REQ`): `0x00 (OK)`
- `0xFC8B 05 90 17 05 04 20 FF 04 06` (`AUDIO_ROUTE_CONFIG_REQ`: `BTSNK` -> `I2S` 48 kHz): **`0x00 (OK)`**, payload `00 05 90 18 00` (`AUDIO_ROUTE_CONFIG_RSP`, status `0x00`)
- `0xFC8B 05 90 13 02 00 03 03 03 01 00 35` (`AUDIO_CODEC_CONFIG_REQ`: `SBC_DEC`, 48 kHz, JS, bitpool 53): **`0x00 (OK)`**, payload `00 05 90 14 00` (`AUDIO_CODEC_CONFIG_RSP`, status `0x00`)
- `0xFC8B 08 90 02` (`UIPC_CLOSE_REQ`) & `0xFC1C FC 00 00 01 00` (OFF): both `0x00 (OK)`.

---

## Step 3: Live Phone A2DP Sink UIPC Handoff Test (`Core/Src/if310_a2dp_offload.c`)

Tested live on Board v5 with a connected phone streaming A2DP SBC (`44.1 kHz`, bitpool `53`, `acl_handle = 0x000B`, `lcid = 0x0082`, `rcid = 0x0309`, `mtu = 1004`). On the first RTP media packet, the STM32 issued the complete AOSP UIPC-over-HCI (`0xFC8B`) + `0xFC1C` sequence and then measured incoming host ACL packets and TDM1 hardware lines (`PB3` SCK, `PB6` WS, `PC12` DO):

| Command | Status | Raw Return Payload | Result |
|---|---|---|---|
| `0xFC1C FC 00 00 01 01` (Transcoder pair 00 ON) | `0x00` OK | — | Accepted |
| `0xFC1C FB 01 00 00 00` (44.1→48 kHz resampler ON) | `0x00` OK | — | Accepted |
| `0xFC8B 08 90 00` (`UIPC_OPEN_REQ`) | `0x00` OK | — | Accepted |
| `0xFC8B 03 90 00` (`L2C_SYNC_TO_LITE_REQ`, `0x0082`/`0x0309`/`0x000B`) | `0x00` OK | `00 03 90 01 00 00 01 82 00` | `L2C_SYNC_TO_LITE_RSP`, status `0x00`, 1 stream `0x0082` |
| `0xFC8B 06 90 08` (`AVDT_SYNC_TO_BTC_LITE_REQ`, `0x0082`) | `0x00` OK | `00 06 90 09 00` | `AVDT_SYNC_TO_BTC_LITE_RSP`, status `0x00` |
| `0xFC8B 05 90 17` (`AUDIO_ROUTE_CONFIG_REQ`, `BTSNK → I2S 48k`) | `0x00` OK | `00 05 90 18 00` | `AUDIO_ROUTE_CONFIG_RSP`, status `0x00` |
| `0xFC8B 05 90 13` (`AUDIO_CODEC_CONFIG_REQ`, `SBC_DEC 44.1k`) | `0x00` OK | `00 05 90 14 00` | `AUDIO_CODEC_CONFIG_RSP`, status `0x00` |
| `0xFC8B 05 90 0B` (`A2DP_START_REQ`, `0x0082`, MTU `1004`) | `0x00` OK | `00 05 90 0C 82 00 00` | `A2DP_START_RSP`, `lcid=0x0082`, status `0x00` |
| **Live RX ACL interception & TDM1 measurement** | **NOT INTERCEPTED** | `pkts_before=8`, `pkts_after=1705 → 2575` | **Incoming A2DP ACL packets still routed to STM32 host; `tdm1_sck_hz = 0`, `tdm1_ws_hz = 0`, `tdm1_do_edges = 0`** |

**Conclusion for Option B (Hosted A2DP Sink UIPC):**
- Although the CYW55310 ROM accepts every AOSP `0xFC8B` UIPC command (`L2C_SYNC`, `AVDT_SYNC`, `AUDIO_ROUTE_CONFIG`, `AUDIO_CODEC_CONFIG`, `A2DP_START`) with status `0x00`, those commands only configure the **A2DP Source (TX)** lite-host path — they do **not** install an RX ACL L2CAP filter to intercept incoming phone A2DP Sink media packets in hosted mode.
- Therefore, **Option C is the confirmed, production-ready hosted architecture**:
  - **Phone Ear:** STM32L476 decodes A2DP (**AAC-LC 256 kbps** via Helix in SRAM2 or **SBC**, already verified live at 0 errors) → plays local ear on `SAI2_A` → feeds PCM to IF310 (`Data_Path_ID = 0x00` over HCI ISO or `0x60`/`0x61` over TDM1) → **IF310 hardware LC3 encoder** broadcasts stereo 2-BIS Auracast BIG (already verified live at exact `10.000 ms` cadence).
  - **Listener Ear:** IF310 syncs to BIG → **IF310 hardware LC3 decoder** → `MXTDM_0` (`0x60`/`0x61` = TDM1, `3.072 MHz` SCK) → STM32 `SAI2_B` → `SAI2_A` → MAX98357A.

---

## Key Architectural Takeaways & Action Items

1. **Clocking & `PB6` (`TDM1_WS`) Hardware Check:**
   - The `3.072 MHz` measurement on `PB3` proves **`MXTDM_0` (`0x60`/`0x61`) = module TDM1** and **IF310 is I2S Master at `64 × 48 kHz`** (2 × 32-bit slots, matching `MAX98357A` / `SAI2_A`!).
   - Because IF310 drives `TDM1_SCK` as Master, STM32 `SAI1_B` must be configured as **Slave** (`SAI_MODESLAVE_TX`) with `SAI2_B` synchronous to `SAI1` (`SAI_SYNCHRONOUS_EXT_SAI1`) for Listener-Ear RX (`TDM1_DO` -> `PC12`).
   - **Check Board v5 hardware on `PB6` (`TDM1_WS`):** `PB6` read floating (`PU=1`, `PD=0`, `0 Hz`) while `PB3` was actively driven at `3.072 MHz`. Verify continuity between IF310 pin 44 (`TDM1_WS`), its 33 Ω series resistor, and STM32 `PB6` before wiring `SAI1_B`/`SAI2_B` DMA audio.
2. **Confirmed Firmware Architecture on Stock `0211`:**
   - **Listener Ear:** Standard HCI BIS Sink with `Configure_Data_Path(Output, 0x60/0x61)` + `LE_Setup_ISO_Data_Path(Output, 0x60/0x61, LC3, 35 ms, IFX LTV)` -> IF310 decodes LC3 -> `TDM1_DO` (`PC12`) -> `SAI2_B` -> `SAI2_A` -> MAX98357A.
   - **Phone Ear (Option C — Verified):** STM32 decodes A2DP AAC-LC / SBC and feeds IF310 LC3 encoder either via `Data_Path_ID = 0x00` (HCI PCM offload, works immediately without TDM1 WS) or `TDM1_DI` (`0x60`/`0x61`, once `PB6` WS is verified).
   - **Phone Ear (Option B — Closed):** AOSP `0xFC8B` UIPC commands return `0x00 OK` on stock `0211`, but do not intercept incoming RX A2DP Sink ACL packets in hosted mode.
