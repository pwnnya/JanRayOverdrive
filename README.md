# Jan Ray Overdrive (Vemuram Jan Ray V1.0 Emulation)

A production-ready C++20 / JUCE 8 guitar overdrive plugin emulating the **Vemuram Jan Ray V1.0** (traced from Unit #408) using exact discrete-time trapezoidal companion-model Modified Nodal Analysis (MNA), Shockley diode Newton-Raphson solving, LM4558N asymmetrical rail & slew-rate modeling, and linear-phase FIR oversampling (`Off / 4x / 8x`).

## Targets & Compatibility
- **macOS Universal Binary (`arm64` Apple Silicon + `x86_64` Intel):**
  - **Audio Unit (`.component`)** — validated with `auval -v aufx JRay XgqA` for **Apple Logic Pro**
  - **VST3 (`.vst3`)** and **Standalone (`.app`)**
- **Bus Layouts:** Mono-to-Mono (`1→1`) and Stereo-to-Stereo (`2→2`, true dual-mono independent circuits)
- **Zero Audio-Thread Allocations:** Pre-allocated oversamplers, double-precision scratch buffers, and latency-aligned dry bypass ring buffer for click-free PDC-consistent bypass switching

## Modeled Circuit Topology (V1.0 Schematic)
1. **Power Supply & Asymmetrical Virtual Ground (`VR`):**
   - `U+ = 9V` through `D6` (`1N4148`) and `R8` (`100Ω`), divided by `R9` (`9.1kΩ`) and `R10` (`7.5kΩ`), placing `VR` at `45.18%` of `VCC` (`~3.56V` under load, `~4.07V` unloaded at 9V). This introduces authentic asymmetrical headroom (`+3.07V` vs. `-2.31V`) in both LM4558N stages.
2. **Input Stage:**
   - `R1` (`1MΩ` to GND), `C2` (`47nF` AC coupling), `C1` (`22pF` RF filter to GND), `R2` (`1MΩ` to `VR`), solved as a 2-node trapezoidal passive network.
3. **Stage 1 — Non-Inverting Clipping Amplifier (`IC1B`, LM4558N):**
   - **Shunt Network (Pin 6 to `VR`):** `R3` (`9.1kΩ`) || (`R12` `680Ω` + `TRIM` `10kΩ`) feeding shared shunt node `A`, shunted to `VR` by `C5` (`39nF`) || (`BASS` `50kB` + `C4` `1µF`).
   - **Nonlinear Feedback Loop (Pin 7 to Pin 6):** `C3` (`47pF`) || (`R4` `3.3kΩ` + `GAIN` `500kB`) || opposing dual-series `1N4148` silicon diodes (`D1+D2` opposing `D4+D3`), solved per sample with damped Newton-Raphson (`I_d = 2 Is sinh(v_fb / (2 η V_T))`).
   - **Pre-Clipping `BASS` Toggle:** Defaults to authentic Timmy/Jan Ray pre-clipping bass-cut (clockwise increases resistance to cut low end before clipping), with a UI toggle (`BASS: CUT` / `BASS: CW+`) for modern clockwise-boost UX.
   - **LM4558N Dynamics:** Smooth C² slew-rate limiting (`~1.0 V/µs`) and asymmetrical `VR`-referenced soft power-rail saturation.
4. **Inter-Stage Passive Treble Cut:**
   - `TREBLE` (`10kB` Linear) + `R5` (`1.2kΩ`) + `C7` (`47nF` to GND) (`fc ≈ 302 Hz – 2.82 kHz`).
5. **Stage 2 — Recovery Amplifier (`IC1A`, LM4558N):**
   - Non-inverting `+6.02 dB` stage with `R6` (`3.3kΩ`) || `C8` (`150pF`) in feedback and `R7` (`3.3kΩ`) to `VR`, including LM4558N slew-rate limiting and asymmetrical rail saturation.
6. **Output Stage:**
   - `C9` (`1µF`) into `VOLUME` (`10kB` mapped with smooth 10:1 audio taper), followed by a 5 Hz final DC blocker and `juce::SmoothedValue` ramping on all knobs.

## Building Locally (macOS)
```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="11.0"

cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

### Installing into Apple Logic Pro
1. Download the `JanRayOverdrive-macOS-Universal-AU` artifact from GitHub Actions (or build locally).
2. Unzip `JanRayOverdrive-macOS-Universal-AU.zip` and copy `Jan Ray Overdrive.component` to:
   ```
   ~/Library/Audio/Plug-Ins/Components/
   ```
3. Run validation (optional):
   ```bash
   auval -v aufx JRay XgqA
   ```
4. Open **Logic Pro** → Insert **Audio Units → XGQ Audio → Jan Ray Overdrive**.
