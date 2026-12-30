/* SPDX-License-Identifier: Apache-2.0 */
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static SemaphoreHandle_t go, done;
static void (*job)(void *);
static void *job_arg;

static void worker(void *ignored) {
    (void)ignored;
    for (;;) {
        xSemaphoreTake(go, portMAX_DELAY);
        job(job_arg);
        xSemaphoreGive(done);
    }
}

bool vb_start_sound_core(void) {
    go = xSemaphoreCreateBinary();
    done = xSemaphoreCreateBinary();
    if (go && done && xTaskCreatePinnedToCore(worker, "vb_sound", 8192, NULL,
                                               5, NULL, 1) == pdPASS)
        return true;
    if (go) vSemaphoreDelete(go);
    if (done) vSemaphoreDelete(done);
    return false;
}

void kt_fork(void (*fn)(void *), void *arg) {
    job = fn;
    job_arg = arg;
    xSemaphoreGive(go);
}

void kt_join(void) { xSemaphoreTake(done, portMAX_DELAY); }
