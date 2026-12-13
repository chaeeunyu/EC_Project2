/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Shin Seoyoon, Yu Chaeeun
Created          : Dec-14-2026
Language/ver     : C in VS Code

Description      : Project2 - Solar Tracker

                   MCU2 System FSM: AUTO, MANUAL, RAIN_STOW, E_STOP, LINK_LOST

                   Rule-based FSM ( AUTO / MANUAL / RAIN_STOW / E_STOP / LINK_LOST)
                   - Inputs : button_mode, button_Estop
                   - Outputs: 
                   - Timing : 
/----------------------------------------------------------------*/

/*상대 MCU는 "입력 하나"로 보면 돼요. MCU2 입장에서 MCU1이 보낸 상태 패킷은 버튼이나 센서처럼 그냥 flag예요(LINK_OK, RX_STATUS). 
MCU1 입장에서는 MCU2의 명령이 MODE_CMD라는 입력이에요. UART RX ISR은 바이트만 버퍼에 쌓고, 
패킷 해석은 main의 "2) input" 단계에서 해요. ISR에서는 flag만 세운다는 지금 원칙과 같아요.
*/


#include "ecSTM32F4v2.h"
#include "stm32f411xe.h"
#include <string.h>
#include <stdio.h>

// define
#define     TICK_PERIOD     250     //[ms]

#define     BTN_MODE        PB_4        // EXTI4,     pull-up, pressed=LOW
#define     BTN_ESTOP       PB_5        // EXTI9_5,   pull-up, pressed=LOW

#define 	END_CHAR	    '\r'        // end of string (Enter key)
#define 	MAX_BUF		    15          // max chars per received string

#define     RAIN_AO         PA_4    // ADC (얼마나 말랐냐 - 반응느림, analog)
#define     RAIN_DO         PB_0    // EXTI10 (젖었냐! - 반응 빠름, digital)

#define     KEY_UP              'w'     // jogY +1
#define     KEY_DOWN            's'     // jogY -1
#define     KEY_RIGHT           'd'     // jogx +1
#define     KEY_LEFT            'a'     // jogx -1
#define     KEY_MODE            'm'     // AUTO <-> MANUAL
#define     KEY_ESTOP           ' '
#define     KEY_RELEASE         'r'     // release estop mode
#define     ESTOP_MIN_TICKS     int(1000/TICK_PERIOD)   // stay at least 1s at ESTOP mode

// =============================== FSM state ===============================
typedef enum {
     AUTO,
    MANUAL,
    RAIN_STOW,
    E_STOP,
    LINK_LOST           
} State_t ;

State_t state = AUTO ;          // current state
State_t prev_state = AUTO ;     // state of the previous tick -> used to detect entry
State_t run_mode = AUTO ;       // (auto <-> manual) swith 용

static const char* STATE_STR[] = { "<AUTO>", "<MANUAL>", "<RAIN_STOW>", "<E_STOP>", "<LINK_LOST>" };

// =============================== global variables ===============================
// TIM1 & counters
volatile uint8_t tick_flag = 0;         // TIM1 ISR: set to 1 every 250 ms
volatile uint32_t tick_count = 0;       // TIM1 ISR: +1 every 250 ms (reset on state entry -> time in state)
volatile uint8_t _50ms_flag = 0;

volatile uint8_t flag_flag = 0;
volatile uint8_t key_flag = 0;      // sets 1 when detecting keyboard press
uint8_t jog_x = 0;
uint8_t jog_y = 0;

volatile uint8_t flag_mode = 0;
volatile uint8_t flag_stop = 0;
volatile uint8_t flag_release = 0;
volatile uint8_t flag_rain = 0;

static char lcd_prev[2][17];        // last string written to each LCD row (16 chars + '\0')

// Bluetooth (USART2 = PC/ST-Link, USART1 = HC-06)
PinName_t pin_GPIO_TX2 = PA_2;
PinName_t pin_GPIO_RX2 = PA_3;
PinName_t pin_GPIO_TX1 = PA_9;
PinName_t pin_GPIO_RX1 = PA_10;

static volatile uint8_t key_rxData = 0;                    // last received byte
static uint8_t   newline = '\n';
// static volatile uint8_t PC_buffer[MAX_BUF]={0, };       // Temporary buffer for chars being received
// static volatile uint8_t PC_string[MAX_BUF + 1]={0, };   // Completed string (+1 for NULL terminator '\0')
// static volatile int idx = 0;        // Current write index of PC_buffer
// static volatile int bReceive = 0;   // Flag: PC string complete -> print in main
// static volatile int err_pc = 0;     // Flag: string exceeded MAX_BUF -> print error in main
// static volatile int ovf_pc = 0;     // Overflow state of current string (kept until END_CHAR)
// static uint8_t crlf[2] = {'\r', '\n'};
// volatile uint8_t bt_flag = 0;       


PinName_t seqCHn[2] = {RAIN_AO, RAIN_DO} ;


// =============================== functions declaration ===============================
void nextState(uint8_t flag_mode, uint8_t flag_stop, uint8_t flag_release);
void output(void);
void state_print_lcd(void);
void lcd_line(uint8_t row, const char *str);
void handle_key(void);


// ------------------------------------------------------------------------------------
//                              setup() & main() 
// ------------------------------------------------------------------------------------
void setup(void){
    RCC_PLL_init();                 // system clock 84 MHz (PLL)
    SysTick_init();                 // 1 ms msTicks (used for debounce, delay_ms)

    TIM_UI_init_ms(TIM3, 50) ;      // 빗물 센서

    // button 
    GPIO_init(BTN_MODE, INPUT);        GPIO_pupd(BTN_MODE, PULL_UP);        EXTI_init(BTN_MODE, FALL, 0);
    GPIO_init(BTN_ESTOP, INPUT);       GPIO_pupd(BTN_ESTOP, PULL_UP);       EXTI_init(BTN_ESTOP, BOTH, 0);

    // LCD
    I2C1_init();    // PB8 SCL, PB9 SDA, 100 kHz
    LCD_init();

    JADC_init(RAIN_AO);
    // JADC_init(RAIN_DO);
    // JADC_sequence(seqCHn, 2);
    // JADC_trigger_init(TIM3, 125, ADC_RISE);

    USART_init(USART2, pin_GPIO_TX2, pin_GPIO_RX2, BAUD_9600);      // USART2 = PC log (TX) + keyboard (RX interrupt)
    USART_init(USART1, pin_GPIO_TX1, pin_GPIO_RX1, BAUD_9600);      // USART1 = HC-06 master (RX interrupt)


    USART_write(USART2, (uint8_t*)"\r\n--------------------\r\nMCU initialized\r\n", 41);
    USART_write(USART2, (uint8_t*)"keys: w/a/s/d jog, m mode, space E_STOP, r resume\r\n", 51);
    lcd_line(0, "MCU initialized");
    delay_ms(1000);

}


int main(void){

    // local copies of ISR event flags (전역변수로 만든 flag는 메인에서 메인용으로 복사한 뒤 클리어함)
    uint8_t local_mode = 0;
    uint8_t local_stop = 0;
    uint8_t local_release = 0;
    uint8_t local_rain = 0;


    setup();

    state_print_lcd();

    // print initial state (HOME)

    
    while(1){
        // =================== every 50ms tick ========================
        if(_50ms_flag == 1){
            _50ms_flag = 0;
        
            handle_key();

            // =================== every 250 ms tick ======================
            if(tick_flag == 1){      
                tick_flag = 0;

            // ------------ 1) event flag snapshot & clear ---------------
                // atomic copy-and-clear so no event set by an ISR is lost in between
                __disable_irq();
                local_mode = flag_mode;     local_stop = flag_stop ;     local_release = flag_release;      local_rain = flag_rain;
                flag_mode = 0;              flag_stop = 0;               flag_release = 0;                  flag_rain = 0;
                __enable_irq();

            // ------ 2) input -----------
                


            // ------ 3) next state -----------
                nextState(local_mode, local_stop, local_release);

            // ------ 4) entry action (runs once when the state changes) -----------
                if(state != prev_state){
                    // code
                    state_print_lcd();

                    prev_state = state;
                    tick_count = 0;                 // restart time-in-state (blink phase, print timing)
                }

            // ---------- 5) output --------------------
                output();

            }
        }
    }
}


// ================================== FUNCTIONS =====================================

// nextState(): state transition only (no output here)
void nextState(uint8_t flag_mode, uint8_t flag_stop, uint8_t flag_release){

    if(state != E_STOP && flag_stop) state = E_STOP ;

    switch(state){

        case AUTO :
            if(flag_mode) state = MANUAL ;

            break;

        case MANUAL :
            if(flag_mode) state = AUTO ;
            break;

        case RAIN_STOW :
            // code
            break;

        case E_STOP :
            if(flag_release) state = AUTO;
            break;

        case LINK_LOST :
            // CODE
            break;
    }
}


//   reads state and flags only, never changes them (Moore-style output -> 미정)
void output(void){

    switch(state){
        case AUTO:
            // code
            break;

        case MANUAL:
            // code
            break;

        case RAIN_STOW :
            // code
            break;

        case E_STOP :
            // code
            break;
        
        case LINK_LOST :
            // code
            break;
    }
}


void state_print_lcd(void){
    char msg[32];
    int len = sprintf(msg, "mode: %s\r\n", STATE_STR[state]);
    USART2_write((uint8_t*)"\r\n", 2);
    USART2_write((uint8_t*)msg, len);     // echoing
    lcd_line(0, STATE_STR[state]);
}

// write one LCD row, padded to 16 chars (clears leftovers)
// skips the slow I2C write if the row content has not changed
void lcd_line(uint8_t row, const char *str){
    char buf[17];
    snprintf(buf, sizeof(buf), "%-16s", str);       // left-align, pad with spaces
    if(strcmp(buf, lcd_prev[row]) == 0) return ;    // skip if same
    strcpy(lcd_prev[row], buf) ;
    LCD_setCursor(0, row);
	LCD_print(buf);
}


void handle_key(void){
    uint8_t key_input = 0;

    __disable_irq();
    if(key_flag){
        key_flag = 0;
        key_input = key_rxData;
    }
    __enable_irq();

    jog_x = 0; jog_y = 0;       // default: stop;
    if(key_input >= 'A' && key_input <= 'Z') key_input += 'a' - 'A';

    switch(key_input)           // 방향 정함. 이동량은 mcu1에서 정함
    {
        case KEY_UP     :   jog_y = 1;  break;
        case KEY_DOWN   :   jog_y = -1; break;
        case KEY_RIGHT  :   jog_x = 1;  break;
        case KEY_LEFT   :   jog_x = -1; break;
        case KEY_MODE   :   flag_mode = 1; break;
        case KEY_ESTOP  :   flag_stop = 1; break;
        case KEY_RELEASE:   flag_release = 1; break;
        default         :               break;

    }
}



// =========================== ISR (Interrupt Service Routines) ================================
// ISRs only set flags / store data; all decisions are made in main loop

// TIM3 update: 250 ms system tick
void TIM3_IRQHandler(void){     // rain check -> every 50ms
    static uint8_t howMany50m = 0;

    if(is_UIF(TIM3)){       // Check UIF(update interrupt flag)
        _50ms_flag = 1;      // ----- 50ms has passed -----
        howMany50m++;

        if(howMany50m >= 5){  // 50ms*5 = 250ms
            howMany50m = 0;
            tick_flag = 1;    // ----- 250ms has passed -----
            tick_count++;
        }
        clear_UIF(TIM3);        // Clear TIM_UI flag
    }
}


void EXTI4_IRQHandler(void) { 
	static uint32_t prev_press = 0; 

	if (is_pending_EXTI(BTN_MODE)) {   // EXTI - BUTTON_MODE : move to next mode
		if(GPIO_read(BTN_MODE) == LOW && (msTicks - prev_press) >= 200){
            flag_mode = 1;
            prev_press = msTicks;
        }
        clear_pending_EXTI(BTN_MODE);
	}
}

void EXTI9_5_IRQHandler(void) { 
	static uint32_t prev_press = 0; 

	if (is_pending_EXTI(BTN_ESTOP)) {   // EXTI - BUTTON_E_STOP : emergency stop
	    static uint8_t pressed = 0;
        if(GPIO_read(BTN_ESTOP) == HIGH){
            if(!pressed && (msTicks - prev_press) >= 200){ 
                /* 눌림 처리 */ 
                flag_stop = 1;
                prev_press = msTicks;
                pressed = 1; 
            }
        }
        else{ // HIGH
            if(pressed){ 
                if((msTicks - prev_press) >= 3000){
                    /* 길이 재고 flag_release */ 
                    flag_release = 1;
                }
                pressed = 0; 
            }
        }
        clear_pending_EXTI(BTN_ESTOP);
	}
}


// USART2 RX (HC-06): echo char, detect command keys, assemble string until END_CHAR
void USART2_IRQHandler(){          	// USART2 Interrupt - when receiving string from the other
	if(is_USART2_RXNE()){
		key_rxData = USART2_read();		// RX from HC-06
        key_flag = 1;
    }
}
