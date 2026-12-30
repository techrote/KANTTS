/* SPDX-License-Identifier: Apache-2.0 */
#include "voicebus.h"
#include "kt.h"
#include "g2p.h"
#include <limits.h>
#include <string.h>

typedef char check_hop[(VB_HOP == KT_HOP) ? 1 : -1];

vb_result vb_init(voicebus *b, vb_writer write, vb_control control, void *user) {
    if (!b || !write) return VB_INVALID;
    memset(b, 0, sizeof *b);
    b->write = write;
    b->control = control;
    b->user = user;
    kt_init();
    return VB_OK;
}

vb_result vb_register_cue(voicebus *b, uint8_t i, const int16_t *pcm, size_t n) {
    if (!b || i >= VB_CUES || !pcm || !n || n > INT_MAX) return VB_INVALID;
    if (b->active_id) return VB_BUSY;
    b->cue[i].pcm = pcm;
    b->cue[i].len = n;
    return VB_OK;
}

vb_result vb_submit(voicebus *b, const vb_request *r, int interrupt_lower) {
    if (!b || !b->write || !r || !r->id || r->expressive > 1) return VB_INVALID;
    if (r->kind == VB_CUE && r->expressive) return VB_INVALID;
    if (r->kind == VB_TEXT) {
        if (!r->len || r->len > VB_TEXT_MAX || r->input.text[r->len] != '\0' ||
            memchr(r->input.text, '\0', r->len)) return VB_INVALID;
    } else if (r->kind == VB_PHONEMES) {
        if (r->len < 2 || r->len > VB_IDS_MAX) return VB_INVALID;
        for (uint16_t i = 0; i < r->len; ++i)
            if (r->input.ids[i] >= ESP_PH_VOCAB_SIZE) return VB_INVALID;
    } else if (r->kind == VB_CUE) {
        if (r->input.cue >= VB_CUES || !b->cue[r->input.cue].pcm) return VB_NOT_FOUND;
    } else return VB_INVALID;
    if (r->id == b->active_id) return VB_DUPLICATE;
    for (uint8_t i = 0; i < b->count; ++i)
        if (r->id == b->pending[i].id) return VB_DUPLICATE;
    if (b->count == VB_DEPTH) return VB_FULL;
    b->pending[b->count++] = *r;
    if (interrupt_lower && b->active_id && r->priority > b->active_priority &&
        b->last.result == VB_OK) b->last.result = VB_CANCELLED;
    return VB_OK;
}

static void erase(voicebus *b, uint8_t pos) {
    --b->count;
    memmove(b->pending + pos, b->pending + pos + 1,
            (size_t)(b->count - pos) * sizeof b->pending[0]);
}

vb_result vb_cancel(voicebus *b, uint32_t id) {
    if (!b || !id) return VB_INVALID;
    if (id == b->active_id) {
        if (b->last.result == VB_OK) b->last.result = VB_CANCELLED;
        return VB_OK;
    }
    for (uint8_t i = 0; i < b->count; ++i) {
        if (b->pending[i].id == id) { erase(b, i); return VB_OK; }
    }
    return VB_NOT_FOUND;
}

static void hop(const int16_t *pcm, int n, void *user) {
    voicebus *b = user;
    if (b->control) b->control(b->user);
    if (b->last.result != VB_OK) return;
    if (n < 1 || n > VB_HOP || !pcm) { b->last.result = VB_ENGINE_ERROR; return; }
    if (b->write(pcm, (size_t)n, b->user)) { b->last.result = VB_SINK_ERROR; return; }
    b->last.delivered_samples += (uint32_t)n;
}

vb_result vb_step(voicebus *b, vb_receipt *receipt) {
    if (!b || !b->write) return VB_INVALID;
    if (b->active_id) return VB_BUSY;
    if (!b->count) return VB_IDLE;
    uint8_t highest = 0;
    for (uint8_t i = 1; i < b->count; ++i)
        if (b->pending[i].priority > b->pending[highest].priority) highest = i;
    const vb_request r = b->pending[highest];
    erase(b, highest);
    b->active_id = r.id;
    b->active_priority = r.priority;
    b->last = (vb_receipt){ .id = r.id, .result = VB_OK };
    int n;
    if (r.kind == VB_TEXT) n = r.expressive
        ? kt_say_ex(r.input.text, r.seed, &r.expression, hop, b)
        : kt_say(r.input.text, r.seed, hop, b);
    else if (r.kind == VB_PHONEMES) n = r.expressive
        ? kt_ids_ex(r.input.ids, r.len, r.seed, &r.expression, hop, b)
        : kt_ids(r.input.ids, r.len, r.seed, hop, b);
    else {
        size_t i = 0;
        n = (int)b->cue[r.input.cue].len;
        while (i < (size_t)n && b->last.result == VB_OK) {
            const size_t remaining = (size_t)n - i;
            const int chunk = remaining < VB_HOP ? (int)remaining : VB_HOP;
            hop(b->cue[r.input.cue].pcm + i, chunk, b);
            i += (size_t)chunk;
        }
    }
    b->last.engine_samples = n;
    if (b->last.result == VB_OK && (n <= 0 || (uint32_t)n != b->last.delivered_samples))
        b->last.result = VB_ENGINE_ERROR;
    b->active_id = 0;
    if (receipt) *receipt = b->last;
    return b->last.result;
}
