/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Shin Seoyoon, Yu Chaeeun
Created          : Dec-14-2026
Language/ver     : C in VS Code

Description      : Project2 - Solar Tracker

                   MCU1 Tracker FSM: INIT/CALIB, SCAN, TRACK, JOG, HOLD, STOW_POS, SHADE

                   Rule-based FSM ( /  /  / )
                   - Inputs : 
                   - Outputs: 
                   - Timing : 
/----------------------------------------------------------------*/

/*상대 MCU는 "입력 하나"로 보면 돼요. MCU2 입장에서 MCU1이 보낸 상태 패킷은 버튼이나 센서처럼 그냥 flag예요(LINK_OK, RX_STATUS). 
MCU1 입장에서는 MCU2의 명령이 MODE_CMD라는 입력이에요. UART RX ISR은 바이트만 버퍼에 쌓고, 
패킷 해석은 main의 "2) input" 단계에서 해요. ISR에서는 flag만 세운다는 지금 원칙과 같아요.
*/


#include "ecSTM32F4v2.h"
#include "stm32f411xe.h"

// define
#define     BUTTON_PIN      PC_13

// =============================== FSM state ===============================
typedef enum {
     state1,
    state2,
    state3,
    state4           
} State_t ;

State_t state = state1 ;          // current state
State_t prev_state = state1 ;     // state of the previous tick -> used to detect entry

// =============================== global variables ===============================
// TIM1 & counters
volatile uint8_t tick_flag = 0;         // TIM1 ISR: set to 1 every 250 ms
volatile uint32_t tick_count = 0;       // TIM1 ISR: +1 every 250 ms (reset on state entry -> time in state)


// =============================== functions declaration ===============================
void nextState(uint8_t flagButton, uint8_t flagPir, uint8_t flagBt, uint8_t flagAlarm);
void output(void);


// ================================ setup() & main() ===================================

void setup(void){
    RCC_PLL_init();                 // system clock 84 MHz (PLL)
    SysTick_init();                 // 1 ms msTicks (used for debounce, delay_ms)

    TIM_UI_init_ms(TIM1, 250) ;     // main loop tick: update interrupt every 250 ms

    // other initializations
    
    USART_write(USART6, (uint8_t*)"\r\n--------------------\r\nMCU initialized\r\n", 41);
    lcd_line(0, "MCU initialized");
    delay_ms(1000);

}


int main(void){

    // local copies of ISR event flags (전역변수로 만든 flag는 메인에서 메인용으로 복사한 뒤 클리어함)
    uint8_t ev_button = 0;
    uint8_t ev_pir = 0;


    setup();

    // print initial state (HOME)

    // every 250 ms tick: 
    while(1){
        if(tick_flag == 1){
            tick_flag = 0;

        // ------------ 1) event flag snapshot & clear ---------------
            // atomic copy-and-clear so no event set by an ISR is lost in between
            __disable_irq();
            // copy flags
            __enable_irq();

        // ------ 2) input -----------
            


        // ------ 3) next state -----------
            nextState(/*copied flag inputs*/);

        // ------ 4) entry action (runs once when the state changes) -----------
            if(state != prev_state){
                // code
            }

        // ---------- 5) output --------------------
            output();

        }
    }
}


// ================================== FUNCTIONS =====================================

// nextState(): state transition only (no output here)
void nextState(uint8_t flagButton, uint8_t flagPir, uint8_t flagBt, uint8_t flagAlarm){


    switch(state){

        case state1 :
            // code
            // e.g. if(flagButton) state = state2 ;
            break;

        case state2 :
            // code
            break;

        case state3 :
            // code
            break;

        case state4 :
            // code
            break;
    }
}


//   reads state and flags only, never changes them (Moore-style output -> 미정)
void output(void){

    switch(state){
        case state1:
            // code
            break;

        case state2:
            // code
            break;

        case state3 :
            // code
            break;

        case state4 :
            // code
            break;
    }
}



// =========================== ISR (Interrupt Service Routines) ================================
// ISRs only set flags / store data; all decisions are made in main loop

// TIM1 update: 250 ms system tick
void TIM1_UP_TIM10_IRQHandler(void){
    if(is_UIF(TIM1)){           // Check UIF(update interrupt flag)
        tick_flag = 1;
        tick_count++;

        clear_UIF(TIM1);        // Clear TIM_UI flag
    }
}