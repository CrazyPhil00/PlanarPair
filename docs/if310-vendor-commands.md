# IF310 / CYW55310 vendor commands for LE Audio offload and A2DP→LC3 transcoding

Found 15.10.2026, extended overnight 15/16.10. Updated 27.10.2026 with Infineon's forum answer (see "Infineon answer"). Test plan: `claude/if310-dvk-test-plan.md`. Code: `claude/btstack-airoc-bis-offload.patch`, `claude/btstack_airoc_uipc.h`.
Sources: Infineon's public ModusToolbox code examples (same die as the CYW55310):
- `github.com/Infineon/mtb-example-btstack-threadx-le-audio-player` (= the "AIROC LE Audio Player"): `lepl_btmgr.c`, `lepl_isoc_offload.c`, `lepl.h`, `lepl_cap.c`, Makefile (`AUDIO_TRANSCODING=1`)
- `github.com/Infineon/mtb-example-btstack-threadx-le-audio-headset`: `lehs_offload.c` (broadcast sink, controller decode → I2S)
- `github.com/Infineon/audio-profiles-controls-module` (`bt_hs_spk_audio.c`, A2DP sink route config)
- `github.com/Infineon/mtb-pdl-cat5` (55500A1 headers, patch symbols), `mtb-hal-cat5` (TDM pin tables), `recipe-make-cat5` (DIRECT_LOAD)
- BSPs `TARGET_KIT-CYW55310-EVAL` (CYW55310IUBGT, die 55500A1, 0 KB flash, 768 KB SRAM) and `TARGET_CYW955513EVK-01` (CYW55513IUBG, die 55500A1, 0 KB flash, 768 KB SRAM) → same memory setup as our board.
- AOSP Broadcom libbt (LineageOS mirror, old `bt_vendor_brcm_a2dp.c`, `uipc_msg.h`), bluedroid `bt_types.h` for UIPC-over-HCI; Wireshark `packet-bthci_vendor.c` (Broadcom opcode names).
- Infineon community forum thread 1279068, answer from moderator Shankar_Ganesh (received by 27.10.2026): field layout of 0xFC1C FC and FB.

Important: the LE Audio Player is an EMBEDDED app (runs on the CYW55513/CYW55310 with Infineon's AIROC stack, PC controls it via WICED HCI/ClientControl). It sends the vendor commands below to its own controller with `wiced_bt_dev_vendor_specific_command()`, i.e. as normal HCI commands with OGF 0x3F.

## Infineon answer (forum 1279068, Shankar_Ganesh)
- "To enable transcoding please issue the following VSCs from host", given as H4 packets:
  - `01 1C FC 05 FC 00 00 01 01` = 0xFC1C, len 5: `FC` transcoding subcode, `00` TDM pair (00 or 01), `00` TDM slot for left, `01` TDM slot for right, `01` enable (00 = disable)
  - then `01 1C FC 05 FB 01 01 00 00` = 0xFC1C, len 5: `FB` up-sampling subcode, `01` SBC 44.1 → 48 kHz (0 = off), `01` HFP 8 → 16 kHz (0 = off), `00` invert clock, `00` reserved
- "Sending to peer and also send it over TDM is something we have to test and confirm." → broadcasting the transcoded stream AND outputting it locally on TDM at the same time is not confirmed by Infineon.
- Not answered: how the controller gets the A2DP media packets in hosted mode (UIPC / 0xFC8B or anything else), which firmware version is needed, what the TDM pair is used for when nothing is output locally, what "invert clock" applies to.
- Consequences:
  - The TDM pair is a parameter. LEPL uses pair 01 (MXTDM_1 = module TDM2 pins), Shankar's example pair 00 (MXTDM_0 = module TDM1 pins). Board v5 wires only TDM1 to the STM32 → use pair 00.
  - The FB third byte is the HFP 8→16 kHz switch, not a target rate (my earlier inference from DougK's `FB 01 02 00 00` was wrong; what 02 means there is unknown). LEPL's `FB 01 01 00 00` turns on both up-samplers. Only 44.1 → 48 kHz exists for SBC, so the transcoded broadcast is 48 kHz.
  - For our use (broadcast only, no HFP): `FB 01 00 00 00` should be enough.

## Vendor commands used by the LE Audio Player (verbatim bytes + Infineon's comments)
| Opcode | Params | Infineon comment / meaning |
|---|---|---|
| 0xFDDF (`LE_ISOCHRONOUS_CHANNELS_META_COMMAND`) | `08 01` | "Sub_Code (8 - Host Enforced Min BIG Offset of 5 ms)", enable |
| 0xFDDF | `0A 00` | "disable LE audio source timestamp" |
| 0xFDDF | `0B 01 00 01 00 40 04` | "jitter buffer as 1 * transport_latency + 0x04 * sdu_interval" |
| 0xFDDF | `09 lo hi` | "update CIG_Delay_Sync" (unicast only) |
| 0xFC1C (`HCI_OPCODE_WRITE_SCO_PCM_INT_PARAMS`) | `FC <pair> <slot L> <slot R> <en>` | "routing, select Transcoding". LEPL: `FC 01 00 01 01` (pair 1). Field layout confirmed by Infineon (forum 1279068), pair 00 or 01 |
| 0xFC1C | `FB <sbc> <hfp> <inv> 00` | Up-sampling: sbc 1 = SBC 44.1→48 kHz, hfp 1 = HFP 8→16 kHz, inv = invert clock, last byte reserved (Infineon, forum 1279068). LEPL: `FB 01 01 00 00` |
| 0xFC1C | `05 00 00 00 00` | SCO (HFP) routed to MXTDM pair 1 (value = pair + 4) |
| 0xFC22 (`HCI_OPCODE_WRITE_SCO_TS`) | `02` | SCO channel/slot number on MXTDM |
| 0xFDF9 | `03` | under `DISABLE_3M_PKT` |

Order at BT enable in transcoding build: FDDF 08 01 → FC1C FC 01 00 01 01 → FDDF 0A 00 → FDDF 0B … → FC1C FB 01 01 00 00 → FDF9 03 → (HFP) FC22 02, FC1C 05 00 00 00 00. Infineon's answer also gives FC first, then FB.
First byte of 0xFC1C = routing selector: 0 PCM, 1 transport, 2 codec, 3 I2S (classic Broadcom, AOSP/Wireshark), 4/5 = MXTDM0/1 (pair+4), 0xFB = resampler, 0xFC = transcoding. Wireshark shows 0xFC1C as "Write SCO PCM INT Parameter" and mislabels the new routing values.

## Data path IDs (lepl.h / lepl_isoc_offload.c / lehs_offload.c)
`Data_Path_ID = (Interface << 5) + slot` — for I2S slot 0 = left, 1 = right; `| 0x1F` = all channels (stereo).
| Interface | ID | Meaning |
|---|---|---|
| 0 | 0x00/0x01, 0x1F | HCI, PCM over HCI with LC3 codec in controller ("HCI offload"); LEPL configures 0x00/0x01 |
| 3 | 0x60/0x61 | MXTDM_0 in I2S mode (LEPL `ARIP_I2S_DATA_PATH_ID 0x60`) |
| 4 | 0x80+slot | MXTDM_0 in TDM mode |
| 5 | 0xA0/0xA1 | MXTDM_1 in I2S mode L/R (= BTstack's `IFX_DATA_PATH_ID 0xA0/0xA1`) |
| 6 | 0xC0+slot | MXTDM_1 in TDM mode |
Pins: mtb-hal-cat5 maps pins TDM1_* to TDM channel 0 (`TDM_STRUCT[0]`) and TDM2_* to channel 1 (`TDM_STRUCT[1]`); firmware names are 0-based ("MXTDM_1 = second TDM unit"). → MXTDM_0 = module TDM1 (43 DI, 44 WS, 45 MCK, 46 SCK, 47 DO), MXTDM_1 = module TDM2 (29 SCK, 30 WS, 31 MCK, 32 DO, 33 DI). Board v5: TDM1 → STM32 SAI1_B (TX) / SAI2_B (RX), TDM2 on test pads only. High confidence, confirm with logic analyzer.

## Controller codec config (Infineon format, NOT standard BAP values)
`03 01 <rate> 00 | 02 02 <dur> | 03 04 <octets_lo> <octets_hi>` with rate = `1 << (Hz/8000 - 1)` (48 kHz → 0x20, 24 kHz → 0x04, 16 kHz → 0x02), dur = BAP index + 1 (7.5 ms → 1, 10 ms → 2). Codec_ID `06 00 00 00 00` (LC3), Controller_Delay 35000 µs (`CTLR_DELAY`). The BASE in the advertising still uses the standard values. Encoder in the patch (`btstack_airoc_lc3_offload_config_init`) unit-tested against this layout.

## Sequences
- Broadcast source with transcoding (phone ear, LEPL): after Create BIG → `HCI_Configure_Data_Path(input, 0x00)` (+ `(input, 0x01)` for stereo) → `HCI_LE_Setup_ISO_Data_Path(bis, input, 0x00 | 0x01 | 0x1F, LC3, 35000, csc)`. No PCM is sent; the transcoder feeds the HCI-offload encoder input. Broadcast can be mono or stereo, 1 or 2 BIS.
- Broadcast sink, controller decode → I2S (listener ear, LEHS): `HCI_Configure_Data_Path(output, 0xA0)` / `(output, 0xA1)` → `HCI_LE_Setup_ISO_Data_Path(bis, output, 0xA0 | 0xA1 | 0xA0|0x1F, LC3, 35000, csc)`. Only standard HCI commands → implemented for BTstack in the patch. Board v5: use 0x60/0x61 (MXTDM_0 = TDM1 pins).
- A2DP sink in embedded headset/speaker mode (enabled by AUDIO_TRANSCODING): route `AUDIO_ROUTE_I2S`, `is_master = TRUE` (bt_hs_spk_audio.c) → the chip decodes SBC and plays it on I2S as master; drift control in the sink config (±300 ppm PI, 300 ms buffer, start at 50 %).

## The missing piece for hosted BTstack (phone ear)
Still open after Infineon's answer. In embedded mode the A2DP stream is handed to the controller's "lite host" internally (`wiced_audio_sink_configure`). Hosted, BTstack must hand over the L2CAP media channel. Classic Broadcom way = UIPC over HCI, opcode 0xFC8B (AOSP), payload = UIPC group (`0x9000|n`, little endian) + message (builders + layout in `btstack_airoc_uipc.h`, unit-tested):
- `08 90 00` UIPC_OPEN_REQ (expect UIPC_OPEN_RSP: opcode, status, version, num_streams)
- `03 90 00 …` L2C_SYNC_TO_LITE_REQ (quota, acl size, pbf, cong 02/00/04, num_stream 1, lcid, rcid, mtu, ACL handle, link quota, flushable) — 24 bytes
- `06 90 08 01 <lcid> <ssrc32>` AVDT_SYNC_TO_BTC_LITE_REQ
- `05 90 17 src src_sf out out_codec_sf out_i2s_sf eq` AUDIO_ROUTE_CONFIG_REQ (src 0x05 = BTSNK; out 0x20 = I2S; sf 0x03 = 44.1k, 0x04 = 48k, 0xFF = n/a; eq 0x06 = bypass)
- `05 90 13 02 00 sf ch blk sub alloc bitpool` AUDIO_CODEC_CONFIG_REQ (0x0002 = SBC_DEC; sf 0-3 = 16/32/44.1/48k; ch 0-3 = mono/dual/stereo/JS; blk 0-3 = 4/8/12/16; sub 0/1 = 4/8; alloc 0 = loudness, 1 = SNR)
- `05 90 0B <lcid> <mtu>` A2DP_START_REQ
CYW55310 ROM has `bthci_cmd_UipcOverHci` (0x00081ca9), `lite_host_handle_uipc`, `lite_host_proc_uipc_open`, `lite_host_proc_route_config_req`, `wiced_audio_sink_parse_rx_acl_data` (all ROM addresses → present hosted too). Transcoding functions (`lite_host_sync_enableTranscoding`, `iso_audio_hciOffloadTranscoding`, `list_host_sbc2lc3_transcoding`) are in the PATCH. Embedded patch version CYW55500A1_001.002.032.0296 = Infineon's hosted firmware `Infineon/bt-fw-ifx-cyw55500a1`. BTstack uses Ezurio's older `CYW55500A1_001.002.032.0211.0125.hcd`. The embedded patch binary is encrypted, so content cannot be compared → test on DVK. Infineon's own hosted stacks have no A2DP offload API.
Also in ROM: `bthci_cmd_vs_ReadSupportedVSCs`, `bthci_cmd_vs_ReadAudioRouteInfo`, `bthci_cmd_vs_WriteA2DPConnection`, `bthci_cmd_vs_isVscAllowed`.

## Embedded option details
- Flash-less boards build with `DIRECT_LOAD=1` (recipe-make-cat5 default): "building a download image to load directly to the RAM execution locations" (.hcd/_download.hex), loaded over HCI UART at each boot (like the PatchRAM).
- LE Audio Player is listed for capability `cyw55513`; KIT-CYW55310-EVAL BSP lacks that tag → build with `make TARGET=KIT-CYW55310-EVAL` (DougK did), or Ezurio's `TARGET_VELA_IF310_DVK`.

## Static analysis of Infineon binaries (16.10.2026, Qwen in OpenCode, not re-checked by me)
- `mtb-pdl-cat5` 55500A1 `patch.elf`: 16,518 absolute ROM symbols (names + addresses) and 2,086 patch functions, but all code sections are zero-filled. Real patch code is only in the encrypted `patch_fw.bin`. No ROM image is published. → OCF / parameter layout of `bthci_cmd_vs_WriteA2DPConnection`, `_ReadSupportedVSCs`, `_ReadAudioRouteInfo` cannot be found statically.
- The ROM has a VSC dispatch table `c_bthci_vsc_Handlers` (name + address in the symtab) and 244 `bthci_cmd_vs_*` handlers with addresses.
- Infineon hosted AIROC BTSTACK (`libbtstack.so`, arm64 Linux): 18 VSC call sites, all OGF 0x3F, none A2DP-offload related (no 0xFC8B, no transcoding, no lite host / UIPC symbols). Audio-related: 0xFC1C, 0xFC6D, 0xFD02, and `wiced_bt_set_a2dp_connection_priority` = **0xFD1A**. Hypothesis (unverified): 0xFD1A is handled by `bthci_cmd_vs_WriteA2DPConnection` (marks an ACL as A2DP for scheduling priority; not the media hand-off).
- `bt-fw-ifx-cyw55500a1` hosted firmware 0296 = same encrypted .hcd as the embedded patch, nothing readable.
- Conclusion: static path exhausted. Remaining routes: DVK tests, Infineon answer (forum 1279068, partly answered 27.10), or reading the dispatch table from a live chip.
- DVK idea (unverified, try last): Broadcom "Read RAM" VSC (classically 0xFC4D) on the address of `c_bthci_vsc_Handlers`. If the 55500A1 allows it hosted (`bthci_cmd_vs_isVscAllowed` suggests filtering), match the handler addresses from the symtab against the table entries → OCF of every vendor command, read-only. Only ever read, never Write RAM / Launch RAM outside the normal PatchRAM download.
