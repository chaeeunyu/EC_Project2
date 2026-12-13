#include "ecSTM32F4v2.h"
#include <stdio.h>

#define RAIN_AO  PA_4
#define RAIN_DO  PB_0

int main(void){
    RCC_PLL_init();
    SysTick_init();
    USART_init(USART2, PA_2, PA_3, BAUD_9600);

    JADC_init(RAIN_AO);                     // 1ch injected, SW start
    GPIO_init(RAIN_DO, INPUT);
    GPIO_pupd(RAIN_DO, PULL_UP);

    uint32_t ao_min = 4095, ao_max = 0;
    char msg[64];

    while(1){
        uint32_t ao = JADC_read_poll();     // 0 ~ 4095 (12-bit)
        uint32_t dout = GPIO_read(RAIN_DO);

        if(ao < ao_min) ao_min = ao;
        if(ao > ao_max) ao_max = ao;

        int len = sprintf(msg, "AO=%4lu  DO=%lu  min=%4lu max=%4lu\r\n",
                          ao, dout, ao_min, ao_max);
        USART2_write((uint8_t*)msg, len);
        delay_ms(50);
    }
}