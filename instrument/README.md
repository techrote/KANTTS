# KANTTS Voice Instrument

One shared C99 model and synthesizer, with an optional expressive path. This is
an offline speech instrument, not a singing or voice-cloning model.

## Open and play

Build with Python 3 and Zig 0.14.1 (no npm build or remote runtime):

```sh
python3 instrument/build.py --zig zig
```

Open `KANTTS-Instrument.html` directly in Chromium/Edge. Type your own phrase,
render and play the resulting waveform. Try the Charred relay, Air leak or Gate
sweep presets, or edit seven independent controls. Derive phonemes to swap IDs
directly; retain the 0 sentinels. Clear the IDs to return to normal text mode.
Save/Open patch preserves the source, phonemes, expression and random seed.
Download WAV prints portable 24 kHz mono PCM. Browser synthesis uses a worker;
Cancel discards that worker and its in-flight render, not a native API abort.
Utterances have a 24-second output limit. For ZAAGDAW one-shots, keep the print
under five seconds.

## ZAAGDAW 0.19

In the Rack's hit editor or Mixer, select a beat and choose **Load sample**,
then pick the printed WAV. The app resamples, makes the selected beat use the
sample, and embeds PCM in its editable score. Hear it on playback, then use
the hit controls (timing, level, length, cut, repeats) and print the score.
**Imported audio bypasses ZAAGDAW's synthesized voice and drive path by design.**
That does not rewrite any existing kick, project, stem, or hardware binding.
An opt-in sample-drive route is a separate downstream feature, not claimed here.

## Verification

`make test test-expression test-tables` checks stock PCM parity with packed and
flash-resident tables plus native expression, direct phoneme edits and invalid
input. The opt-in browser tests need Playwright and a Chromium binary:

```sh
SPEECH_FIXTURE=/tmp/kantts-proof.wav node instrument/test-browser.mjs
node instrument/test-zaagdaw.mjs /path/to/ZAAGDAW.html /tmp/kantts-proof.wav
```

Each test runs with the browser offline. Set `CHROMIUM` for an explicit browser
binary and `PLAYWRIGHT_MODULE` for an existing Playwright import path.

## Same C engine, optional API

`kt_say_ex` and `kt_ids_ex` accept a `kt_expression` or NULL. The old functions
remain unchanged at the call site, emit at most 192 mono PCM samples per
callback, and yield the original 50 reference checksums. Zero-initialize the
optional struct for a neutral fallback. Inputs outside their documented
ranges or non-finite values fall back to neutral individually.

- Rate scales predicted phoneme durations before the acoustic model. Very
  short phones stay at least one frame; a phone cannot exceed 255 frames.
- Pitch uses four linearly interpolated semitone offsets on the actual
  harmonic oscillator trajectory (not a sample-rate trick). It does not
  modify the acoustic model's predicted pitch conditioning.
- Breath changes the harmonic/noise mix. Colour applies a spectral tilt to
  both components before overlap-add; it is not an independent formant shifter.
- Long text splits as the upstream engine does; the pitch contour restarts
  per piece. Direct phoneme mode uses at most `KT_MAX_TOK` IDs including edges.
- The engine retains shared mutable scratch. Always use one worker/service
  owner, and never call synthesis from the sink or an audio callback.

The generated HTML includes the Apache-2.0 license, upstream notice and
CMU dictionary attribution. Source and build instructions in this fork allow
rebuilding the bundled WASM without fetching JavaScript at runtime.
