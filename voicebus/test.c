/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "kt.h"
#include "g2p.h"
#include "voicebus.h"

#ifdef KT_DUAL
#include <pthread.h>

static pthread_t sound;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static void (*pending_fn)(void *);
static void *pending_arg;
static int stop;
static unsigned sound_hops;

static void *worker(void *unused) {
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!stop && !pending_fn) pthread_cond_wait(&changed, &lock);
        if (stop) break;
        void (*fn)(void *) = pending_fn;
        void *arg = pending_arg;
        pthread_mutex_unlock(&lock);
        fn(arg);
        pthread_mutex_lock(&lock);
        pending_fn = NULL;
        pthread_cond_broadcast(&changed);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}
void kt_fork(void (*fn)(void *), void *arg) {
    pthread_mutex_lock(&lock);
    assert(!pending_fn);
    pending_fn = fn;
    pending_arg = arg;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}
void kt_join(void) {
    pthread_mutex_lock(&lock);
    while (pending_fn) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
}
#endif

typedef struct { uint32_t hash, count, calls; size_t largest; int fail; } capture;
static capture observed;
static voicebus bus;
static unsigned control_mode;
static vb_request interrupting;
static void reset(capture *c) { *c = (capture){.hash = 2166136261u}; }
static void append(const int16_t *pcm, int n, void *ptr) {
    capture *c = ptr;
    for (int i = 0; i < n; ++i) {
        const uint16_t a = (uint16_t)pcm[i];
        c->hash = (c->hash ^ (a & 255u)) * 16777619u;
        c->hash = (c->hash ^ (a >> 8)) * 16777619u;
    }
    c->count += (unsigned)n;
    ++c->calls;
    if ((size_t)n > c->largest) c->largest = (size_t)n;
}
static int write_samples(const int16_t *pcm, size_t n, void *ptr) {
    assert(n <= VB_HOP && n > 0);
    if (((capture *)ptr)->fail) return -1;
#ifdef KT_DUAL
    if (pthread_equal(pthread_self(), sound)) ++sound_hops;
#endif
    append(pcm, (int)n, ptr);
    return 0;
}
static void control(void *ptr) {
    (void)ptr;
    if (control_mode == 1 && observed.calls == 1) {
        assert(vb_submit(&bus, &interrupting, 1) == VB_OK);
        assert(vb_step(&bus, NULL) == VB_BUSY);
        control_mode = 0;
    } else if (control_mode == 2) {
        assert(vb_cancel(&bus, bus.active_id) == VB_OK);
        control_mode = 0;
    }
}
static vb_request text(uint32_t id, unsigned pri, const char *s) {
    vb_request r = {.id=id, .seed=0x5eed1234u, .priority=(uint8_t)pri, .kind=VB_TEXT,
                    .len=(uint16_t)strlen(s)};
    memcpy(r.input.text, s, r.len + 1);
    return r;
}

int main(void) {
#ifdef KT_DUAL
    assert(pthread_create(&sound, NULL, worker, NULL) == 0);
#endif
    vb_receipt receipt;
    assert(vb_init(&bus, write_samples, control, &observed) == VB_OK);
    assert(vb_step(&bus, NULL) == VB_IDLE);
    vb_request r = text(1, 0, "The control room is ready.");
    capture reference;
    reset(&reference);
    const int n = kt_say(r.input.text, r.seed, append, &reference);
    assert(n > 0 && (uint32_t)n == reference.count);
    reset(&observed);
    assert(vb_submit(&bus, &r, 0) == VB_OK);
    r.input.text[0] = 'Z';
    assert(vb_step(&bus, &receipt) == VB_OK && receipt.id == 1);
    assert(receipt.delivered_samples == reference.count && observed.hash == reference.hash);

    vb_request p = {.id=2, .seed=r.seed, .kind=VB_PHONEMES};
    const int l = esp_g2p_text_to_ids("Voice check.", p.input.ids, VB_IDS_MAX, NULL);
    assert(l >= 2 && l <= VB_IDS_MAX);
    p.len = (uint16_t)l;
    reset(&reference); reset(&observed);
    assert(kt_ids(p.input.ids, p.len, p.seed, append, &reference) > 0);
    assert(vb_submit(&bus, &p, 0) == VB_OK && vb_step(&bus, &receipt) == VB_OK);
    assert(receipt.id == 2 && observed.hash == reference.hash && observed.count == reference.count);
    p.input.ids[0] = ESP_PH_VOCAB_SIZE;
    assert(vb_submit(&bus, &p, 0) == VB_INVALID);
    p.len = 1;
    assert(vb_submit(&bus, &p, 0) == VB_INVALID);

    r = text(101, 0, "The control room is ready.");
    r.expressive = 1;
    r.expression = (kt_expression){.rate=1.4f, .pitch={-4,5,2,-3}, .breath=.6f, .colour=-.5f};
    reset(&reference); reset(&observed);
    assert(kt_say_ex(r.input.text, r.seed, &r.expression, append, &reference) > 0);
    assert((int)reference.count < n);
    assert(vb_submit(&bus, &r, 0) == VB_OK);
    r.expression.rate = .5f;
    r.expression.pitch[0] = 12;
    assert(vb_step(&bus, &receipt) == VB_OK && receipt.id == 101);
    assert(observed.count == reference.count && observed.hash == reference.hash);
    p.len = (uint16_t)esp_g2p_text_to_ids("Voice check.", p.input.ids, VB_IDS_MAX, NULL);
    p.id = 102; p.expressive = 1; p.expression = (kt_expression){.breath=.7f};
    reset(&reference); reset(&observed);
    assert(kt_ids_ex(p.input.ids,p.len,p.seed,&p.expression,append,&reference) > 0);
    assert(vb_submit(&bus,&p,0) == VB_OK && vb_step(&bus,&receipt) == VB_OK);
    assert(receipt.id == 102 && reference.count == observed.count && reference.hash == observed.hash);

    static const int16_t cue[400] = {[0]=1000, [399]=-1000};
    vb_request q = {.id=3, .kind=VB_CUE, .input.cue=0};
    assert(vb_submit(&bus, &q, 0) == VB_NOT_FOUND);
    assert(vb_register_cue(&bus, 0, cue, 400) == VB_OK);
    q.expressive = 1;
    assert(vb_submit(&bus, &q, 0) == VB_INVALID);
    q.expressive = 0;
    reset(&observed); reset(&reference); append(cue, 400, &reference);
    assert(vb_submit(&bus, &q, 0) == VB_OK && vb_step(&bus, &receipt) == VB_OK);
    assert(observed.calls == 3 && observed.largest == VB_HOP && observed.hash == reference.hash);

    for (unsigned i = 0; i < VB_DEPTH; ++i) {
        q.id = 10 + i; q.priority = (i == 3 || i == 4) ? 2 : 1;
        assert(vb_submit(&bus, &q, 0) == VB_OK);
    }
    assert(vb_submit(&bus, &q, 0) == VB_DUPLICATE);
    q.id = 99;
    assert(vb_submit(&bus, &q, 0) == VB_FULL);
    assert(vb_cancel(&bus, 12) == VB_OK);
    assert(vb_cancel(&bus, 12) == VB_NOT_FOUND);
    const uint32_t order[] = {13, 14, 10, 11, 15, 16, 17};
    for (size_t i = 0; i < sizeof order / sizeof *order; ++i)
        assert(vb_step(&bus, &receipt) == VB_OK && receipt.id == order[i]);
    assert(vb_step(&bus, &receipt) == VB_IDLE);

    reset(&observed);
    r = text(91, 1, "This should stop on a hop boundary.");
    interrupting = (vb_request){.id=92, .priority=2, .kind=VB_CUE, .input.cue=0};
    assert(vb_submit(&bus, &r, 0) == VB_OK);
    control_mode = 1;
    assert(vb_step(&bus, &receipt) == VB_CANCELLED);
    assert(receipt.delivered_samples == VB_HOP && observed.calls == 1);
    assert(receipt.engine_samples > (int)receipt.delivered_samples);
    assert(vb_step(&bus, &receipt) == VB_OK && receipt.id == 92);

    reset(&observed);
    assert(vb_submit(&bus, &q, 0) == VB_OK);
    control_mode = 2;
    assert(vb_step(&bus, &receipt) == VB_CANCELLED && observed.count == 0);
    assert(vb_submit(&bus, &q, 0) == VB_OK);
    observed.fail = 1;
    assert(vb_step(&bus, &receipt) == VB_SINK_ERROR && observed.count == 0);

#ifdef KT_DUAL
    assert(sound_hops > 0);
    pthread_mutex_lock(&lock);
    stop = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    assert(pthread_join(sound, NULL) == 0);
    puts("VoiceBus: dual-core-style sound-worker handoff passed");
#endif
    puts("VoiceBus: deterministic text/phonemes, cache, FIFO priority, overflow, cancel and sink failure passed");
}
