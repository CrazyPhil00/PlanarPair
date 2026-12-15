# DriverV3 acoustics and motor notes (09.11.2026, updated 17.11.2026)

## Measurement method — important caveat (17.11.2026)
- All REW measurements so far were taken with the headphone **held by hand in front of the HyperX QuadCast**, no sealed coupler. The bass (below ~200 Hz) therefore depends on how the cup was held; mids/treble comparisons are roughly usable.
- Planned: flat-plate coupler (stiff plate, small flush-mounted mic sealed with putty, pad pressed with a fixed 1–2 kg weight, non-perforated pads, press test for leaks). QuadCast (large side-address) is unsuitable for flush mounting → small electret / measurement mic.

## Measurements (REW, HyperX QuadCast, uncalibrated, hand-held, 256k sweep −12 dBFS)
- Reference: Superlux HD660 Pro (closed-back studio headphone), −8 dB at 100 Hz / −16 dB at 50 Hz in this setup (leak).
- Early tight-film V2 builds: essentially no output below ~130 Hz, peak ~180–200 Hz, treble +10…+25 dB above 3 kHz ("schrill"). Cup 2 ~20 dB quieter was the volume setting. Cup 1 open back: bass edge ~1 octave lower; cup 2 closed: hole 70–400 Hz, hotter treble.

### 15.11.2026: V3.1 coil, low tension, single magnet array, open back
- Mic gain 0.25 (was 0.82) → only shapes comparable. Above ~9–12 kHz near the noise floor.
- Relative to 1 kHz: +8.5 dB at 100 Hz, −11 dB at 50 Hz. Resonance peak **~185 Hz, +38 dB**. 500 Hz–5 kHz close to the Superlux; the 5–8 kHz stator peaks are gone.
- Tap test: **~180 Hz** (was 295 Hz) → the peak is the diaphragm, tension ≈ 0.37 of before; near the practical floor for 50 × 46 mm.

### 17.11.2026: V3.1 low tension, push-pull, open / closed (voice_back)
- **Open:** peak ~200 Hz, +36 dB; −28 dB at 60 Hz, +6 dB at 100 Hz; treble rolls off above ~6 kHz. At the same mic gain ~6.4 dB louder at 1 kHz than single-sided → magnet polarity is correct.
- **Closed with voice_back:** peak gone, 200 Hz–8 kHz flattest so far (+6 dB bump ~3 kHz), everything below ~180 Hz collapsed (into the noise floor).

### 17.11.2026: push-pull, mesh across the back + EQ (`..._meshback-eq.mdat`)
- EQ = EQ_pushpull_openback.txt (LSC 80 Hz +6 dB Q0.7, PK 191 Hz −21.9 dB Q1.53, PK 210 Hz −15 dB Q1.15) in Equalizer APO.
- Relative to 1 kHz: 40 Hz −17, **50 Hz −3, 60 Hz +1, 80 Hz +5, 100 Hz +8.5**, 150 Hz +9, 200 Hz −2.4, 300 Hz +0.5 → the 200 Hz peak is gone and bass now reaches ~50 Hz, above the Superlux in this setup.
- EQ alone (calculated on the plain open-back curve) explains the peak removal but only ~+3 dB at 60 Hz; the measured ~+26 dB more at 50–60 Hz is most likely a better seal/hold this time (hand-held), not the mesh.
- New dip ~3 kHz (−13 dB, was −5) — mesh or positioning, check with a sealed coupler. Treble above 8 kHz still low / near noise.

## Why the voice_back closed back fails (17.11.2026)
- STEP 17.11 (new Front/Fixture outline ≈ 77.2 × 95.3, centre (−0.655, −0.215), 8 perimeter screw holes Ø1.54 at (25.72, 29.44), (−26.59, −29.68), (−35.44, −0.12), (34.57, −0.12), (−0.43, 44.39), (−0.43, −44.63), (−26.59, 29.44), (25.72, −29.68)): `voice_back` = plate 66 × 51.7 × 4 mm on the Fixture's rear face (Y 11.69–15.69), pocket 50 × 46 × 2 mm, 6 holes Ø2.5.
- Air behind the film ≈ **11 cm³** → k_air ≈ 68 000 N/m vs ≈ 200 N/m soft film (~300×). System resonance ~3 kHz (bump in the closed measurement); the film barely moves below that.
- A second AI review ("carbon") reached the same 11 cm³ / air-spring conclusion; its FPC-coverlay assumption doesn't apply (coil is etched kitchen foil on 25 µm PET). Useful extras from it: check the 1.2 mm magnet ribs for bowing (straightedge), seal any holes through the film (alignment pins), Micropore tape as rear damping, non-perforated pads.

## Closed-back design decision (17.11.2026)
- User wants closed (no leakage to others). Best option in the model: **driver back open into the whole cup** (PCB on ≥3–5 mm standoffs, gaps around PCB/battery), **loose polyester fill**, cup sealed except **one Ø12 mm felt-covered vent** (tape for fully sealed).
- Model (soft film, push-pull, rel. 1 kHz at 40 Hz, good / leaky pad seal): voice_back −7 / −22; open into 70 cm³ cup sealed −7 / −20; **open into 70 cm³ + Ø12 felt vent +5 / −1**; BackChamber V2 + vent +5 / −2; open back −4 / −6. Leakage with the vent vs open back: ~−2 dB at 100 Hz, ~−19 dB at 1 kHz, ~−23 dB at 3 kHz.
- CAD made (optional): BackChamber V2 (`back_chamber.py`: drop-in for voice_back, 15 × Ø5 vents with felt, 6 × 3 mm standoffs) and TestCup 60 / 90 cm³ (`test_cup.py`: elliptical shell on the Fixture with the 8 perimeter screws, Ø12 vent with felt seat) for rig tests.

## Diaphragm tension (12.11.2026)
- Cause of the early no-bass builds: the screw-on cylinder tensioning rig (295 Hz). Low tension → ~180 Hz.
- A sealed headphone doesn't need a very low f0: below f0 a sealed front cavity stays roughly flat.
- Mounting: IPA wet-mount or light tape stretch; glue Fixture on with alignment pins (Patex contact cement or CA); tap-test each film, both cups within 10–20 %.

## Geometry (09.11 STEP)
- Per side 8 bars 3 mm wide, ~48 mm long, pitch 5.89 mm, gaps 2.89 mm; ~0.3 mm to the diaphragm each side (no spacer).
- VoiceCoil v2: 32 traces 0.4 mm, bundle pitch 6.45 mm (mismatched to the magnets), ~8 Ω, kitchen foil on 25 µm PET. Turns in the clamped zone (FDT-like).
- Pins: A (−7.0, −30.4), B (−0.5, −39.1).

## VoiceCoil V3.1 (current)
- 8 bundles × 3 lanes, 0.4 mm trace / 1.2 mm gap, centred on the magnet gaps (5.89 mm pitch). ≈ 1.57 m, R ≈ 5.9 Ω, ≈ +13.4 dB efficiency vs V2 (2D estimate).
- Files (folder coil31): VoiceCoilV3_1.nc (LinuxCNC, program 1003, 4 passes per trace), .dxf/.svg, gen_coil.py, gen_nc.py, check_nc.py.

## Machine: SpeckNC (LinuxCNC)
- Format from `coil_4turn_wide.nc`: N-numbers step 5, `G90 G94 G17 G91.1`, `G21`, `T2 M6`, `S5000 M3`, `G54`, `G64 P0.01 Q0.01`, `M8`, `G43 Z15. H2`, `G0 Z5.`, `G1 Z-0.005 F166.67`, `F500.`, one continuous G1 path, `G0 Z15.` `M9` `M5` `M30`. Pen draws the etch resist.
- Placement: machine X = 25.02 − X_step, machine Y = 31.79 − Z_step.

## EQ (17.11.2026)
- Equalizer APO on "Kopfhörer (High Definition Audio Device)". Filters must be in (or included from) `C:\Program Files\EqualizerAPO\config\config.txt`; separate files elsewhere (e.g. G:\Downloads) may not be readable by the service. Keep preamp negative (≈ −8 dB with the +6 dB shelf).
- EQ_pushpull_openback.txt / EQ_single_openback.txt fitted to the hand-held measurements; peak cut probably deeper than needed on the head.

## Ideas evaluated (12.11.2026)
- Stacked second diaphragm: +3…+5 dB bass, 2× power. Magnet variants: taller bars / steel backing ≈ +1.5 dB; single-sided ≈ −6 dB vs push-pull. Passive radiator, rear-to-ear tube, multi-chamber bandpass: narrow, fit-dependent gains only.
- Other ideas: haptic bass exciter, in-cup mic auto-EQ, ear-side waveguides, Halbach array, angled driver, flex-PCB coil, adjustable vent shutter.
