#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "kt.h"
#include "g2p.h"

typedef struct { uint32_t hash; int count; } result;
static void sink(const int16_t *v, int n, void *user) {
    result *out = user;
    assert(n > 0 && n <= KT_HOP);
    for (int i = 0; i < n; ++i) out->hash = (out->hash ^ (uint16_t)v[i]) * 16777619u;
    out->count += n;
}
static result render(const kt_expression *ex, uint32_t seed) {
    result r = {2166136261u, 0};
    int n = kt_say_ex("The relay is ready.", seed, ex, sink, &r);
    assert(n > 0 && n == r.count);
    return r;
}
int main(void) {
    const uint32_t seed = 27;
    const kt_expression neutral = {0};
    const result base = render(NULL, seed), zero = render(&neutral, seed);
    assert(base.hash == zero.hash && base.count == zero.count);
    kt_expression ex = {.rate = 1.4f};
    assert(render(&ex, seed).count < base.count);
    ex.rate = 0.6f;
    assert(render(&ex, seed).count > base.count);
    ex = (kt_expression){.pitch = {-5, 8, 2, -6}};
    const result bend = render(&ex, seed);
    assert(bend.count == base.count && bend.hash != base.hash);
    assert(render(&ex, seed).hash == bend.hash);
    assert(render(&ex, seed + 1).hash != bend.hash);
    ex = (kt_expression){.breath = 0.6f};
    assert(render(&ex, seed).hash != base.hash);
    ex = (kt_expression){.colour = -0.7f};
    assert(render(&ex, seed).hash != base.hash);
    ex = (kt_expression){.rate = INFINITY, .pitch = {NAN}, .breath = -8, .colour = NAN};
    assert(render(&ex, seed).hash == base.hash);
    uint8_t ids[KT_MAX_TOK];
    const int n = esp_g2p_text_to_ids("The relay is ready.", ids, sizeof ids, NULL);
    result a = {2166136261u, 0}, b = a;
    assert(n > 0 && kt_ids_ex(ids, n, seed, NULL, sink, &a) == a.count && a.count > 0);
    ids[4] = ids[4] == 29 ? 17 : 29;
    assert(kt_ids_ex(ids, n, seed, NULL, sink, &b) == b.count && b.hash != a.hash);
    ids[4] = 255;
    assert(kt_ids_ex(ids, n, seed, NULL, sink, &b) == -1);
    puts("Expression: neutral parity, duration, contour, breath, tilt, seed, editable IDs and bounds passed");
}
