# ESP32-S3 VoiceBus

An optional ESP-IDF application for KANTTS, using the same portable VoiceBus
and C99 synthesis code as the host. Runs speech jobs on a pinned service
task, with a separate console producer. The default enables the S3 vector
backend and a separate sound task on core 1. Switch off dual core in
menuconfig to compare the single-core vector build. Two short cues are
rendered once at boot and cached in PSRAM; no audio plays at boot.

## Build, then configure your board

Use ESP-IDF v5.5.2 (matching the upstream S3 notes). In this directory:

```sh
idf.py set-target esp32s3
idf.py build
idf.py menuconfig
```

The default configuration targets an S3 with 8 MB octal PSRAM, like an
N16R8. Select the PSRAM bus mode for your actual module. It keeps unpacked
tables and the two 2-second cache slots in external BSS. Check the
partition/flash layout for your board. A board lacking PSRAM is not the
target of this example.

I2S is **disabled by default**, so the first build can serve as a serial
checksum/synthesis benchmark without touching audio pins. To hear output,
choose a board and external I2S amplifier wired for the board's voltage
and pinout, then set **KANTTS VoiceBus → Enable I2S output** and explicitly
configure BCLK, WS and DOUT. Verify those GPIOs against the specific board
schematic, PSRAM/flash, USB, boot straps and connected devices first.
The firmware rejects invalid and duplicate pin numbers but cannot identify
all board-specific conflicts. Target mono left-slot output, 24 kHz,
16-bit Philips I2S. Do not flash over firmware you intend to keep.

After flashing a designated board, open its configured USB Serial/JTAG
console. Send lines with a terminal:

```text
status
say 1 10 The station is ready.
cue 2 20 0
alert 3 100 Hold the recording.
cancel 3
ids 4 10 0 13 12 17 21 0
```

`say` and `ids` use the stock voice with fixed seed `0x5eed1234` and accept
an ID and priority 0–255. Phonemes are the engine IDs, not ASCII encodings
of IPA. `cue` plays slot 0 (Ready) or 1 (Muted) from RAM. `alert` queues an
urgent phrase and suppresses lower-priority active output on the next hop.
It does not interrupt already submitted DMA buffers or abort synthesis.
`cancel` cancels a queued/active ID. Both admission and output receipts
are reported, so a full ingress queue cannot look like a completed job.
The console keeps accepting input while VoiceBus renders; no rendering
runs in the console task or an audio callback.

The output sink writes to six bounded DMA descriptors (192 frames each)
with a timeout instead of accumulating the whole utterance. The readout
includes first PCM/first DMA-submit time, elapsed time, accepted sample
count, stock PCM checksum, DMA-write time/error count and minimum internal
heap. With I2S disabled, timings isolate synthesis plus checksum overhead;
first DMA is -1. With I2S enabled, elapsed includes playback backpressure.
These are driver-acceptance metrics, not measured time-to-speaker or
hardware underrun counts; a logic analyzer or loopback capture is needed
to qualify continuous playback. The scheduler yields in the upstream
`KT_TICK` hook to keep idle/watchdog tasks serviceable without globally
turning the watchdog off.

Hardware checks still required: sample parity over USB across an S3 corpus,
ring-out/underrun measurement, and timing/heap with the actual foreground
application sharing the cores. C3/P4 measurements in upstream docs are
not S3 performance claims. Keep the upstream Apache-2.0, NOTICE and CMU
dictionary attribution with distribution.
