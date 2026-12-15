# AAC vs SBC from the iPhone (phone ear)

Researched and measured 15./16.10.2026. Codec costs come from cycle-accurate-ish emulation of the real codecs on a Cortex-M4F (method at the end), quality from PEAQ on music excerpts, iPhone behaviour from Apple's guidelines and BlueKitchen. Code and raw results: `aac-research.zip` (sent in chat); LATM parser also in project docs (`claude/a2dp_aac_latm.c/.h`).

## Short answer
- **Keep SBC (bitpool 53) as the baseline.** SBC is mandatory anyway; AAC would be a second A2DP endpoint you can add later without changing hardware.
- AAC gains little here: everything the listener ear and other Auracast listeners hear is re-encoded to LC3, and with LC3 in the chain SBC and AAC measured the same at 100/120 octets. Only the phone ear's own A2DP playback could get the (small) AAC benefit.
- AAC costs on the STM32: **+8.4 MHz** (Helix 21.2 vs SBC 12.8 MHz), **+26 KB RAM, +46 KB flash**, a LATM parser (written and tested tonight), **~55 ms more codec delay**, and an AAC patent licence if you ever sell it.
- If you want AAC later, the cheapest route is the IF310 itself (AAC decoder in ROM) when you run Infineon's embedded app. Hosted: Helix + `a2dp_aac_latm.c`.
- **More important than AAC (found with the same measurements):**
  1. Software LC3 encoding of 2 × 48 kHz BIS needs **47–71 MHz** on the L476: it does not fit next to A2DP decode + resampling. The IF310 must encode LC3 (option C, or A/B).
  2. 44.1 → 48 kHz resampling costs **11–16 MHz** in software (ST's own SRC441: 14–21 MHz). Let the IF310 do it if its LC3 input path allows.
  3. Infineon's LE Audio Player caps SBC at **bitpool 35**: measurably worse than 53 in PEAQ, set it to 53.

## What the iPhone sends
| | SBC | AAC |
|---|---|---|
| When | sink offers only SBC | sink offers an AAC endpoint (Apple: "Accessories should use the AAC codec in addition to SBC") |
| Format | 44.1 kHz, stereo, **bitpool 2–53, "should support 53"** → with 16 blocks / 8 subbands ~119-byte frames, ~328 kbps | **MPEG-2 AAC LC, 44.1 kHz, 2 ch, bit rate 264,630 bps, VBR**, suggested L2CAP MTU 885 B |
| Frame | 128 samples (2.9 ms) | 1024 samples (23.2 ms), max 768 B per frame (= 264,630 × 1024 / 44,100 / 8) |
| Packets | RTP + 1-byte SBC header + n frames | RTP + LATM AudioMuxElement with in-band StreamMuxConfig (Android and PipeWire decode it as `TT_MP4_LATM_MCP1`) |
- iOS uses 44.1 kHz even when the sink advertises 48 kHz only (BlueKitchen, iOS 18). So 44.1 → 48 kHz conversion is needed with both codecs.
- The sink decides: register only the SBC endpoint → iPhone sends SBC. Register SBC + AAC → iPhone sends AAC.

## Quality (PEAQ basic, ODG: 0 = transparent, −1 = perceptible but not annoying)
Chain: original 44.1 kHz → link codec → soxr 48 kHz → LC3 (2 mono BIS, 10 ms). Mean of 3 music excerpts (drum & bass, jazz, string orchestra; sources are Vorbis files from librosa's example data) and the synthetic test signal separately. AAC = Fraunhofer FDK at 256 kbps (Android's encoder, stand-in for Apple's).

| Chain | Music mean | Synthetic |
|---|---|---|
| SBC bp53 only (phone ear direct) | −0.91 | −0.03 |
| AAC 256k only (phone ear direct) | −0.71 | −0.06 |
| SBC bp35 only | −0.91 | −0.36 |
| LC3 100 / 120 / 155 only | −0.88 / −0.62 / −0.55 | −0.38 / −0.24 / −0.05 |
| SBC bp53 → LC3 100 / 120 / 155 | −0.93 / −0.68 / −0.66 | −0.40 / −0.26 / −0.14 |
| AAC 256k → LC3 100 / 120 / 155 | −0.93 / −0.66 / −0.46 | −0.43 / −0.30 / −0.13 |
| SBC bp35 → LC3 100 / 120 / 155 | −1.17 / −1.03 / −0.94 | −0.64 / −0.45 / −0.41 |

Reading:
- After LC3 at 100/120 octets, SBC bp53 and AAC are equal (difference ≤ 0.03). Only at 155 octets AAC came out ~0.2 better (two of three tracks).
- The LC3 rate matters more than the link codec: 100 → 155 octets is worth ~0.3–0.5 ODG.
- Bitpool 35 is ~0.3 ODG worse than 53 after LC3 (alone it scored oddly well on the jazz track: low bitpool drops the top subbands, and PEAQ penalises missing treble less than treble noise).
- Without LC3 (phone ear direct), AAC scored better than SBC on all 3 tracks (by 0.05, 0.44, 0.09).
- Caveats: peaqb is not a conformance-grade PEAQ, differences below ~0.3 ODG are not reliable, and a few tandem results scored better than the single codec (lowpass effects), which is not physically meaningful. The FDK encoder low-passes at ~17–18 kHz at 256 kbps; Apple's keeps more top end.

## CPU and memory on the STM32L476 (Cortex-M4F)
`arm-none-eabi-gcc 13.2.1`, newlib-nano. MHz needed for real time at zero flash wait states (code/tables in zero-wait memory). The "flash 4 WS" column models 80 MHz with the ART cache (1 KB I-cache, 256 B D-cache, prefetch).

| Job | Config | MHz (0 WS) | Worst frame | Flash 4 WS | Flash | RAM |
|---|---|---|---|---|---|---|
| SBC decode (BTstack/bluedroid) | 44.1 kHz stereo, bp53 | **12.8** | 13.0 | 20.3 | 7 KB | 2.2 KB |
| SBC decode | 48 kHz, bp53 | 13.9 | 14.2 | 22.1 | 7 KB | 2.2 KB |
| AAC-LC decode (Helix, no SBR) | 44.1 kHz stereo, 256 kbps | **21.2** | 24.8 | 22.1 | 45.6 KB | 24.8 KB |
| AAC-LC decode | 320 kbps | 22.4 | 25.3 | 23.3 | | |
| LATM parser | per packet | < 0.1 | | | 1.5 KB | 1.5 KB |
| Resample 44.1→48 stereo | polyphase 48 taps (−72 dB), SMLAD | 16.2 | | 20.8 | 16 KB | 5.9 KB |
| Resample 44.1→48 stereo | 32 taps (−43 dB, worst spur −63 dBc) | 11.2 | | 14.3 | 11 KB | 5.7 KB |
| LC3 encode 2 BIS (liblc3) | 48 kHz, 100/120/155 oct, -O2 | 69–72 | 77 | 74–76 | 110 KB | 11.5 KB |
| LC3 encode 2 BIS | -O3 -ffinite-math-only | 57–59 | 63 | 62–64 | 127 KB | |
| LC3 encode 2 BIS | same, LTPF analysis off (the LTPF filter is inactive ≥ 110 octets anyway) | **47.5–49** | 54 | 51–53 | | |
| LC3 encode 2 BIS | 24 kHz 60 oct / 32 kHz 80 oct (-O3fm) | 35.7 / 44.0 | | | | |
| LC3 decode 1 BIS (listener ear) | 48 kHz, 120 / 155 octets | **14.0 / 14.5** | 17 | 15 | 94 KB | 10.8 KB |
| LC3 decode 1 BIS | 48 kHz, 100 octets (LTPF active) | 32.1 (-O3: 23.9) | 48 | 33 | | |

$$f_\text{needed} = \frac{\text{cycles}}{\text{frame}} \cdot \frac{f_s}{\text{samples per frame}}$$
e.g. AAC: $491{,}215 \cdot \tfrac{44{,}100}{1024} = 21.2\ \text{MHz}$.

Notes:
- **Flash placement matters for SBC:** its unrolled synthesis code (1.5 KB) plus DCT doesn't fit the 1 KB ART cache, so from flash at 4 WS SBC needs ~20 MHz. Put `SynthWindow80_generated` and `dct2_8` (~2 KB) in SRAM2 (0x10000000, zero wait) and it's back to ~13 MHz. Helix's loops mostly fit the cache (22 MHz from flash).
- LC3 decode at 48 kHz switches on the long-term postfilter below 110 octets (liblc3 `ltpf.c`), which doubles the decoder cost in liblc3. 120+ octets is cheaper to decode and sounds better.
- liblc3 calls newlib's `fmaxf`/`__fpclassifyf` (9 % of encode time); `-ffinite-math-only` inlines them.
- Cross-checks: ST SRC441 needs 14 MHz (standard) / 20.7 MHz (HQ) for stereo on M4. Nordic: LC3 ~30 % (encode) / ~15 % (decode) of the 128 MHz nRF5340 app core at 96 kbps. Helix AAC on an ARM7 at 54 MHz: up to 21 ms per 23 ms frame (mikrocontroller.net).
- Not included: BTstack, HCI UART DMA, SAI driver, drift compensation.

### Phone-ear STM32 load per architecture (0 WS, hot code in RAM)
| Architecture | SBC | AAC |
|---|---|---|
| A/B: IF310 decodes A2DP (embedded app / UIPC hand-off) | ~0 codec MHz | ~0 (IF310 ROM decoder; transcoder with AAC unverified) |
| C: STM32 decodes, IF310 encodes LC3 + resamples | 12.8 | 21.2 |
| C with resampling on the STM32 | 24–29 | 32–37 |
| D: everything on STM32 (2 BIS 48 kHz) | 72–99 | 80–109 → **doesn't fit 80 MHz** |

### Power
STM32L476 headline currents (DS10198 Table 4, VDD 1.8 V): run 112 µA/MHz, sleep 37 µA/MHz (Range 1). At fixed SYSCLK each MHz of codec load adds about
$$\Delta I \approx (112 - 37)\ \mu\text{A/MHz} = 75\ \mu\text{A per MHz}$$
- AAC instead of SBC: 8.4 MHz → +0.63 mA → +2.5 mW at the battery (3.9 mW/mA from `power-budget.md`) → phone ear 600 mAh / 10 mW: 16.3 h → ~15.9 h.
- Resampling on the STM32: 11–16 MHz → +0.8–1.2 mA → ~15.6–15.8 h.
- SBC hot code left in flash: +7.5 MHz → same order as switching to AAC.

## Latency
- SBC: 128-sample frames + 73 samples filter bank delay (measured) ≈ 4.6 ms at 44.1 kHz.
- AAC-LC: 1024-sample frames, algorithmic delay 2047 + 576 = 2623 samples (Fraunhofer) ≈ 59.5 ms at 44.1 kHz. AAC adds ~55 ms phone→ear, on top of the LC3 frame (10 ms + 2.5 ms look-ahead) and the BIG presentation delay.
- For video, send AVDTP delay reports (`a2dp_sink_delay_report()` in BTstack; Apple: ≤ 1000 ms, ≤ 1 update per second). iOS uses them for A/V sync.

## How AAC would be added
### Hosted (BTstack on the STM32)
- BTstack has the AAC signalling (`AVDTP_CODEC_MPEG_2_4_AAC`, `A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_MPEG_AAC_CONFIGURATION`, `avdtp_config_mpeg_aac_store()`) but no AAC decoder and no AAC path in `a2dp_sink_demo.c`.
- Steps: second stream endpoint (`MAX_NR_AVDTP_STREAM_ENDPOINTS 2`) with MPEG-2 AAC LC, 44.1 + 48 kHz, 1 + 2 channels, VBR (A2DP sink mandatory set, see ESP-IDF table) → on media packets: `a2dp_aac_rtp_payload()` → `a2dp_aac_latm_parse()` → Helix `AACSetRawBlockParams()` + `AACDecode()` → same PCM path as SBC.
- `a2dp_aac_latm.c/.h` (written tonight, 1.5 KB code, no malloc): handles audioMuxVersion 0/1, useSameStreamMux, otherData, CRC field, non-aligned payloads. Tested: FDK-encoded LATM packets (4 variants, CBR 256 k and VBR) → parser + Helix matches FDK's own LATM decoder at 82.8 dB SNR, max 2 LSB; 400k fuzzed packets under ASan/UBSan without errors. Not tested against a real iPhone capture yet: do that first on the DVK.
- Decoder choice: Helix (fixed point, RPSL licence, AAC-LC only here). FDK-AAC is far bigger and C++. faad2 is GPL. ESP-IDF's AAC sink example uses Espressif's binary decoder.

### Embedded (Infineon app on the IF310)
- CYW55310 ROM contains an Ittiam eAAC+ decoder (`ia_eaacp_dec_*` in the patch symbol table).
- Headset/speaker example: `AAC_SUPPORT=1` → `-DWICED_BT_A2DP_SINK_MAX_NUM_CODECS=2 -DA2DP_SINK_AAC_ENABLED -DWICED_A2DP_EXT_CODEC=1`, needs 21,248 B + 8 KB.
- LE Audio Player: README says "Decodes SBC/AAC", code has `#ifdef A2DP_SINK_AAC_ENABLED` paths, but its Makefile hard-codes 1 codec and never sets the flag. Whether the transcoder (`list_host_sbc2lc3_transcoding`) takes AAC is unknown. Its SBC max bitpool is 35 (`BT_AUDIO_A2DP_SBC_MAX_BITPOOL`), raise to 53.

## Licensing (not legal advice)
- AAC: Via LA licenses makers of end-user AAC encoder/decoder products ($15,000 initial fee, $1,000 for small entities, plus per-unit royalties). Distributing AAC bitstreams is free. For a one-off personal build this isn't something you'd license; selling would need it.
- Helix: RealNetworks RPSL; the Arduino port notes commercial use still needs AAC licensing.
- SBC and LC3 come with Bluetooth (qualification needed for selling anyway).

## Consequences for the plan
1. Baseline for the phone ear is now option C (STM32 decodes A2DP, IF310 encodes LC3), not "SBC decode + LC3 encode on the STM32". Existing wiring supports it: STM32 SAI2_SD_A → TDM1_DI (input data path 0x60).
2. DVK test: can the IF310 LC3 input path take 44.1 kHz PCM and convert (ASRC / 0xFC1C FB)? If yes, no resampler on the STM32 (saves 11–16 MHz).
3. Listener ear: IF310 LC3 decode offload (0xA0) keeps the STM32 idle. Software decode is fine too (14 MHz at ≥ 120 octets).
4. Broadcast at 120 octets (48_4) or 155 (48_6) if the receivers you care about accept it: better sound, cheaper to decode than 100.
5. If running Infineon's app: bitpool 53.
6. AAC: later, optional, behind a build flag.

## Method
- Codecs compiled for Cortex-M4F (`-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard`, -O2 unless noted; -Os was 4–28 % slower for the codecs), run in Unicorn's Cortex-M4 model. Outputs bit-exact against native builds (SBC, AAC, LC3 with `-ffp-contract=off`).
- Cycle model per Cortex-M4 TRM: ALU/MUL/SMULL/SMLAD 1, MLA 2, LDR/STR 2 (1 when pipelined), LDM 1+N, taken branch +2, VMLA/VFMA 3, VDIV/VSQRT 14, VLDR 2. Expect ±20 %; it agrees with ST's SRC441 and Nordic's LC3 numbers within that.
- Test streams: bluedroid SBC encoder (bitpool 53/35, 44.1/48 kHz), ffmpeg AAC 256/320 kbps (with and without PNS/IS), FDK LATM for the parser; music-like synthetic signal (6 s) for CPU numbers.

## Sources
- Apple, Bluetooth Accessory Design Guidelines R7, A2DP tables: https://www.readkong.com/page/bluetooth-accessory-design-guidelines-for-apple-products-1636580
- Apple, Accessory Design Guidelines (delay reporting 10.10): https://www.bluetooth.com/wp-content/uploads/attachments/BluetoothDesignGuidelines.pdf
- BlueKitchen, "Turning Limitations into Opportunities" (iOS 44.1 kHz, Oct 2025): https://bluekitchen-gmbh.com/turning-limitations-into-opportunities-receiving-high-fidelity-music-over-bluetooth-and-usb/
- PipeWire `spa/plugins/bluez5/a2dp-codec-aac.c` (LATM MCP1, MTU-limited peak bitrate): https://gitlab.freedesktop.org/pipewire/pipewire
- Android `a2dp_aac_decoder.cc` (`aacDecoder_Open(TT_MP4_LATM_MCP1, 1)`): https://git.aicp-rom.com/packages_modules_Bluetooth.git/tree/system/stack/a2dp/a2dp_aac_decoder.cc
- ESP-IDF `a2dp_sink_stream_aac` example and A2DP API: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/bluetooth/esp_a2dp.html
- Fraunhofer, AES 116 "Guideline to audio codec delay": https://www.iis.fraunhofer.de/content/dam/iis/de/doc/ame/conference/AES-116-Convention_guideline-to-audio-codec-delay_AES116.pdf
- ST UM SRC441: https://www.st.com/resource/en/user_manual/dm00086326-sampling-rate-conversion-src441-library-software-expansion-for-stm32cube-stmicroelectronics.pdf
- STM32L476 datasheet (Table 4 currents): https://static.chipdip.ru/lib/157/DOC011157044.pdf
- Nordic DevZone, LC3 CPU load: https://devzone.nordicsemi.com/f/nordic-q-a/93487/lc3-software-codec-profiling-on-nrf5340/393936
- lc3-codec (Rust), nRF52840 decode time: https://github.com/ninjasource/lc3-codec
- mikrocontroller.net, ARM MP3/AAC player (Helix on ARM7): https://www.mikrocontroller.net/articles/ARM_MP3%2FAAC_Player
- Via LA AAC FAQ: https://www.via-la.com/?p=204
- Helix AAC (Arduino port, licence note): https://github.com/pschatzmann/arduino-libhelix
- Infineon `mtb-example-btstack-threadx-le-audio-player`, headset-speaker example, CYW55500A1 patch symbols (see `if310-vendor-commands.md`)
