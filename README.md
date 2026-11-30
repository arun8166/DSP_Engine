# Simple DSP Engine

A modular audio engine in plain C++. You give it a WAV file and a small text file that describes a graph of DSP blocks. It processes the audio block by block (1024 samples at a time, like a real-time audio plugin) and writes a new WAV file.

## Build (Windows, no CMake needed)

Install a compiler once (`winget install BrechtSanders.WinLibs.POSIX.UCRT`), open a new terminal in this folder, then:

```
build.bat
```

Or use the ready-made `dspengine.exe`.

## Run

```
dspengine.exe input.wav output.wav examples\mastering.txt
dspengine.exe none synth.wav examples\synth.txt
dspengine.exe synth.wav fx.wav examples\effects.txt
```

`none` means no input file: the graph makes its own sound (set `duration` in the graph file).

## Graph file

| Line | Meaning |
|---|---|
| `block <name> <type> <inputs> key value ...` | create a block; inputs = `input`, `none`, a block name, or several joined with `+` (they are added together) |
| `output <name>` | which block's output is saved |
| `change <seconds> <block> <key> <value>` | change a setting while the audio plays (smoothed, no clicks) |
| `response <block> <file.csv>` | save a filter's frequency response, computed from its transfer function |
| `blocksize 1024` | samples per block |
| `tail 2` | extra seconds after the input ends, so echoes and reverb can fade out |
| `duration`, `samplerate`, `channels` | only used when the input is `none` |

A block can only use blocks written above it, so the file order is the processing order.

## Blocks

| Type | Settings (default) |
|---|---|
| `gain` | gain dB (0) |
| `fir` | type lowpass/highpass/bandpass, freq (1000), freq2 (4000), taps (101) |
| `iir` | type lowpass/highpass/bandpass/notch/peak/lowshelf/highshelf, freq (1000), q (0.707), gain dB (0) |
| `tf` | b0 ... b9, a0 ... a9: any transfer function H(z) = B(z) / A(z) |
| `eq` | low, mid, high in dB (0); lowfreq (200), midfreq (1000), midq (1), highfreq (4000) |
| `reverb` / `convolution` | ir file.wav, or a generated reverb with decay seconds (1); mix 0..1 (0.3) |
| `analyzer` | file (spectrum.csv), size (8192); prints level and strongest frequencies |
| `compressor` | threshold dB (-20), ratio (4), attack ms (10), release ms (100), makeup dB (0) |
| `limiter` | same as compressor with threshold -1, ratio 20, attack 1, release 50, plus a hard ceiling |
| `tremolo` | rate Hz (5), depth 0..1 (0.5), wave |
| `delay` | time ms (350), feedback (0.4), mix (0.3) |
| `chorus` | rate Hz (0.8), depth ms (3), delay ms (15), mix (0.5) |
| `osc` | wave sine/square/saw/triangle, freq (440), level dB (-12) |
| `synth` | notes n1, n2, ... as MIDI numbers (60 = C4, 0 = rest), step seconds (0.25), length (0.8), attack, decay, sustain, release, wave (saw), level dB (-12) |

`change` works on any setting a block reads while playing. Smoothed settings ramp over 50 ms: gain `gain`; iir `freq`, `gain`; eq `low`, `mid`, `high`; tremolo `depth`; osc `freq`. Other settings (for example compressor `threshold`, delay `mix`, tremolo `rate`) switch at the next block. Settings used only in setup (fir taps, reverb decay, synth notes) cannot change.

## Files

| File | What it does |
|---|---|
| `main.cpp` | reads the 3 command-line arguments and starts the engine |
| `Engine.cpp` | reads the graph file, connects blocks, runs the block loop, prints timing |
| `Block.h` | the `Block` struct: name, type, inputs, settings, output buffer, and the state any block may need |
| `Blocks.cpp` | every block type as a pair of functions (`setupX`, `processX`), plus `setupBlock` / `processBlock`, which pick the right one by type |
| `Dsp.cpp` | shared building blocks: smoother, filter equation, filter design, FFT, oscillator, envelope, delay line |
| `Spectrum.cpp` | partitioned FFT convolution and the FFT spectrum meter |
| `WavFile.cpp` | reads and writes WAV files |
| `AudioBuffer.h` | multichannel audio: `data[channel][sample]` |

Adding a block type: write a `processX` function (and `setupX` if it needs memory), add its name to the list in `isKnownType`, and add one line to `processBlock` (and `setupBlock`).
