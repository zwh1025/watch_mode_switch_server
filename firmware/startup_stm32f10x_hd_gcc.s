  .syntax unified
  .cpu cortex-m3
  .fpu softvfp
  .thumb

  .section .isr_vector,"a",%progbits
  .type g_pfnVectors, %object

g_pfnVectors:
  .word _estack
  .word Reset_Handler
  .word NMI_Handler
  .word HardFault_Handler
  .word MemManage_Handler
  .word BusFault_Handler
  .word UsageFault_Handler
  .word 0
  .word 0
  .word 0
  .word 0
  .word SVC_Handler
  .word DebugMon_Handler
  .word 0
  .word PendSV_Handler
  .word SysTick_Handler

  .macro IRQ handler
    .word \handler
    .weak \handler
    .thumb_set \handler, Default_Handler
  .endm

  IRQ WWDG_IRQHandler
  IRQ PVD_IRQHandler
  IRQ TAMPER_IRQHandler
  IRQ RTC_IRQHandler
  IRQ FLASH_IRQHandler
  IRQ RCC_IRQHandler
  IRQ EXTI0_IRQHandler
  IRQ EXTI1_IRQHandler
  IRQ EXTI2_IRQHandler
  IRQ EXTI3_IRQHandler
  IRQ EXTI4_IRQHandler
  IRQ DMA1_Channel1_IRQHandler
  IRQ DMA1_Channel2_IRQHandler
  IRQ DMA1_Channel3_IRQHandler
  IRQ DMA1_Channel4_IRQHandler
  IRQ DMA1_Channel5_IRQHandler
  IRQ DMA1_Channel6_IRQHandler
  IRQ DMA1_Channel7_IRQHandler
  IRQ ADC1_2_IRQHandler
  IRQ USB_HP_CAN1_TX_IRQHandler
  IRQ USB_LP_CAN1_RX0_IRQHandler
  IRQ CAN1_RX1_IRQHandler
  IRQ CAN1_SCE_IRQHandler
  IRQ EXTI9_5_IRQHandler
  IRQ TIM1_BRK_IRQHandler
  IRQ TIM1_UP_IRQHandler
  IRQ TIM1_TRG_COM_IRQHandler
  IRQ TIM1_CC_IRQHandler
  IRQ TIM2_IRQHandler
  IRQ TIM3_IRQHandler
  IRQ TIM4_IRQHandler
  IRQ I2C1_EV_IRQHandler
  IRQ I2C1_ER_IRQHandler
  IRQ I2C2_EV_IRQHandler
  IRQ I2C2_ER_IRQHandler
  IRQ SPI1_IRQHandler
  IRQ SPI2_IRQHandler
  IRQ USART1_IRQHandler
  IRQ USART2_IRQHandler
  IRQ USART3_IRQHandler
  IRQ EXTI15_10_IRQHandler
  IRQ RTCAlarm_IRQHandler
  IRQ USBWakeUp_IRQHandler
  IRQ TIM8_BRK_IRQHandler
  IRQ TIM8_UP_IRQHandler
  IRQ TIM8_TRG_COM_IRQHandler
  IRQ TIM8_CC_IRQHandler
  IRQ ADC3_IRQHandler
  IRQ FSMC_IRQHandler
  IRQ SDIO_IRQHandler
  IRQ TIM5_IRQHandler
  IRQ SPI3_IRQHandler
  IRQ UART4_IRQHandler
  IRQ UART5_IRQHandler
  IRQ TIM6_IRQHandler
  IRQ TIM7_IRQHandler
  IRQ DMA2_Channel1_IRQHandler
  IRQ DMA2_Channel2_IRQHandler
  IRQ DMA2_Channel3_IRQHandler
  IRQ DMA2_Channel4_5_IRQHandler

  .size g_pfnVectors, .-g_pfnVectors

  .section .text.Reset_Handler
  .weak Reset_Handler
  .type Reset_Handler, %function
  .thumb_func
Reset_Handler:
  ldr r0, =_estack
  mov sp, r0

  ldr r0, =_sdata
  ldr r1, =_edata
  ldr r2, =_sidata
  movs r3, #0
  b LoopCopyDataInit

CopyDataInit:
  ldr r4, [r2, r3]
  str r4, [r0, r3]
  adds r3, r3, #4

LoopCopyDataInit:
  adds r4, r0, r3
  cmp r4, r1
  bcc CopyDataInit

  ldr r2, =_sbss
  ldr r4, =_ebss
  movs r3, #0
  b LoopFillZerobss

FillZerobss:
  str r3, [r2]
  adds r2, r2, #4

LoopFillZerobss:
  cmp r2, r4
  bcc FillZerobss

  bl SystemInit
  bl __libc_init_array
  bl main
  bx lr

  .size Reset_Handler, .-Reset_Handler

  .section .text._init,"ax",%progbits
  .weak _init
  .type _init, %function
  .thumb_func
_init:
  bx lr
  .size _init, .-_init

  .weak _fini
  .type _fini, %function
  .thumb_func
_fini:
  bx lr
  .size _fini, .-_fini

  .section .text.Default_Handler,"ax",%progbits
  .type Default_Handler, %function
  .thumb_func
Default_Handler:
  b Default_Handler
  .size Default_Handler, .-Default_Handler

  .weak NMI_Handler
  .thumb_set NMI_Handler, Default_Handler
  .weak HardFault_Handler
  .thumb_set HardFault_Handler, Default_Handler
  .weak MemManage_Handler
  .thumb_set MemManage_Handler, Default_Handler
  .weak BusFault_Handler
  .thumb_set BusFault_Handler, Default_Handler
  .weak UsageFault_Handler
  .thumb_set UsageFault_Handler, Default_Handler
  .weak SVC_Handler
  .thumb_set SVC_Handler, Default_Handler
  .weak DebugMon_Handler
  .thumb_set DebugMon_Handler, Default_Handler
  .weak PendSV_Handler
  .thumb_set PendSV_Handler, Default_Handler
  .weak SysTick_Handler
  .thumb_set SysTick_Handler, Default_Handler

  .end
