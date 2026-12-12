# GP1k Ninety

Guitar amp plug-in (VST3 / AU / Standalone) modelled from schematics:

**OD-808 → Lee Jackson GP-1000 preamp (88er model) → Mesa/Boogie 2:Ninety Simul-Class power amp → cabinet IR**

## Install on a Mac (Cubase 15)

You need the installer `GP1kNinety-Installer.pkg`. Double-click it and it puts:

- the VST3 in `/Library/Audio/Plug-Ins/VST3` (Cubase uses this one)
- the Audio Unit in `/Library/Audio/Plug-Ins/Components`
- the standalone app in `/Applications`

Use **Customize** in the installer to skip any of them. If Cubase doesn't show the plug-in,
go to **Studio > VST Plug-in Manager** and rescan.

### Getting the installer: option A, GitHub (no tools on your Mac)

1. Create a new GitHub repository and upload this whole folder, including the hidden `.github` folder.
2. GitHub builds it automatically (**Actions** tab, about 10 minutes).
3. Open the finished run and download **GP1kNinety-Installer** under *Artifacts*. It's a zip containing the `.pkg`.

The installer isn't signed with a paid Apple developer certificate, so the first time you open it,
macOS says it can't verify the developer. **Right-click the .pkg > Open > Open** (or System Settings >
Privacy & Security > *Open Anyway*).

### Getting the installer: option B, build it on your Mac

```bash
xcode-select --install        # once, if you don't have the Command Line Tools
brew install cmake            # once (or install CMake.app from cmake.org)
./scripts/build_mac.sh
```

The installer ends up at `build-mac/GP1kNinety-Installer.pkg`. A locally built installer opens without the Gatekeeper warning.

## Controls

| Section | Controls |
|---|---|
| Input | Input gain (dB). 0 dB = 0.5 V peak at full scale (a hot humbucker). |
| OD-808 | On, Overdrive, Tone, Level (Maxon OD-808 Ver1.2 circuit) |
| GP-1000 | Volume, Treble, Bass, Middle, Distortion, Dist Level (internal P100 trim), Master, Channel (Clean/Distortion relay), Mid-Shift (Off / 220p / 1n / 2n2 / 3n3 / 4n7), Treble Pull, Bass Pull, **V1 Cathode** (Stock 1k5/22µF or factory Update 825Ω/0.68µF, the default) |
| 2:Ninety | Power Amp on/off, Level, Presence, Deep, Sag, Input (Inst/Line) |
| Cab / Output | Cab IR on/off, Load IR (any mono/stereo .wav/.aif), Built-in IR, Output, Quality (Normal/High oversampling) |

## How it's modelled

- Every tube stage is a 12AX7 (Koren model) solved per sample for grid, cathode and plate, including
  grid current. This gives blocking distortion and bias shift as well as the cathode-bypass dynamics.
- Every passive network (tone stack with all the pull switches, coupling caps, pots, the NFB/presence
  network, the OD-808 tone stage) is a nodal-analysis circuit built from the schematic values, so the
  knobs interact the way the real ones do.
- The power amp is a long-tail-pair PI with global negative feedback, driving 4×6L6 push-pull. The outer
  pair runs hotter (−49 V via 220k/2M2) with 2k7 screen resistors, the inner pair colder (−54 V) with
  470Ω screens. It includes power-tube grid current, screen sag, B+ supply sag and the output transformer.
- The nonlinear chain runs at 88–96 kHz or more (2× oversampled at 44.1/48k; "High" doubles that).
- The built-in cab is an original synthetic 4x12-style IR. Load your own IRs for real cabinets.

### Assumptions and departures from the drawings

- **GP-1000 R17 (221k):** in the drawing it connects to V2B's output through C4, which would make
  positive feedback around the distortion stages (it would latch or oscillate). It's modelled as a
  grid leak to ground, which is almost certainly what the real unit does.
- **GP-1000 Volume P1 and Master P6:** 1M audio taper (P1's value isn't printed on the drawing).
- **GP-1000 Bass Pull** shunts the slope node to ground through C20 22nF, as drawn.
- **2:Ninety RV1/RV2** are drawn as halves of one DPDT switch, so they're modelled as one **Deep**
  switch (open = less low-frequency feedback = more bass).
- **2:Ninety Presence** is a 250k pot in series with the feedback path, so turning it up reduces
  feedback (more gain, brighter, looser). Its minimum is 3k so the digital feedback loop stays stable.
- **2:Ninety inner 6L6s** sit on primary taps (blue/brown). The tap ratio isn't on the schematic,
  so 0.9 is used. Plate-to-plate load is 1.9k.
- The speaker's impedance curve isn't modelled; the IR provides the cabinet response.

## Development

- `Source/dsp/` contains the whole model as plain C++ with no JUCE dependency.
- `tests/render_test.cpp` checks operating points, gain, frequency responses and CPU:
  `g++ -O2 -std=c++17 tests/render_test.cpp -o rt && ./rt`
- Headless plug-in test host: `cmake -B build -DBUILD_TESTS=ON && cmake --build build --target GP1kHostTest`

Built with JUCE 8 (downloaded automatically by CMake). JUCE is free for personal use under the
AGPLv3 or a JUCE licence; check its terms before distributing builds.
