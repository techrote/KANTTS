/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kt.h"
#include "voicebus.h"

typedef enum { VB_CMD_SUBMIT, VB_CMD_INTERRUPT, VB_CMD_CANCEL, VB_CMD_STATUS } command_type;
typedef struct { command_type type; vb_request req; } command;
typedef struct {
    voicebus bus;
    QueueHandle_t commands;
    i2s_chan_handle_t tx;
    int64_t started, first_pcm, first_dma, write_us;
    uint32_t dma_errors, pcm_hash;
} service;
static service v;

#define CUE_LIMIT (VB_RATE * 2)
static EXT_RAM_BSS_ATTR int16_t cached[2][CUE_LIMIT];
typedef struct { int16_t *pcm; size_t length; bool overflow; } cache_fill;

void kt_tick(void) {
    static int64_t last[2];
    const int core = xPortGetCoreID();
    const int64_t now = esp_timer_get_time();
    if (now - last[core] >= 30000) {
        vTaskDelay(1);
        last[core] = esp_timer_get_time();
    }
}

static void cache_sink(const int16_t *pcm, int n, void *ptr) {
    cache_fill *c = ptr;
    if (n < 0 || (size_t)n > CUE_LIMIT - c->length) { c->overflow = true; return; }
    memcpy(c->pcm + c->length, pcm, (size_t)n * sizeof *pcm);
    c->length += (size_t)n;
}

static void pump(void *ptr) {
    service *s = ptr;
    command c;
    /* Bound work per hop even if commands arrive faster than synthesis. */
    for (unsigned i = 0; i < 4 && xQueueReceive(s->commands, &c, 0) == pdTRUE; ++i) {
        if (c.type == VB_CMD_STATUS) {
            printf("status active=%" PRIu32 " pending=%u i2s=%s int_free=%zu int_low=%zu psram_free=%zu\n",
                   s->bus.active_id, (unsigned)s->bus.count, s->tx ? "on" : "off",
                   heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                   heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                   heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        } else {
            const vb_result r = c.type == VB_CMD_CANCEL
                ? vb_cancel(&s->bus, c.req.id)
                : vb_submit(&s->bus, &c.req, c.type == VB_CMD_INTERRUPT);
            printf("%s id=%" PRIu32 " result=%d\n", c.type == VB_CMD_CANCEL ? "cancel" : "submit",
                   c.req.id, (int)r);
        }
    }
}

static int play(const int16_t *pcm, size_t count, void *ptr) {
    service *s = ptr;
    const int64_t now = esp_timer_get_time();
    if (s->first_pcm < 0) s->first_pcm = now - s->started;
    if (s->tx) {
        size_t written = 0;
        const size_t bytes = count * sizeof *pcm;
        const esp_err_t ret = i2s_channel_write(s->tx, pcm, bytes, &written, 100);
        const int64_t end = esp_timer_get_time();
        s->write_us += end - now;
        if (ret != ESP_OK || written != bytes) { ++s->dma_errors; return -1; }
        if (s->first_dma < 0) s->first_dma = end - s->started;
    }
    for (size_t i = 0; i < count; ++i) {
        const uint16_t a = (uint16_t)pcm[i];
        s->pcm_hash = (s->pcm_hash ^ (a & 255u)) * 16777619u;
        s->pcm_hash = (s->pcm_hash ^ (a >> 8)) * 16777619u;
    }
    return 0;
}

static i2s_chan_handle_t setup_audio(void) {
#ifdef CONFIG_VB_ENABLE_I2S
    const int bclk = CONFIG_VB_BCLK, ws = CONFIG_VB_WS, dout = CONFIG_VB_DOUT;
    if (bclk < 0 || ws < 0 || dout < 0 || !GPIO_IS_VALID_OUTPUT_GPIO(bclk) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(ws) || !GPIO_IS_VALID_OUTPUT_GPIO(dout) ||
        bclk == ws || bclk == dout || ws == dout) {
        puts("i2s disabled: configure three distinct valid output GPIOs");
        return NULL;
    }
    i2s_chan_handle_t tx = NULL;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = 6;
    channel.dma_frame_num = VB_HOP;
    channel.auto_clear = true;
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(VB_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = bclk, .ws = ws,
                      .dout = dout, .din = I2S_GPIO_UNUSED }
    };
    config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    esp_err_t err = i2s_new_channel(&channel, &tx, NULL);
    if (err == ESP_OK) err = i2s_channel_init_std_mode(tx, &config);
    if (err == ESP_OK) err = i2s_channel_enable(tx);
    if (err == ESP_OK) return tx;
    printf("i2s disabled: %s\n", esp_err_to_name(err));
    if (tx) i2s_del_channel(tx);
#endif
    return NULL;
}

static void service_task(void *ptr) {
    service *s = ptr;
#ifdef CONFIG_VB_DUAL
    extern bool vb_start_sound_core(void);
    if (!vb_start_sound_core()) { puts("voicebus: sound core startup failed"); vTaskDelete(NULL); return; }
#endif
    const int64_t init_start = esp_timer_get_time();
    vb_init(&s->bus, play, pump, s);
    const int64_t init_us = esp_timer_get_time() - init_start;
    const char *phrases[] = {"Ready.", "Muted."};
    for (uint8_t i = 0; i < 2; ++i) {
        cache_fill c = { .pcm = cached[i] };
        const int n = kt_say(phrases[i], 0x5eed1234u, cache_sink, &c);
        if (!c.overflow && n > 0 && (size_t)n == c.length)
            vb_register_cue(&s->bus, i, c.pcm, c.length);
    }
    printf("voicebus ready init_us=%" PRId64 " rate=%d i2s=%s cached=%u\n",
           init_us, VB_RATE, s->tx ? "on" : "off",
           (unsigned)((s->bus.cue[0].pcm != NULL) + (s->bus.cue[1].pcm != NULL)));
    for (;;) {
        pump(s);
        if (!s->bus.count) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        const uint32_t old_errors = s->dma_errors;
        s->started = esp_timer_get_time();
        s->first_pcm = s->first_dma = -1;
        s->write_us = 0;
        s->pcm_hash = 2166136261u;
        vb_receipt r;
        const vb_result result = vb_step(&s->bus, &r);
        printf("result id=%" PRIu32 " status=%d engine_samples=%d delivered=%" PRIu32
               " elapsed_us=%" PRId64 " first_pcm_us=%" PRId64 " first_dma_us=%" PRId64
               " dma_write_us=%" PRId64 " dma_errors=%" PRIu32 " pcm_fnv=%" PRIu32
               " int_low=%zu\n", r.id, (int)result, r.engine_samples, r.delivered_samples,
               esp_timer_get_time() - s->started, s->first_pcm, s->first_dma, s->write_us,
               s->dma_errors - old_errors, s->pcm_hash,
               heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    }
}

static bool number(char **p, uint32_t max, uint32_t *v) {
    while (**p == ' ' || **p == '\t') ++*p;
    if (**p < '0' || **p > '9') return false;
    char *end;
    errno = 0;
    const unsigned long n = strtoul(*p, &end, 10);
    if (errno || n > max || (*end && *end != ' ' && *end != '\t')) return false;
    *v = (uint32_t)n; *p = end; return true;
}

static bool parse(char *line, command *c) {
    memset(c, 0, sizeof *c);
    c->req.seed = 0x5eed1234u;
    if (!strcmp(line, "status")) { c->type = VB_CMD_STATUS; return true; }
    char *args = strchr(line, ' ');
    if (!args) return false;
    *args++ = '\0';
    if (!number(&args, UINT32_MAX, &c->req.id) || !c->req.id) return false;
    if (!strcmp(line, "cancel")) {
        while (*args == ' ' || *args == '\t') ++args;
        c->type = VB_CMD_CANCEL; return !*args;
    }
    uint32_t priority;
    if (!number(&args, UINT8_MAX, &priority)) return false;
    c->req.priority = (uint8_t)priority;
    while (*args == ' ' || *args == '\t') ++args;
    if (!strcmp(line, "say") || !strcmp(line, "alert")) {
        size_t n = strlen(args);
        if (!n || n > VB_TEXT_MAX) return false;
        c->type = !strcmp(line, "alert") ? VB_CMD_INTERRUPT : VB_CMD_SUBMIT;
        c->req.kind = VB_TEXT;
        c->req.len = (uint16_t)n;
        memcpy(c->req.input.text, args, n + 1);
        return true;
    }
    if (!strcmp(line, "cue")) {
        uint32_t cue;
        if (!number(&args, VB_CUES - 1, &cue)) return false;
        while (*args == ' ' || *args == '\t') ++args;
        c->req.kind = VB_CUE;
        c->req.input.cue = (uint8_t)cue;
        return !*args;
    }
    if (!strcmp(line, "ids")) {
        c->req.kind = VB_PHONEMES;
        while (*args) {
            uint32_t id;
            if (c->req.len >= VB_IDS_MAX || !number(&args, UINT8_MAX, &id)) return false;
            c->req.input.ids[c->req.len++] = (uint8_t)id;
            while (*args == ' ' || *args == '\t') ++args;
        }
        return c->req.len >= 2;
    }
    return false;
}

void app_main(void) {
    v.commands = xQueueCreate(VB_DEPTH, sizeof(command));
    if (!v.commands) { puts("voicebus: command queue allocation failed"); return; }
    v.tx = setup_audio();
    if (xTaskCreatePinnedToCore(service_task, "vb_service", 12288, &v, 5, NULL, 0) != pdPASS) {
        puts("voicebus: service startup failed");
        if (v.tx) { i2s_channel_disable(v.tx); i2s_del_channel(v.tx); }
        vQueueDelete(v.commands);
        return;
    }
    static char line[4 * VB_IDS_MAX + 40];
    size_t len = 0;
    bool overflow = false;
    for (;;) {
        const int ch = getchar();
        if (ch == EOF) { clearerr(stdin); vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        if (ch == '\r' || ch == '\n') {
            line[len] = '\0';
            if (overflow) puts("input too long");
            else if (len) {
                command c;
                if (!parse(line, &c))
                    puts("commands: say/alert ID PRIORITY TEXT | ids ID PRIORITY IDS... | cue ID PRIORITY SLOT | cancel ID | status");
                else if (xQueueSend(v.commands, &c, 0) != pdTRUE) puts("command queue full");
            }
            len = 0;
            overflow = false;
        } else if (len + 1 < sizeof line) line[len++] = (char)ch;
        else overflow = true;
    }
}
