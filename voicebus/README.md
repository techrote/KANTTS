# KANTTS VoiceBus

VoiceBus is an allocation-free, portable C99 request scheduler for the same
engine used by the original Kanti Tiny CLI. It is not a second implementation
of the voice. It accepts text, the existing phoneme IDs, or named-by-index
pre-rendered PCM. Each request copies its input and has an application-assigned
nonzero ID, seed and priority. Equal priorities retain submission order.
There are eight pending requests and up to eight externally owned immutable
cached cues. Queue-full, duplicate, invalid-input, missing-cue, synthesis and
output failures are distinct results.

Link `voicebus.c`, `engine/kt.c` and `engine/g2p.c` using the engine's
usual compile flags. Call `vb_init` with a bounded sink and optional
control pump. Submit a request, then call `vb_step` from a worker, not an
audio callback. The sink receives mono signed PCM at 24 kHz in blocks no
larger than 192 samples. It must use or copy the data immediately. A
platform may supply a bounded DMA buffer, playback ring or a WAV writer.
`vb_register_cue` takes borrowed mono PCM at the same sample rate, so cache
memory policy stays with the platform. `vb_step` returns a receipt for the
active request; idle does not populate the supplied receipt.

Use a thread-safe platform message queue between producers and the owner.
Only the worker may call the scheduler directly. The hop control pump may
submit or cancel requests but must not re-enter the engine. With stock
dual-core synthesis its sink and control pump can run on the sound core;
the owner remains in `vb_step` until the engine has joined it. The stock
engine has global mutable scratch, so never render multiple buses or other
`kt_*` calls simultaneously in one process/instance.

## Interruption semantics

`vb_cancel` removes a queued request immediately. The active request, or a
lower-priority active request interrupted by an accepted urgent request,
stops delivering PCM at the next hop. Already-buffered audio is not
purged. The upstream engine's void PCM sink is not cooperatively abortable,
so it still finishes the bounded submitted utterance before another
request begins. The cached-cue path can stop processing immediately.
Do not describe this as hard synthesis preemption.

The API preserves the seed and stock waveform. Set `expressive = 1`
and populate the by-value `kt_expression` in a text or phoneme request to
use the shared instrument controls. Zero-initialized requests still call
the stock path. The whole expression is copied when queued; no pointer
lifetime or external state is retained. Cue IDs address pre-rendered
immutable PCM, not an automatic text cache; cues reject expression flags.
If caching speech outside the bus, key by engine/model version, kind,
text/phoneme content, seed, and all normalized expression values (including
its opt-in flag), never just phrase or cue ID.

```sh
make test
make test-tables
make -C voicebus test
make -C voicebus test-dual
```

The VoiceBus tests check byte-identical text/phoneme PCM against direct engine
renders, cached PCM block boundaries, priority/FIFO, copied inputs, full
queue and duplicate IDs, cancel and sink failures. The dual build also
exercises the engine’s actual second-thread handoff and sound-thread controls.

See the [ESP32-S3 VoiceBus example](../firmware/esp32-s3-voicebus/README.md).

The [offline instrument](../instrument/README.md) uses the same expression API.
