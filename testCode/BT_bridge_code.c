#include "ecSTM32F4v2.h"

int main(void){
    RCC_PLL_init();
    SysTick_init();
    USART_init(USART2, PA_2, PA_3,  BAUD_9600);   // PC (ST-Link)
    USART_init(USART1, PA_9, PA_10, BAUD_9600);   // HC-06
    while(1){ }
}

void USART2_IRQHandler(void){          // PC -> HC-06
    if(is_USART2_RXNE()){
        uint8_t c = USART2_read();
        USART1_write(&c, 1);
    }
}

void USART1_IRQHandler(void){          // HC-06 -> PC
    if(is_USART1_RXNE()){
        uint8_t c = USART1_read();
        USART2_write(&c, 1);
    }
}