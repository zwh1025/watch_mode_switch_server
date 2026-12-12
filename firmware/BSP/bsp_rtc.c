#include "bsp_rtc.h"

#include "app_config.h"
#include "bsp_delay.h"
#include <stddef.h>

#include "stm32f10x.h"

#define RTC_BACKUP_MAGIC 0xA5A5U
#define RTC_BACKUP_REG   BKP_DR1

static int rtc_configure_lse(void) {
    RCC_LSEConfig(RCC_LSE_ON);

    uint32_t timeout = 2000U;
    while (RCC_GetFlagStatus(RCC_FLAG_LSERDY) == RESET && timeout-- > 0U) {
        bsp_delay_ms(1U);
    }
    if (timeout == 0U) {
        RCC_LSEConfig(RCC_LSE_OFF);
        return -1;
    }

    RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
    RCC_RTCCLKCmd(ENABLE);
    RTC_WaitForSynchro();
    RTC_WaitForLastTask();
    RTC_SetPrescaler(32767U);
    RTC_WaitForLastTask();
    return 0;
}

static int rtc_configure_lsi(void) {
    RCC_LSICmd(ENABLE);

    uint32_t timeout = 100U;
    while (RCC_GetFlagStatus(RCC_FLAG_LSIRDY) == RESET && timeout-- > 0U) {
        bsp_delay_ms(1U);
    }
    if (timeout == 0U) {
        return -1;
    }

    RCC_RTCCLKConfig(RCC_RTCCLKSource_LSI);
    RCC_RTCCLKCmd(ENABLE);
    RTC_WaitForSynchro();
    RTC_WaitForLastTask();
    RTC_SetPrescaler(39999U);
    RTC_WaitForLastTask();
    return 0;
}

int bsp_rtc_init(void) {
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    if (BKP_ReadBackupRegister(RTC_BACKUP_REG) == RTC_BACKUP_MAGIC) {
        RCC_RTCCLKCmd(ENABLE);
        RTC_WaitForSynchro();
        RTC_WaitForLastTask();
        return 0;
    }

    BKP_DeInit();
    int result = rtc_configure_lse();
    int used_lsi = 0;
    if (result != 0) {
        result = rtc_configure_lsi();
        used_lsi = 1;
    }
    if (result != 0) {
        return -1;
    }

    RTC_SetCounter((uint32_t)APP_RTC_DEFAULT_EPOCH);
    RTC_WaitForLastTask();
    BKP_WriteBackupRegister(RTC_BACKUP_REG, RTC_BACKUP_MAGIC);
    return used_lsi;
}

uint32_t bsp_rtc_get_counter(void) {
    return RTC_GetCounter();
}

void bsp_rtc_set_counter(uint32_t counter) {
    RTC_SetCounter(counter);
    RTC_WaitForLastTask();
}

void bsp_rtc_get_datetime(bsp_datetime_t* out) {
    if (out == NULL) {
        return;
    }

    uint32_t seconds = bsp_rtc_get_counter() + (uint32_t)APP_TIMEZONE_OFFSET_SEC;
    const uint32_t days = seconds / 86400U;
    uint32_t rem = seconds % 86400U;

    out->hour = (uint8_t)(rem / 3600U);
    rem %= 3600U;
    out->minute = (uint8_t)(rem / 60U);
    out->second = (uint8_t)(rem % 60U);

    /* Howard Hinnant's civil_from_days, using days since 1970-01-01. */
    int32_t z = (int32_t)days + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const uint32_t doe = (uint32_t)(z - era * 146097);
    const uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    const int32_t y = (int32_t)yoe + era * 400;
    const uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    const uint32_t mp = (5U * doy + 2U) / 153U;
    const uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;
    const uint32_t m = mp < 10U ? mp + 3U : mp - 9U;

    out->year = (uint16_t)(y + (m <= 2U ? 1 : 0));
    out->month = (uint8_t)m;
    out->day = (uint8_t)d;

    /* 1970-01-01 was a Thursday. */
    const uint32_t weekday = (days + 4U) % 7U; /* 0=Sunday */
    out->weekday = (uint8_t)(weekday == 0U ? 7U : weekday);
}
