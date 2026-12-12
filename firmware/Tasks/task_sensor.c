#include "tasks.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "app_data.h"
#include "app_heartbeat.h"
#include "app_log.h"
#include "bsp_adc.h"
#include "bsp_rtc.h"
#include "task.h"

void task_sensor(void* argument) {
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t log_divider = 0U;

    for (;;) {
        app_heartbeat_mark(APP_HB_SENSOR);

        const uint16_t raw = bsp_adc_read_pot_raw();
        const uint8_t heart_rate = bsp_adc_raw_to_heart_rate(raw);
        const uint8_t battery = 87U; /* no battery divider in M3 */
        const int64_t unix_time = (int64_t)bsp_rtc_get_counter();

        app_data_set_sensor(raw, heart_rate, battery, unix_time);

        if ((log_divider++ % 10U) == 0U) {
            app_log_printf(APP_LOG_INFO, "sensor adc=%u hr=%u bat=%u rtc=%ld",
                           (unsigned)raw, (unsigned)heart_rate, (unsigned)battery,
                           (long)unix_time);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U));
    }
}
