#include "app_data.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

static app_data_t g_data;
static SemaphoreHandle_t g_mutex;

void app_data_init(void) {
    g_mutex = xSemaphoreCreateMutex();
    g_data.uptime_sec = 0U;
    g_data.unix_time = 0;
    g_data.adc_raw = 0U;
    g_data.heart_rate = 0U;
    g_data.battery = 87U;
    g_data.key_bits = 0U;
    g_data.mode = 0U;
    g_data.report_seq = 0U;
}

void app_data_snapshot(app_data_t* out) {
    if (out == NULL) {
        return;
    }
    if (g_mutex != NULL) {
        (void)xSemaphoreTake(g_mutex, portMAX_DELAY);
    }
    *out = g_data;
    if (g_mutex != NULL) {
        (void)xSemaphoreGive(g_mutex);
    }
}

void app_data_set_sensor(uint16_t adc_raw, uint8_t heart_rate, uint8_t battery,
                         int64_t unix_time) {
    if (g_mutex != NULL) {
        (void)xSemaphoreTake(g_mutex, portMAX_DELAY);
    }
    g_data.adc_raw = adc_raw;
    g_data.heart_rate = heart_rate;
    g_data.battery = battery;
    g_data.unix_time = unix_time;
    if (g_mutex != NULL) {
        (void)xSemaphoreGive(g_mutex);
    }
}

void app_data_set_keys(uint8_t key_bits) {
    if (g_mutex != NULL) {
        (void)xSemaphoreTake(g_mutex, portMAX_DELAY);
    }
    g_data.key_bits = key_bits;
    if (g_mutex != NULL) {
        (void)xSemaphoreGive(g_mutex);
    }
}

void app_data_set_mode(uint8_t mode) {
    if (g_mutex != NULL) {
        (void)xSemaphoreTake(g_mutex, portMAX_DELAY);
    }
    g_data.mode = mode;
    if (g_mutex != NULL) {
        (void)xSemaphoreGive(g_mutex);
    }
}
