/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KANTTS_VOICEBUS_H
#define KANTTS_VOICEBUS_H

#include <stddef.h>
#include <stdint.h>
#include "kt.h"

#define VB_RATE 24000
#define VB_HOP 192
#define VB_DEPTH 8
#define VB_TEXT_MAX 160
#define VB_IDS_MAX 256
#define VB_CUES 8

typedef enum { VB_TEXT, VB_PHONEMES, VB_CUE } vb_kind;
typedef enum {
    VB_OK = 0, VB_IDLE = 1, VB_CANCELLED = 2,
    VB_INVALID = -1, VB_FULL = -2, VB_DUPLICATE = -3,
    VB_NOT_FOUND = -4, VB_ENGINE_ERROR = -5, VB_SINK_ERROR = -6,
    VB_BUSY = -7
} vb_result;

typedef struct {
    uint32_t id, seed;
    uint8_t priority;
    vb_kind kind;
    uint16_t len;
    union { char text[VB_TEXT_MAX + 1]; uint8_t ids[VB_IDS_MAX]; uint8_t cue; } input;
    /* Opt-in only; copied by value. Cached PCM cues have no expression. */
    uint8_t expressive;
    kt_expression expression;
} vb_request;

typedef struct {
    uint32_t id, delivered_samples;
    int engine_samples;
    vb_result result;
} vb_receipt;

/* Writer must consume/copy before returning, and return zero on success.
 * Control pump runs at each PCM hop, before writing. It may submit or cancel
 * requests on this bus, but must not call step/init or enter the engine.
 * On a dual-core engine both callbacks may run on the sound core. */
typedef int (*vb_writer)(const int16_t *, size_t, void *);
typedef void (*vb_control)(void *);

typedef struct {
    vb_request pending[VB_DEPTH];
    struct { const int16_t *pcm; size_t len; } cue[VB_CUES];
    uint8_t count, active_priority;
    uint32_t active_id;
    vb_receipt last;
    vb_writer write;
    vb_control control;
    void *user;
} voicebus;

/* Single owner and only one active synthesis in the process. Not thread-safe.
 * Other tasks should hand requests to the owner via a platform queue.
 * Cache PCM is borrowed, immutable, mono 24 kHz, and must outlive the bus use. */
vb_result vb_init(voicebus *, vb_writer, vb_control, void *);
vb_result vb_register_cue(voicebus *, uint8_t, const int16_t *, size_t);
vb_result vb_submit(voicebus *, const vb_request *, int interrupt_lower);
vb_result vb_cancel(voicebus *, uint32_t);
vb_result vb_step(voicebus *, vb_receipt *);
#endif
