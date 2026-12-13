
#include "ecSTM32F4v2.h"
#include <stdio.h>

void Cds_ADC_init(void)
{
    // 1. GPIOA, ADC1 Clock Enable
    RCC->AHB1ENR |= (1U << 0);
    RCC->APB2ENR |= (1U << 8);

    // 2. PA0 Analog Mode
    GPIOA->MODER &= ~(3U << 0);
    GPIOA->MODER |=  (3U << 0);
    GPIOA->PUPDR &= ~(3U << 0);

    // 3. ADC Clock = PCLK2 / 4
    ADC->CCR &= ~(3U << 16);
    ADC->CCR |=  (1U << 16);

    // 4. ADC Channel 0 (PA0)
    ADC1->SMPR2 &= ~(7U << 0);
    ADC1->SMPR2 |=  (7U << 0);  // 480 cycles

    ADC1->SQR1 = 0;
    ADC1->SQR3 = 0;             // Channel 0

    // 5. Continuous Conversion
    ADC1->CR2 |= (1U << 1);     // CONT
    ADC1->CR2 |= (1U << 0);     // ADON

    // Start ADC
    ADC1->CR2 |= (1U << 30);    // SWSTART
}

int main(void)
{
    RCC_PLL_init();
    SysTick_init();

    // USART2: PA2(TX), PA3(RX), 9600 baud
    USART_init(USART2, PA_2, PA_3, 9600);

    Cds_ADC_init();

    while(1)
    {
        // Wait for conversion complete
        while(!(ADC1->SR & (1U << 1)));

        // Read ADC value
        uint16_t adc_value = ADC1->DR;

        // Convert ADC to voltage (mV)
        uint32_t voltage = (adc_value * 3300U) / 4095U;

        // Print ADC and voltage
        printf("ADC: %u | Voltage: %lu.%03lu V\r\n",
               adc_value,
               voltage / 1000,
               voltage % 1000);

        delay_ms(500);
    }
}
