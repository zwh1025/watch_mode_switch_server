#include "FreeRTOS.h"
#include "app_main.h"
#include "stm32f10x.h"
#include "task.h"

int main(void) {
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);
    app_main();

    vTaskStartScheduler();

    /* The scheduler should never return. If it does, stop in a safe state. */
    for (;;) {
    }
}
