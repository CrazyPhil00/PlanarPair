# IF310 audio offload: what BTstack and Infineon actually support

Checked 29.09.2026 against BlueKitchen BTstack master (GitHub) and Infineon's public AIROC stack/profile repos. Ezurio (Claudio Camilucci) referred SW questions to BlueKitchen.
Updated 15.10.2026: two Gemini reports checked against primary sources; then the vendor commands were found in Infineon's public LE Audio Player source. **Full command reference: `if310-vendor-commands.md`.**
Updated 16.10.2026: codec CPU costs measured (emulated Cortex-M4F) → the plan baseline changes, see "Consequence for the plan".
Forum question 1279068 (hosted-mode command sequence for the A2DP → LC3 → BIS path) posted 15.10.2026. Updated 27.10.2026: Shankar_Ganesh (Infineon) answered with the field layout of the transcoding and up-sampling VSCs, to be issued "from host"; A2DP hand-off not answered (details in `if310-vendor-commands.md`, "Infineon answer").

## BlueKitchen BTstack
- Official port since v1.8.1: `port/stm32-f4discovery-cyw55310` (STM32F407 Discovery + Vela IF310 DVK). USART3 with RTS/CTS, BT_REG_ON on a GPIO, PatchRAM downloaded automatically (ENABLE_AIROC_DOWNLOAD_MODE). PatchRAM = Ezurio `CYW55500A1_001.002.032.0211.0125.hcd` (github.com/Ezurio/ifx_flasher). Builds all classic + LE examples incl. a2dp_sink_demo and le_audio_broadcast_source.
- DVK switch S10 "TDM1 vs. RP2040" is set to RP2040_TDM1 in the port README. Check the DVK manual before probing TDM1 on the header.
- LC3 offload for Infineon since v1.8 (`ENABLE_LC3_OFFLOAD_AIROC`), src/hci.c: `IFX_DATA_PATH_ID 0xA0 // TDM1 - second TDM unit`; init sends `HCI_Configure_Data_Path(output, 0xA0)` and `(output, 0xA1)` with empty vendor config. Per Infineon's encoding 0xA0/0xA1 = MXTDM_1 in I2S mode, left/right channel. Only CIS output uses an offload config; BIG create / BIG sync hard-code data path 0 + transparent.
- No A2DP decode offload in BTstack.

## Infineon side (verified)
- CYW55310 = die 55500A1, same as CYW55513 (Infineon BSP TARGET_KIT-CYW55310-EVAL).
- **"AIROC LE Audio Player" is public**: `Infineon/mtb-example-btstack-threadx-le-audio-player`, ModusToolbox EMBEDDED app (runs on the chip with Infineon's stack). `AUDIO_TRANSCODING=1` = A2DP sink (SBC, AAC optional) → LC3 → unicast or Auracast broadcast (mono/stereo, 1-2 BIS). Target CYW955513EVK-01 (no flash, runs from RAM).
- DougK's thread bytes are exactly the player's: `0xFC1C FC 01 00 01 01` = "routing, select Transcoding" (MXTDM pair 1, L ch 0, R ch 1, enable); `0xFC1C FB 01 01 00 00` = "Enable 44.1 to 48K sample rate". So DougK most likely ran the embedded player, not hosted.
- **Infineon answer (forum 1279068, 27.10.2026):** `0xFC1C FC <pair 00/01> <slot L> <slot R> <en>` and `0xFC1C FB <SBC 44.1→48> <HFP 8→16> <invert clock> 00`, issued "from host". Pair is selectable → pair 00 (MXTDM_0 = module TDM1, the pins board v5 wires to the STM32). Broadcasting AND local TDM output at the same time: "something we have to test and confirm".
- Data path ID encoding `(interface << 5) + slot`, 0x60/0x61 = MXTDM_0 I2S, 0xA0/0xA1 = MXTDM_1 I2S, 0x00/0x01/0x1F = PCM over HCI with LC3 in controller. Codec config uses an Infineon-specific LTV format (see command reference).
- Broadcast sink with controller LC3 decode → I2S is shown in `mtb-example-btstack-threadx-le-audio-headset` (standard HCI commands only).
- Infineon's hosted Linux A2DP sink decodes SBC on the host (ALSA). Public VSC document still "in-progress" (forum thread 1255197, Aug 2026).
- iPhones use 44.1 kHz even if the sink advertises 48 kHz only (BlueKitchen blog, Oct 2025, iOS 18). The transcoder has a 44.1→48 kHz resampler command.
- LE Audio Player limits SBC to max bitpool 35 (iPhone offers 53; PEAQ ~0.3 ODG worse after LC3). AAC code exists under `A2DP_SINK_AAC_ENABLED` but the Makefile never enables it.

## Open (test on DVK)
- Hosted hand-off of the A2DP stream to the controller: UIPC over HCI (0xFC8B, AOSP format) handler exists in CYW55310 ROM, but sink-side acceptance is unverified. Not answered by Infineon yet (follow-up question).
- Whether Ezurio's 0211 PatchRAM contains the transcoder (Infineon hosted firmware 0296 has the same version as the embedded patch that does).
- MXTDM_0/1 ↔ module TDM1/TDM2 pins (likely MXTDM_0 = TDM1, MXTDM_1 = TDM2). Whether the transcoder also outputs the local channel on MXTDM (Infineon: not confirmed, they have to test).
- Whether the LC3 encode input path (data path 0x60 / 0x00) accepts 44.1 kHz PCM and converts to 48 kHz in the controller (would save 11–16 MHz of resampling on the STM32). The FB up-sampler is described as "SBC 44.1 to 48 kHz", so it may only apply to the transcoder path, not to PCM input in option C.

## Not verified / wrong in earlier AI reports
- Gemini report 1: "Thread 1268478 is NDA-gated" (false). "MXTDM configured via Vendor_Specific_Config bytes BTstack sends" (false, length 0). "Advertise 48 kHz only" (spec requires 44.1 + 48 for an SBC sink, iOS ignores it). Power/effort numbers invented.
- Gemini report 2: "0xFC1C = HCI_Configure_Data_Path" (false; 0xFC1C = Write_SCO_PCM_Int_Params, Configure_Data_Path = 0x0C83). Data path claims attributed to an Ezurio app note that says nothing about it. "headset-speaker uses BlueKitchen BTstack" (false). "Just send the byte strings" (meaning was unknown then; now known, but the A2DP hand-off is still needed hosted).
- Qwen reports 1–2: "Configure Data Path = 0x2017, LE_Setup_ISO_Data_Path = 0x2027" (false: 0x0C83 / 0x206E). "0xA0 = TDM1" (MXTDM_1 = module TDM2 pins). "BIS solved via transparent path" (transparent = software LC3 on the STM32, encode doesn't fit). WICED HCI group 0x14 is for embedded apps only, not hosted. Infineon/btstack is AIROC BTSTACK, not a fork of BlueKitchen. btsdk-audio route matrix is for CYW207xx, not 55500A1. "Hosted-mode capture" is not useful: in hosted mode we are the host.
- My own inference (15.10): "FB third byte = target rate" was wrong; it is the HFP 8→16 kHz switch (Infineon, 27.10).

## Consequence for the plan
1. ~~Baseline: host path (SBC decode + LC3 encode on STM32).~~ Measured 16.10.2026: LC3 encode of 2 × 48 kHz BIS in software needs 47–71 MHz on the L476, plus SBC decode 12.8 MHz and 44.1→48 kHz resampling 11–16 MHz → does not fit 80 MHz. **New baseline = option C** (STM32 decodes SBC, IF310 encodes LC3). Must still handle 44.1 kHz.
2. Listener ear upgrade (now fully specified, standard HCI): BIS sink with output data path 0x60/0x61 (board v5: TDM1 pins; 0xA0/0xA1 = TDM2), Infineon codec config, 35 ms controller delay → IF310 decodes LC3 → I2S → STM32 SAI → amp. Patch BTstack's BIG sync data path setup. (Software LC3 decode on the STM32 also fits: 14 MHz at ≥ 120 octets, 24–32 MHz at 100 octets.)
3. Phone ear, option A (public, proven by Infineon): run an embedded app based on the LE Audio Player (`AUDIO_TRANSCODING=1`) on the IF310, downloaded from the STM32 into RAM at boot. STM32 becomes the controlling MCU (WICED HCI) instead of the BT host for that ear. Raise SBC max bitpool to 53. Change transcoder pair to 00 for board v5.
4. Phone ear, option B (keep BTstack hosted): send the player's VSCs (`FC 00 00 01 01`, `FB 01 00 00 00`) + HCI-offload BIS data path, plus the A2DP hand-off (UIPC over HCI, or whatever Infineon names). Infineon's "issue from host" makes this more plausible. Test on DVK first. Local playback on the phone ear itself is still unconfirmed in this mode.
5. Phone ear, option C (baseline, fully standard): STM32 decodes SBC, sends PCM over TDM (input data path 0x60 via SAI1_SD_B → TDM1_DI, board v5) or HCI (0x00/0x01), controller encodes LC3.
6. AAC: optional later (+8.4 MHz with Helix in option C, or the IF310 ROM decoder in option A).
