#include "ecSTM32F4v2.h"
#include <stdio.h>

#define RAIN_AO   PA_4    // ADC (injected)
#define IR_DO     PA_8    // IR obstacle: 감지 = LOW (가정)
#define DHT_PIN   PA_1

volatile uint32_t ovf = 0, t_rise = 0;
volatile uint32_t echo_us = 0;

int main(void){
    RCC_PLL_init();
    SysTick_init();
    USART_init(USART2, PA_2, PA_3, BAUD_9600);

    I2C1_init();  LCD_init();              // PB8 SCL, PB9 SDA, 0x27
    JADC_init(RAIN_AO);
    
    PWM_init_us(PB_6, 50000);          // 50 ms 주기
    PWM_pulsewidth_us(PB_6, 10);       // 10 us TRIG 펄스

    ICAP_init(PA_8, IC_RISE);          // TIM1_CH1 -> IC1 : rise
    ICAP_ICn_init(PA_8, IC_FALL, IC_2);// TI1 -> IC2 : fall
    ICAP_tick(PA_8, 10);               // 1 tick = 10 us (마지막에)
    NVIC_EnableIRQ(TIM1_CC_IRQn);      // 드라이버가 안 켜줌!

    DHT11_init(DHT_PIN);

    char msg[64], l0[17], l1[17];
    int dht_err = 0;
    uint32_t t_dht = 0;

    LCD_setCursor(0, 0);  LCD_print("MCU2 sensor test");
    delay_ms(1000);

    while(1){
        uint32_t ao  = JADC_read_poll();
        uint32_t ir  = GPIO_read(IR_DO);

        if(msTicks - t_dht >= 2500){        // DHT11은 2 s 이상 간격
            dht_err = DHT11_read();
            t_dht = msTicks;
        }
        int T = DHT11_temperature();
        int H = DHT11_humidity();

        int len = sprintf(msg, "AO=%4lu dist=%lucm  T=%dC H=%d%% dht=%d\r\n",
                          ao, (echo_us / 58), T, H, dht_err);
        USART2_write((uint8_t*)msg, len);

        snprintf(l0, sizeof(l0), "AO%4lu IR:%-3s", ao, ir ? "-" : "OBJ");
        snprintf(l1, sizeof(l1), "T%2dC H%2d%% e%-2d", T, H, dht_err);
        LCD_setCursor(0, 0);  LCD_print(l0);
        LCD_setCursor(0, 1);  LCD_print(l1);

        delay_ms(1000);
    }
}

void TIM1_UP_TIM10_IRQHandler(void){
    if(is_UIF(TIM1)){ ovf++; clear_UIF(TIM1); }
}
void TIM1_CC_IRQHandler(void){
    if(is_CCIF(TIM1, IC_1)){
        t_rise = ICAP_read(PA_8, IC_1);  ovf = 0;
        clear_CCIF(TIM1, IC_1);
    }
    else if(is_CCIF(TIM1, IC_2)){
        uint32_t t_fall = ICAP_read(PA_8, IC_2);
        echo_us = ((t_fall - t_rise) + ovf * (TIM1->ARR + 1)) * 10;
        clear_CCIF(TIM1, IC_2);
    }
}