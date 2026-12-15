# IF310 DVK test plan: offload, transcoder, UIPC

Written 15/16.10.2026. Goal: find out on the Vela IF310 DVK which of the offload paths work in HOSTED mode (BTstack), before committing the firmware architecture.
Code: `btstack-airoc-bis-offload.patch` (applies cleanly to BTstack master e385539 and develop 5a61536), `btstack_airoc_uipc.h` (experimental). Compiled with the posix-h4 port, both with and without `ENABLE_LC3_OFFLOAD_AIROC`, with BTstack's -Werror flags. Encoder for Infineon's codec config unit-tested against Infineon's byte layout.

## What the patch contains
- `src/gap.h`, `src/hci.c`: optional per-BIS `offload_config[MAX_NR_BIS]` in `le_audio_big_params_t` (broadcast source) and `le_audio_big_sync_params_t` (broadcast sink). If set, `HCI_LE_Setup_ISO_Data_Path` uses its data path ID, codec (LC3), controller delay and codec config instead of HCI transparent. Same idea as BTstack's existing CIS offload. Also fixes a missing `/* fall through */` in BTstack's AIROC init code (breaks -Werror builds with ENABLE_LC3_OFFLOAD_AIROC).
- `chipset/bcm/btstack_airoc_lc3_offload.h`: data path ID macros (`(interface << 5) + slot`) and `btstack_airoc_lc3_offload_config_init()` that builds Infineon's codec config bytes (48 kHz/10 ms/100 octets → `03 01 20 00 02 02 02 03 04 64 00`).
- `example/le_audio_broadcast_sink_lite.c`: with `ENABLE_LC3_OFFLOAD_AIROC`, BIS #1 → data path 0xA0 (MXTDM_1 I2S left), BIS #2 → 0xA1 (right). The controller decodes LC3 and outputs PCM on I2S.
- `example/airoc_vsc_probe.c`: sends each command once and prints status + return parameters.

## Setup (laptop + DVK, no STM32 needed)
1. DVK: S12 → RP2040 (USB serial to the IF310 HCI UART), or FTDI cable per BTstack port README. For TDM probing set S10 (TDM1) / S14 (TDM2) to the external headers: J9/J17 (3.3 V via level shifters, direction S9/S13) or J33/J41 (1.8 V direct).
2. Build:
   ```
   git clone https://github.com/bluekitchen/btstack.git && cd btstack
   git apply btstack-airoc-bis-offload.patch
   cd port/posix-h4 && mkdir build && cd build
   cmake .. -DCMAKE_C_FLAGS=-DENABLE_LC3_OFFLOAD_AIROC
   make airoc_vsc_probe le_audio_broadcast_sink_lite le_audio_broadcast_source_lite
   ```
   CMake downloads the IF310 PatchRAM (Ezurio CYW55500A1_001.002.032.0211.0125.hcd) into the build folder.
3. Run `./airoc_vsc_probe -u /dev/ttyACM0 -d` (‑d = AIROC download mode; press RESET (S2) when asked; if download mode is not entered, try holding S3 "Recovery" (DVK guide: "program the IF310 over HCI UART") while pressing S2. BTstack ignores the status of its init-time Configure_Data_Path, so the probe still runs if 0xA0 is rejected.

## Test 1: probe (one evening)
Read each line's status: 0x00 OK, 0x01 unknown command, 0x0C disallowed, 0x11 unsupported, 0x12 invalid parameters.
| # | Command | What it tells you |
|---|---|---|
| 1-6 | Read Local Supported Codecs v2, Codec Capabilities, Controller Delay (LC3, BIS/CIS, in/out) | Whether the firmware offers LC3 on LE BIS (transport bit 3) for input (encode) and output (decode), and the allowed controller delay range |
| 7-9 | Configure Data Path input 0x00, input 0x60, output 0xA0 | Which vendor data paths exist (0x60 = MXTDM_0/TDM1 pins, 0xA0 = MXTDM_1/TDM2 pins) |
| 10-12 | 0xFDDF sub-codes 08/0A/0B | LE ISO meta command present in hosted firmware |
| 13 | 0xFC1C FB 01 01 00 00 | Resampler 44.1→48 kHz present |
| 14-15 | 0xFC1C FC 01 00 01 01 / …00 | Transcoder present in this PatchRAM (0211). If 0x12/0x11: try Infineon's newer hosted firmware 0296 (ask Ezurio for an IF310 build first, RF config differs per module) |
| 16-17 | 0xFC8B UIPC open / close | UIPC-over-HCI tunnel usable hosted. OK + UIPC_OPEN_RSP (status, version, num_streams) = hosted A2DP hand-off may be possible |

## Test 2: listener ear, controller LC3 decode → I2S (most likely to work)
- Source: second board with `le_audio_broadcast_source_lite`, an Auracast transmitter, or an Auracast-capable phone.
- Run `./le_audio_broadcast_sink_lite -u /dev/ttyACM0 -d`. Expect "BIS #1: LC3 decode in controller -> data path 0xa0" and BIG sync established, no ISO packets on HCI.
- Logic analyzer on TDM2 (module pins 29 SCK, 30 WS, 32 DO): expect WS = 48 kHz, SCK = 1.536 MHz (32 × fs, fixed per IF310 datasheet for A2DP I2S; LE path may differ), data on DO. Record who drives SCK/WS (IF310 master?).
- If nothing on TDM2: check TDM1 (43-47) and try data path 0x60 instead of 0xA0 (edit `AIROC_DATA_PATH_ID_MXTDM1_I2S_LEFT` in the example).

## Test 3: broadcast source with controller encode (fallback C)
- Configure input data path, then set `big_params.offload_config[i]` with data path 0x60 (MXTDM_0 I2S, PCM in on TDM1 DI pin 43) or 0x00/0x01 (PCM over HCI). Feed a 1 kHz sine, receive with test 2 or a phone. Not wired into an example yet.

## Test 4: transcoder hosted (option B), only if test 1 #14 and #16 are OK
- With `a2dp_sink_demo`: after the stream starts, send 0xFC8B sequence from `btstack_airoc_uipc.h` (UIPC_OPEN → L2C_SYNC_TO_LITE → AVDT_SYNC_TO_BTC_LITE → AUDIO_ROUTE_CONFIG (src 0x05 BTSNK) → AUDIO_CODEC_CONFIG (0x0002 SBC_DEC) → A2DP_START), then 0xFC1C FC 01 00 01 01 and 0xFC1C FB 01 01 00 00, then create the BIG with input data path 0x00/0x01 (+0x1F stereo) and LC3 offload config. Check each Command Complete; play from the iPhone; look at TDM2 and listen with test 2.
- Values from BTstack: `stream_endpoint->media_con_handle`, `->l2cap_media_cid`, remote CID of that L2CAP channel, `l2cap_get_remote_mtu_for_local_cid()`, SSRC from the first RTP header, SBC config from the AVDTP configuration event.

## Test 5: embedded transcoder (option A, proven by Infineon)
- ModusToolbox ≥ 3.6, `mtb-example-btstack-threadx-le-audio-player`, `AUDIO_TRANSCODING=1`. Target CYW955513EVK-01 is the same die (55500A1, 0 KB flash, 768 KB SRAM) as the CYW55310; DougK ran it on KIT-CYW55310-EVAL and the IF310 DVK. The CE manifest lists it for capability `cyw55513` only, so build with `make TARGET=…` instead of Project Creator if needed. Ezurio has BSP `TARGET_VELA_IF310_DVK` (github.com/Ezurio).
- Flash-less boards use `DIRECT_LOAD=1` (recipe-make-cat5): the build produces an .hcd/.hex download image loaded over HCI UART at each boot, the same mechanism BTstack uses for the PatchRAM. The IF310 DVK also has NOR flash/PSRAM.
- In headset/speaker mode (enabled by AUDIO_TRANSCODING) the A2DP sink route is `AUDIO_ROUTE_I2S` with `is_master = TRUE` (bt_hs_spk_audio.c): the chip decodes SBC and plays it out on I2S as clock master; transcoder uses MXTDM pair 1 (TDM2 pins). Check whether your channel appears on TDM2 while broadcasting.

## Clocking note for the PCB
- Current board: TDM2 → SAI1_A (PC3/PB9/PB10), SAI1_B → MAX98357A at 64 × fs from PLLSAI1. If the IF310 is I2S master at 32 × fs, SAI1_A (slave) and SAI1_B (master, own PLL) are two clock domains → needs drift compensation on the STM32.
- Better: IF310 MXTDM as SLAVE with STM32 SAI1_A as master (moderator: "The ASRC is automatically configured based on the TDM config and the OTA codec parameters" — suggests the IF310 absorbs the drift). Find out on the DVK how to select slave mode hosted (Configure_Data_Path vendor config is empty in BTstack).
- MAX98357A accepts BCLK = 32, 48 or 64 × LRCLK, no MCLK. A later revision could feed the IF310's TDM2 straight into the amp.

## Other facts gathered
- IF310 datasheet: TDM1 pins 43 DI, 44 WS, 45 MCK, 46 SCK, 47 DO; TDM2 pins 29 SCK, 30 WS, 31 MCK, 32 DO, 33 DI (TDM2 DI not used on our board). A2DP over I2S: stereo, 44.1/48 kHz, 16 bit, BCLK 32 × fs fixed.
- Radio current (3.3 V VBAT): LE 2M TX 15.3 mA, RX 10.3 mA; BR/EDR 2DH5 TX 19.7 mA, RX 9.3 mA.
- Wireshark decodes 0xFC1C as "Write SCO PCM INT Parameter" and does not know the routing values 0xFB/0xFC/4/5, so the field labels are misleading in logs.
- Infineon hosted stacks (AIROC btstack, PSoC Edge A2DP sink, Linux examples) decode SBC on the host; no public hosted A2DP-offload API.
- Infineon app notes behind myInfineon login: AN239631 "Bluetooth LE Audio Evaluation on AIROC CYW555xx devices" (covers Linux ARM host examples), "Getting started with Bluetooth LE Audio evaluation on CYW955513EVK-01" (embedded mode).
