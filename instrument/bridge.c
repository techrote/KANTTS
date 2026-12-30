/* Wasm ABI: pointers are byte offsets in exported memory, not process handles. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "kt.h"
#include "g2p.h"

#define MAX_PCM (24 * 24000)
static char text_input[512];
static uint8_t phones[KT_MAX_TOK];
static int16_t pcm[MAX_PCM];
static float patch[7];
static int used, overflow;

uintptr_t voice_text(void) { return (uintptr_t)text_input; }
uintptr_t voice_phones(void) { return (uintptr_t)phones; }
uintptr_t voice_pcm(void) { return (uintptr_t)pcm; }
uintptr_t voice_patch(void) { return (uintptr_t)patch; }
int voice_tokenize(void) {
    text_input[sizeof text_input - 1] = 0;
    return esp_g2p_text_to_ids(text_input, phones, sizeof phones, NULL);
}
static void collect(const int16_t *p, int n, void *ignored) {
    (void)ignored;
    if (n < 0 || used + n > MAX_PCM) { overflow = 1; return; }
    memcpy(pcm + used, p, (size_t)n * sizeof *p);
    used += n;
}
int voice_render(int n, uint32_t seed) {
    const kt_expression e = { patch[0], {patch[1], patch[2], patch[3], patch[4]}, patch[5], patch[6] };
    used = overflow = 0;
    text_input[sizeof text_input - 1] = 0;
    const int code = n ? kt_ids_ex(phones, n, seed, &e, collect, NULL)
                       : kt_say_ex(text_input, seed, &e, collect, NULL);
    return overflow ? -3 : code < 0 ? code : used;
}
