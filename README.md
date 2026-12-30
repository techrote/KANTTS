# Kanti Tiny

[![Type a sentence and hear it made in your browser](assets/card.png)](https://kantiai.com/#try)

**English text to speech in 254 KB, engine included.** Plain C99, no memory allocation, 24 kHz sound, Apache-2.0.

| Press play | |
|---|---|
| [▶ I do the visual design, my partner does the technical design.](https://kantiai.com/?sample=bench-2#listen) | [WAV](samples/visual-design.wav) |
| [▶ Leave the switch in the off position until all the cables are plugged in safely.](https://kantiai.com/?sample=fresh-3#listen) | [WAV](samples/power-switch.wav) |
| [▶ Type your own sentence](https://kantiai.com/#try) | runs in your browser |

## Say something

On macOS or Linux, have a C99 compiler (Clang or GCC) and GNU Make (`make`) installed before going offline. Get the code:

```sh
git clone https://github.com/kantiai/kanti-tts
cd kanti-tts
```

Then, in that folder, next to [`Makefile`](Makefile):

```sh
make kanti
./kanti "Your coffee is ready." kanti.wav
make test
```

Replace the words in quotes with your own sentence. Open `kanti.wav` in an audio player. The last command compares the sample count and checksum for each of [50 sentences](test/sentences.txt) with the [reference results](test/expected.txt). Expect `50 of 50 sentences match, sample for sample`.

For automatic playback, `make say` also tries `afplay` or `aplay`.

For Python, run `pip install kanti-tts`. For a web page or Node, run `npm install kanti-tts`. Both packages, with examples, are in [kanti-sdk](https://github.com/kantiai/kanti-sdk).

## Use it in your program

This is the complete [`kanti.c`](kanti.c) built above. To try the copy below, save it as `kanti.c` next to the Makefile and run the same commands.

`kt_init()` sets up the voice once. `kt_say()` reads the sentence from `argv[1]` and calls `sink` with up to 192 signed 16-bit samples at a time. Here `sink` writes them to a 24 kHz mono WAV. To play speech directly, send those samples to your audio driver inside `sink`.

```c
/* kanti "Some text." out.wav     write a 24 kHz mono WAV
 * kanti --lines FILE             print the reference checks for each line */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kt.h"

#define SEED 0x5EED1234u
#define RATE 24000

/* WAV stores numbers least significant byte first. */
static void little(FILE *out, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++) {
        fputc(value & 255u, out);
        value >>= 8;
    }
}

static void header(FILE *out, uint32_t bytes) {
    fwrite("RIFF", 1, 4, out);
    little(out, 36 + bytes, 4);
    fwrite("WAVEfmt ", 1, 8, out);
    little(out, 16, 4);             /* size of the format block */
    little(out, 1, 2);              /* PCM */
    little(out, 1, 2);              /* one channel */
    little(out, RATE, 4);
    little(out, RATE * 2, 4);       /* bytes per second */
    little(out, 2, 2);              /* bytes per frame */
    little(out, 16, 2);             /* bits per sample */
    fwrite("data", 1, 4, out);
    little(out, bytes, 4);
}

/* Use or copy these samples before returning to the engine. */
static void sink(const int16_t *pcm, int n, void *user) {
    FILE *out = user;
    for (int i = 0; i < n; i++) little(out, (uint16_t)pcm[i], 2);
}

static int check_lines(const char *path);

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: kanti \"Some text.\" out.wav\n       kanti --lines FILE\n");
        return 2;
    }
    kt_init();
    if (!strcmp(argv[1], "--lines")) return check_lines(argv[2]);

    /* Write beside the target and swap it in when done, so a failed run keeps the old file. */
    char part[4096];
    int len = snprintf(part, sizeof part, "%s.part", argv[2]);
    if (len < 0 || (size_t)len >= sizeof part) {
        fprintf(stderr, "File name too long\n");
        return 1;
    }
    FILE *out = fopen(part, "wb");
    if (!out) { perror(part); return 1; }
    header(out, 0);                 /* reserve space until we know the length */
    int samples = kt_say(argv[1], SEED, sink, out);
    if (samples <= 0 || ferror(out) || fseek(out, 0, SEEK_SET)) {
        fprintf(stderr, "Could not render speech to %s\n", argv[2]);
        fclose(out);
        remove(part);
        return 1;
    }
    header(out, (uint32_t)samples * 2);
    int failed = ferror(out);
    if (fclose(out) || failed || rename(part, argv[2])) {
        perror(argv[2]);
        remove(part);
        return 1;
    }
    printf("%s: %.2f s of speech\n", argv[2], (double)samples / RATE);
    return 0;
}

/* For make test, checksum the same PCM bytes instead of writing a WAV. */
static void checksum(const int16_t *pcm, int n, void *user) {
    uint32_t *sum = user;
    for (int i = 0; i < n; i++) {
        uint16_t v = (uint16_t)pcm[i];
        *sum = (*sum ^ (v & 255u)) * 16777619u;
        *sum = (*sum ^ (v >> 8)) * 16777619u;
    }
}

static int check_lines(const char *path) {
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 1; }
    char line[2000];
    for (int i = 1; fgets(line, sizeof line, in); i++) {
        line[strcspn(line, "\r\n")] = 0;
        uint32_t sum = 2166136261u;
        int samples = kt_say(line, SEED, checksum, &sum);
        if (samples <= 0) {
            fprintf(stderr, "Line %d could not be spoken\n", i);
            fclose(in);
            return 1;
        }
        printf("%d %d %u\n", i, samples, (unsigned)sum);
    }
    int failed = ferror(in);
    if (fclose(in) || failed) { perror(path); return 1; }
    return 0;
}
```

The engine needs no Python, model file to load or operating system call. It reads numbers, prices, times, dates and measurements such as `5 km` as words.

There is no espeak-ng or ONNX Runtime in Kanti Tiny, and it needs neither to run. Words become sounds through the dictionary and rules already counted in the 254 KB.

## Voices

| Voice | Size | What is counted | Sound | Made for | Licence |
|---|---:|---|---|---|---|
| **Kanti Tiny** | 254 KB (259,878 bytes) | voice, engine code, dictionary and rules | 24 kHz | ESP32-S3 with PSRAM | Apache-2.0 |
| **Kanti Small** | 5.4 MB (5,678,184 bytes) | voice, dictionary and rules, without engine code | 24 kHz | ESP32-S3 with 8 MB PSRAM | Open weights coming in the next days. [Listen](https://kantiai.com/#try) |

What the 259,878 bytes hold, built for an ESP32-S3:

| Part | Bytes |
|---|---:|
| Voice weights | 189,893 |
| Lookup tables | 2,417 |
| Voice engine code | 12,670 |
| Dictionary and rules | 35,376 |
| Code of the word rules | 19,522 |
| **Total** | **259,878** |

It uses about 0.5 MB of working memory. The weights are also in [`weights/kanti-tiny.safetensors`](weights/kanti-tiny.safetensors) as 32-bit floats, if you want to look inside or train further.

## On a chip

**Will it talk on my board?** Kanti Tiny needs about 0.5 MB of RAM. Its ESP32-C3 build needs 287 KB and no extra memory chip. Kanti Tiny has run on a real ESP32-C3 and a real ESP32-P4. It has not run on the other boards yet, and their speeds are estimates.

| Board | Kanti Tiny | Speed, estimated unless it says measured | Checked so far |
|---|---|---|---|
| ESP32-P4 with PSRAM | Fits, [with the vector unit](docs/ESP32-P4.md) | 0.5 seconds of work for each second of speech, on two cores, measured | Real board |
| ESP32-C3 | Fits, [with its own build](docs/ESP32-C3.md) | 6 seconds of work for each second of speech, measured | Real board |
| ESP32-S3 N16R8<br>Arduino Nano ESP32 | Fits | May keep up with speech, on two cores | Emulator of the chip |
| ESP32-S3 N8R2 | Fits | May need a short buffer, on two cores | Emulator of the chip |
| ESP32 with PSRAM (WROVER) | Fits | Pause before each line | Emulator of the chip |
| Raspberry Pi Pico 2, Arm cores<br>Raspberry Pi Pico 2, RISC-V cores<br>Teensy 4.1<br>NUCLEO-H743ZI2 | Fits | Pause before each line | Emulator of the processor only |
| ESP32-S3 without PSRAM (N8) | Fits, [with its own build](docs/ESP32-S3.md#without-psram) | Not known yet | Emulator of the chip |
| ESP32 without PSRAM (WROOM)<br>ESP32-C6<br>ESP8266 NodeMCU<br>Raspberry Pi Pico, Pico W<br>STM32F407 Discovery<br>nRF52840 DK<br>Arduino Uno R4 Minima | Needs more memory | | Size only |

In every emulator run it made the same samples as on a desktop. [All boards, memory and numbers](docs/BOARDS.md) · [ESP32-S3 build notes](docs/ESP32-S3.md)

**ESP32-C3:** Kanti Tiny took 9.96 seconds to make "Hello, I am Kanti." on a real board, 1.65 seconds of speech. Every sample was the same as on a desktop. [Build it, flash it and hear it](firmware/esp32-c3/README.md).

### The film: Kanti Tiny on an ESP32-C3

[![Play the film with sound: Kanti Tiny on an ESP32-C3](assets/film.jpg)](https://kantiai.com/#board)

A real ESP32-C3, an LM386 amplifier and a small speaker. The chip needs about 6 seconds of work for each second of speech, so the waiting is cut from the film. It ran a test program with the same voice. The program in this repo sends its sound to an I2S amplifier, which has not been tried on hardware yet. [The numbers](docs/ESP32-C3.md).

### Our earlier voice on an ESP8266

**ESP8266:** Our earlier 16 kHz voice (240,790 bytes), not Kanti Tiny, took 42.0 seconds to say "Hello, I am Kanti." That is 1.62 seconds of speech, worked out on a Wi-Fi chip from 2014.

**The earlier voice on an ESP32-C3:** a newer build of it took 20.6 seconds for the same sentence on a real board.

[Watch that film](https://kantiai.com/#film-esp8266) · [The numbers and the wiring](docs/ESP8266.md). The firmware of our earlier voice is not in this repository.

## Good to know

- English only.
- For initials that look like units, write the letter names in C. For example, use `Welcome back, em bee.`
- Common words are right far more often than rare ones: in our tests about 1 in 5 rare words and more than 1 in 3 rare names came out wrong. You can respell a word to fix it.
- Kanti Tiny was trained on our own proprietary audio dataset: about 11 hours of speech that we made with [Ming-3.0-tts-0.5B](https://huggingface.co/inclusionAI) (MIT), then filtered and aligned ourselves. [Kokoro 82M](https://huggingface.co/hexgrad/Kokoro-82M) (Apache-2.0) helped time the training clips. The sentences come partly from our own proprietary text dataset of the things devices say, such as numbers, weather and place names, and partly from Wikipedia. The dictionary is made from the [CMU Pronouncing Dictionary](http://www.speech.cs.cmu.edu/cgi-bin/cmudict).

## Bugs and pull requests

- **A word or number read wrong:** [open an issue](https://github.com/kantiai/kanti-tts/issues) with the exact sentence you typed.
- **A build that fails:** add your system, your compiler and its version, or your board.
- **A pull request:** run `make test` first. GitHub runs it again on Linux and macOS. The test compares every sample, so say in the request if your change is meant to alter the sound.

## Licence

Code, weights and docs: [Apache-2.0](LICENSE). Ship [`CMUDICT-LICENSE`](CMUDICT-LICENSE) and [`NOTICE`](NOTICE) with your product. Samples: [CC0](samples/LICENSE). The name Kanti and the logo are not part of the licence, so please give a fork its own name.

Questions: [desk@kantiai.com](mailto:desk@kantiai.com)

## KANTTS fork: expressive speech

The [offline Voice Instrument](instrument/README.md) adds editable phonemes,
seeded audition and actual synth controls for pace, pitch contours, breath and
spectral colour. Build one offline HTML file from this same C engine and print
WAV for the existing ZAAGDAW sample slot. The upstream default path still
passes all 50 sample-exact tests.

The [VoiceBus](voicebus/README.md) gives the same engine a bounded, serialized
request service, optional by-value expression and cached PCM cues, with an
[ESP32-S3 playback example](firmware/esp32-s3-voicebus/README.md).
