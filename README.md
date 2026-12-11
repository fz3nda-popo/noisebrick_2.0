NOISEBRICK 2.0
==============

NoiseBrick 2.0 is a standalone 3-channel polyrhythmic noise & drone synthesizer, procedural sound generator, and Riffer-style melodic groovebox built natively for the Anbernic RG35XX (Garlic OS / Stock Linux).

Written in pure C++ with zero external audio/GUI dependencies beyond SDL 1.2 and ALSA (aplay), it delivers low-latency 44.1 kHz stereo synthesis, Perlin noise modulation, scale-quantized step sequencing, and a real-time oscilloscope in a single lightweight binary.


KEY FEATURES
------------

Sound Engine & Synthesis:
- 3 Independent Synth Channels: Each channel can run simultaneously or be muted/triggered individually (CH 1, CH 2, CH 3).
- 8 Oscillator Waveforms: Sine (SIN), Triangle (TRI), Sawtooth (SAW), Square (SQR), LFO-modulated Pulse (PLS), White Noise (NOI), Pink Noise (PNK), and 6-operator Metallic FM (MTL).
- 6 Distortion / Waveshaping Modes: Soft Saturation (SOFT), Hard Clip (HARD), Wavefolder (FOLD), Bitcrusher (BITS), Sample Rate Reducer (SRAT), and Cross-Channel Ring Modulation (RING).
- State-Variable Filter (SVF) & LFO: Resonant low-pass filter (CUT, RES) modulated by a dedicated channel LFO (LFO-R, LFO-D) and AD envelope.
- Per-Channel Stereo Delay & Master Schroeder Reverb: Independent feedback delays (DLY-T, DLY-F, DLY-M) routed into a global stereo modulated reverb (SIZE, DAMP, MOD, MIX).
- Page 3 Dynamics & Envelope Sliders (PRO Mode): Attack (ATK), Decay (DEC), Filter Envelope Amount (ENV-C), Pitch Envelope (ENV-P), Portamento/Glide (GLIDE), and Stereo Panning (PAN).

Modulation & Riffer-Style Sequencer (PRO Mode):
- Per-Parameter Motion Engine: Assignable to FREQ or CUT on any channel (Select + B).
- 3 Modulation Modes:
  * MANUAL: Static parameter control.
  * PERLIN: Organic 1D Perlin noise generator with SPEED, SCALE, and CONTRAST controls plus a live waveform preview.
  * SEQ (Audiomodern Riffer-inspired): 8- or 16-step sequencer with SYNC (BPM clock divisions 1/4 to 1/32) or FREE (Hz) timing, 1-3 octave range, per-step mute/rests, and scale quantization (FREE, CHROM, MAJOR, MINOR, PENTA, DORIAN, PHRYG) with selectable ROOT note (C-B) and melodic pattern randomization.

Interface & Hardware Integration:
- Real-Time Oscilloscope: Switchable between LINES and low-CPU DOTS modes, with customizable colors and live BPM readout.
- Headphone Output Gain Limiter: 3-stage output scaling (LOW 16 OHM, MED STUDIO, HIGH SPEAKER) to prevent ear fatigue on sensitive IEMs/headphones.
- 15 Persistent Preset Slots (P01-P15): Saves full synth states, modulation sequences, reverb settings, and master BPM to noisebrick_presets.dat.
- 2 Color Themes: Industrial Orion N5 (dark charcoal, sage-mint accents, and 3-tone orange channels) and Mono Charcoal.
- Built-In Debug Monitor: Live system/process CPU load, ALSA pipe status, and SDL joystick button diagnostics.


CONTROLS (ANBERNIC RG35XX)
--------------------------

Main Screen:
- D-Pad                      : Navigate knobs, sliders, top bar buttons, and page indicators
- L1 / R1                    : Adjust selected parameter (fine) / Switch presets on < P01 >
- Select + L1 / R1           : Fast parameter adjustment
- A                          : Toggle channel ON / MUTE (or activate selected top button / page)
- B                          : Trigger channel AD envelope
- X                          : Randomize current channel
- Y                          : Randomize all 3 channels
- Select + A (or Select+U/D) : Switch channel page (P1 Synth -> P2 Filter/Delay -> P3 Env/Pan)
- Select + B (on FREQ/CUT)   : Open Perlin / Riffer Sequencer Motion Engine (in PRO mode)
- Select + Left / Right      : Load previous / next preset (P01-P15)
- Select + Y                 : Save current state to active preset slot
- Vol+ / Vol-                : Adjust master volume
- Menu (or Select + Start)   : Save config and exit

Inside Riffer Sequencer / Perlin Window:
- D-Pad                      : Navigate top settings row and step columns
- L1 / R1                    : Change setting or step pitch (snaps to selected scale degree)
- Select + L1 / R1           : Jump by 3 scale degrees
- A                          : Toggle step active/rest (or trigger RND pattern generator)
- B                          : Audition / trigger channel envelope
- Y (or Select + B)          : Return to main screen


INSTALLATION (RG35XX)
---------------------

1. Download the compiled NoiseBrick binary (and launcher .sh script if provided) from the Releases page.
2. Copy the files to your SD card under your Garlic OS ports/apps directory (e.g., /mnt/SDCARD/Roms/PORTS/ or /mnt/SDCARD/App/).
3. Launch NoiseBrick directly from the console menu. Configuration (noisebrick.cfg) and presets (noisebrick_presets.dat) are automatically created in the application directory.


BUILDING FROM SOURCE
--------------------

NoiseBrick 2.0 is designed to be cross-compiled for ARMv7 (arm-linux-gnueabihf) against SDL 1.2 (automated via GitHub Actions in .github/workflows/build.yml).

Local Cross-Compilation (Ubuntu/Debian):

  sudo apt-get update
  sudo apt-get install -y g++-arm-linux-gnueabihf libsdl1.2-dev

  arm-linux-gnueabihf-g++ -O3 -std=c++17 -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard \
      main.cpp -o NoiseBrick \
      -I/path/to/arm-sysroot/include -L/path/to/arm-sysroot/lib \
      -lSDL -lpthread -ldl


LICENSE
-------

This project is open-source and available under the MIT License.
