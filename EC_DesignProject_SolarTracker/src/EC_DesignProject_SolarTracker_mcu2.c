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

// #define     BTN_MODE        PB_4        // EXTI4,     pull-up, pressed=LOW
// #define     BTN_ESTOP       PB_5        // EXTI9_5,   pull-up, pressed=LOW
#define     BTN_B1          PC_13   // EXTI13 (EXTI15_10_IRQHandler)

#define 	END_CHAR	    '\r'        // end of string (Enter key)
#define 	MAX_BUF		    15          // max chars per received string

#define     RAIN_AO         PA_4    // ADC (얼마나 말랐냐 - 반응느림, analog)
// #define     RAIN_DO         PB_0    // EXTI10 (젖었냐! - 반응 빠름, digital) ---> 안씀!! 전압 범위가 다름

// rain AO (젖을수록 값이 작아지는 모듈 기준) -> 마른 상태 / 물 묻힌 상태 찍어보고 수정
#define     RAIN_WET_TH         3500    // AO <  2000 -> wet
#define     RAIN_DRY_TH         3900    // AO >  3000 -> dry   (2000~3000 = hysteresis 구간)
#define     RAIN_DRY_MS         5000    // dry가 5 s 계속되어야 RAIN_STOW 해제

#define     KEY_UP              'w'     // jogY +1
#define     KEY_DOWN            's'     // jogY -1
#define     KEY_RIGHT           'd'     // jogx +1
#define     KEY_LEFT            'a'     // jogx -1
#define     KEY_MODE            'm'     // AUTO <-> MANUAL
#define     KEY_ESTOP           ' '
#define     KEY_RELEASE         'r'     // release estop mode
#define     ESTOP_MIN_TICKS     (int)(1000/TICK_PERIOD)   // stay at least 1s at ESTOP mode

// HC-SR04
#define     OBST_TICK_US        10      // ICAP tick [us]
#define     OBST_ON_CM          15      // 15 [cm] 보다 가까우면 ON
#define     OBST_OFF_CM         25      // 25 [cm] 보다 멀면 OFF
#define     OBST_N              50       // 연속 2번(100 ms) 가까워야 obstacle (노이즈 1번은 무시)
#define     OBST_TRIG           PB_6    // TIM4_CH1 PWM : 10 us pulse every 50 ms
#define     OBST_ECHO           PA_8    // TIM1_CH1 ICAP: rise -> IC1, fall -> IC2

// command "mode" byte (MCU1과 반드시 같은 값으로 맞출 것!) -> mcu1에 보낼 명령
#define     CMD_AUTO            0       // 자동 추적
#define     CMD_JOG             1       // 조이스틱 jog
#define     CMD_STOW            2       // tilt 90 deg, 정지
#define     CMD_HOLD            3       // 그 자리 정지

// bluetooth
#define     RX_BUF_SIZE         64  

// link
#define     LINK_TIMEOUT_MS     500     // MCU1 STAT 100 ms 주기 -> 5개 연속 놓치면 LINK_LOST
#define     LINK_RECOVER_N      3       // 다시 연속 3개 받아야 link OK (flapping 방지)

#define     LINK_LED            PA_5    // LD2 : ON while the link is OK

// =============================== [ADD-4,9] packet ===============================
// [STX | ID | DATA... | CHK],  CHK = ID ^ DATA[0] ^ ... ^ DATA[n-1]   (XOR)
#define     PKT_STX             0x02
#define     ID_CMD              'C'     // MCU2 -> MCU1 : mode, jogX, jogY          (6 bytes)
#define     ID_STAT             'S'     // MCU1 -> MCU2 : state, pan, tilt, temp, V (8 bytes)
#define     CMD_LEN             3
#define     STAT_LEN            5

// STAT info byte (예전 V칸) : MCU1과 같은 의미로 맞출 것
#define     INFO_NIGHT          0x80    // bit 7 : MCU1 night mode
#define     INFO_SEC            0x7F    // bit 0~6 : sunrise countdown [s], 0 = 카운트다운 안 함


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
int8_t jog_x = 0;
int8_t jog_y = 0;

volatile uint8_t flag_mode = 0;
volatile uint8_t flag_stop = 0;
volatile uint8_t flag_release = 0;

// HC-SR04 (ISR -> main)
volatile uint32_t ovf_cnt = 0;          // TIM1 overflow count during the echo pulse
volatile uint32_t cap_rise = 0;         // CCR1 at rising edge
volatile uint32_t echo_us = 0;          // echo pulse width [us]
volatile uint8_t  echo_ready = 0;       // new echo measured
static uint32_t dist_cm = 999;
static uint8_t  obst_cnt = 0;

//level inputs used by NextState();
uint8_t rain_wet = 0;   // 1: wet, 0: dry
uint8_t obst_flag = 0;
uint8_t link_ok = 0;
uint32_t dry_start = 0; // 5초동안 마른 상태인지 확인하기 위한 카운트

// ADC result (updated every 50 ms in main)
uint32_t rain_ao = 4095;

// output 변수 -> TX
static uint8_t cmd_mode = CMD_HOLD ;    // mcu1에 보낼 명령값을 위한 변수,  output()이 정하고, send_cmd()가 50 ms마다 보냄 

static char lcd_prev[2][17];        // last string written to each LCD row (16 chars + '\0')

// Bluetooth (USART2 = PC/ST-Link, USART1 = HC-06)
PinName_t pin_GPIO_TX2 = PA_2;
PinName_t pin_GPIO_RX2 = PA_3;
PinName_t pin_GPIO_TX1 = PA_9;
PinName_t pin_GPIO_RX1 = PA_10;

static volatile uint8_t key_rxData = 0;                    // last received byte
static uint8_t   newline = '\n';

PinName_t seqCHn = RAIN_AO ;

// bluetooth RX ring buffer (USART1 ISR writes head, main reads tail)
volatile uint8_t rx_buf[RX_BUF_SIZE];
volatile uint8_t rx_head = 0;
volatile uint8_t rx_tail = 0;

//latest MCU1 status
static uint8_t  m1_state = 0, m1_pan = 0, m1_tilt = 0, m1_temp = 0;
static uint8_t  m1_info = 0;          // STAT V칸 재활용: [7] night, [6:0] sunrise까지 남은 초
// MCU1은 V 칸에 0을 보냄. 패킷 길이는 그대로 두고(MCU1 영향 최소) 표시만 안 함
static uint32_t last_rx_ms = 0;         // msTicks when the last valid STAT arrived
static uint32_t stat_cnt = 0;           // number of valid STAT packets (0 = MCU1 never seen)
static uint8_t  link_good_n = 0;        // consecutive valid STAT packets
static uint32_t chk_err = 0;            // checksum errors (debug)

// =============================== functions declaration ===============================
void nextState(uint8_t flag_mode, uint8_t flag_stop, uint8_t flag_release);
void output(void);
void state_print_lcd(void);
void print_m1_info(void);
void lcd_line(uint8_t row, const char *str);

void handle_key(void);
void read_rainADC(void);
void update_rain(void);
void update_obstacle(void);
void send_cmd(void);
void parse_rx(void);
void update_link(void);

// ------------------------------------------------------------------------------------
//                              setup() & main() 
// ------------------------------------------------------------------------------------
void setup(void){
    RCC_PLL_init();                 // system clock 84 MHz (PLL)
    SysTick_init();                 // 1 ms msTicks (used for debounce, delay_ms)

    TIM_UI_init_ms(TIM3, 50) ;      // 빗물 센서

    // button 
    GPIO_init(BTN_B1, INPUT);        GPIO_pupd(BTN_B1, NPUPD);        EXTI_init(BTN_B1, FALL, 0);

    // LCD
    I2C1_init();    // PB8 SCL, PB9 SDA, 100 kHz
    LCD_init();

    JADC_init(RAIN_AO);

    //   trig : TIM4 CH1 PWM, period 50 ms (1 us tick, ARR = 49999), pulse 10 us
    PWM_init(OBST_TRIG, 50);
    PWM_pulsewidth_us(OBST_TRIG, 10);

    // link LED
    GPIO_init(LINK_LED, OUTPUT);    GPIO_write(LINK_LED, LOW); 

    // ICAP
    ICAP_init(OBST_ECHO, IC_RISE);
    ICAP_ICn_init(OBST_ECHO, IC_FALL, IC_2);
    ICAP_tick(OBST_ECHO, OBST_TICK_US);         // call last
    NVIC_SetPriority(TIM1_CC_IRQn, 2);  // TIM1은 update와 capture가 IRQ 번호가 다름.
    NVIC_EnableIRQ(TIM1_CC_IRQn);       //  드라이버는 TIM1_UP_TIM10_IRQn만 켜므로 capture IRQ는 직접 켜야 함.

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


    setup();

    state_print_lcd();

    // print initial state (HOME)

    
    while(1){
        // =================== every 50ms tick ========================
        if(_50ms_flag == 1){
            _50ms_flag = 0;
        
            handle_key();
            read_rainADC();
            update_obstacle();
            parse_rx();

            // =================== every 250 ms tick ======================
            if(tick_flag == 1){      
                tick_flag = 0;

            // ------------ 1) event flag snapshot & clear ---------------
                // atomic copy-and-clear so no event set by an ISR is lost in between
                __disable_irq();
                local_mode = flag_mode;     local_stop = flag_stop ;     local_release = flag_release;
                flag_mode = 0;              flag_stop = 0;               flag_release = 0;
                __enable_irq();

            // ------ 2) input -----------
                update_link();
                update_rain();    // rain_wet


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
                print_m1_info();      // night / sunrise 바뀔 때만 Tera Term 출력
            }

            send_cmd();
        }
    }
}


// ================================== FUNCTIONS =====================================

// nextState(): state transition only (no output here)
void nextState(uint8_t flag_mode, uint8_t flag_stop, uint8_t flag_release){

    // 1) E_STOP : button or obstacle, from any state. latched (해제는 case E_STOP에서만)
    if(state != E_STOP && (flag_stop || obst_flag)) {
        state = E_STOP ;
        return;
    }
    // 2) RAIN_STOW : 비가 오면 E_STOP 아닌 모든 상태에서 진입 (LINK_LOST보다 높음)
    if(state != E_STOP && state != RAIN_STOW && rain_wet) {
        state = RAIN_STOW;
        return;
    }
    // 3) LINK_LOST : 평상시 모드(AUTO/MANUAL)에서만 진입
    if((state == AUTO || state == MANUAL) && !link_ok){
        state = LINK_LOST;
        return;
    }

    switch(state){

        case AUTO :
            if(flag_mode) { 
                state = MANUAL;    run_mode = MANUAL;
            }

            break;

        case MANUAL :
            if(flag_mode) {
                state = AUTO;   run_mode = AUTO; 
            }
            break;

        case RAIN_STOW :
            if(rain_wet == 0){      // 말랐으면
                state = link_ok ? run_mode : LINK_LOST;     // 제대로 통신 되고 있냐? 그러면 이전 모드로 복귀, 아니면 link_lost 모드로
            }
            break;

        case E_STOP :
            // 'r' 키 + 장애물 없음 + E_STOP에 1 s 이상 머묾 -> AUTO에서 조건 재평가
            //   (1 s 조건: 실수로 space 다음 바로 r을 눌러 확인 없이 풀리는 것 방지)
            if(flag_release && !obst_flag && tick_count >= ESTOP_MIN_TICKS){ state = AUTO;  run_mode = AUTO; }
            break;

        case LINK_LOST :  //✅
            if(link_ok) state = run_mode ;  // 통신 정상으로 돌아오면 이전 모드로 복귀
            break;
    }
}


//   reads state and flags only, never changes them (Moore-style output -> 미정)
void output(void){      // --> lcd

    char row0[17], row1[17];
    char x_print, y_print;

    // lcd row0(첫째줄) -> state + link status 표시
    snprintf(row0, sizeof(row0), "%-12s%4s", STATE_STR[state], link_ok ? "BT" : "--");      // "-12s": 문자열을 12칸 폭에 출력하고 왼쪽 정렬,
                                                                                             //         오른쪽 남는 칸은 공백으로 채움
    switch(state){
        case AUTO:
            cmd_mode = CMD_AUTO;

            // MCU1 night / sunrise 카운트다운이 있으면 우선 표시
            if(m1_info & INFO_SEC){
                snprintf(row1, sizeof(row1), "SUNRISE in %us", (unsigned)(m1_info & INFO_SEC));
            }
            else if(m1_info & INFO_NIGHT){
                snprintf(row1, sizeof(row1), "NIGHT  (stow)");
            }
            // 1s 마다 페이지 전환 - 각도<=>온도/전압(mcu1 state 번호)
            else if((tick_count / 4) % 2 == 0){   // tick_count -> 1s 마다 ++1;
                snprintf(row1, sizeof(row1), "PAN%3u TILT%3u", m1_pan, m1_tilt);      // "%3u": unsigned int 3폭을 오른쪽 정렬
            }
            else{
                snprintf(row1, sizeof(row1), "TEMP %3uC M1:%u", m1_temp, m1_state % 10);
            }
            break;

        case MANUAL:
            cmd_mode = CMD_JOG;

            if(jog_x > 0)       x_print = 'R';
            else if(jog_x < 0)  x_print = 'L';
            else                x_print = '-';

            if(jog_y > 0)       y_print = 'U';
            else if(jog_y < 0)  y_print = 'D';
            else                y_print = '-';

            snprintf(row1, sizeof(row1), "JOG %c%c P%3u T%3u", x_print, y_print, m1_pan, m1_tilt);
            break;

        case RAIN_STOW :    // 비오면 비 값(?) print
            cmd_mode = CMD_STOW;
            if(rain_ao > RAIN_DRY_TH){
                uint32_t dry_ms    = msTicks - dry_start;
                uint32_t remain_ms = (dry_ms < RAIN_DRY_MS) ? (RAIN_DRY_MS - dry_ms) : 0;
                uint32_t remain_s  = (remain_ms + 999) / 1000;   // 올림(ceil)
                snprintf(row1, sizeof(row1), "DRYING.. back %lus", (unsigned long)remain_s);
            }
            else if((tick_count / 2) % 2 == 0)
                snprintf(row1, sizeof(row1), " !! RAIN STOW !!");
            else
                snprintf(row1, sizeof(row1), "rain AO %4lu", (unsigned long)rain_ao);
            break;

        case E_STOP :
            cmd_mode = CMD_HOLD;
            if(obst_flag) snprintf(row1, sizeof(row1), "OBJECT %3lucm", (unsigned long)dist_cm);
            else          snprintf(row1, sizeof(row1), "prese r: resume");
            break;
        
        case LINK_LOST :
            cmd_mode = CMD_HOLD;       // 들리지 않더라도 계속 보냄 (재연결되는 순간 MCU1이 HOLD를 받음)
            if(stat_cnt == 0) snprintf(row1, sizeof(row1), "wait MCU1...");
            else              snprintf(row1, sizeof(row1), "NO STAT %lus", (unsigned long)((msTicks - last_rx_ms) / 1000));
            break;
    }

    lcd_line(0, row0);
    lcd_line(1, row1);
    GPIO_write(LINK_LED, link_ok);
}


void state_print_lcd(void){
    char msg[32];
    int len = sprintf(msg, "mode: %s\r\n", STATE_STR[state]);
    USART2_write((uint8_t*)"\r\n", 2);
    USART2_write((uint8_t*)msg, len);     // echoing
    lcd_line(0, STATE_STR[state]);
}

// Tera Term log: MCU1 night / sunrise 상태가 바뀔 때만 한 줄 출력
//   (9600 bps에서 한 줄 약 20 ms blocking -> 매 tick 찍지 않음)
void print_m1_info(void){
    static uint8_t prev_night = 0, prev_sun = 0;
    uint8_t night = (m1_info & INFO_NIGHT) != 0;
    uint8_t sun_s =  m1_info & INFO_SEC;
    char msg[32];
    int  len;

    if(night != prev_night){
        len = sprintf(msg, night ? "MCU1: NIGHT\r\n" : "MCU1: DAY (sunrise)\r\n");
        USART2_write((uint8_t*)msg, len);
    }
    if(sun_s && sun_s != prev_sun){
        len = sprintf(msg, "sunrise in %u s\r\n", (unsigned)sun_s);
        USART2_write((uint8_t*)msg, len);
    }
    prev_night = night;
    prev_sun   = sun_s;
}

// write one LCD row, padded to 16 chars (clears leftovers)
// skips the slow I2C write if the row content has not changed
void lcd_line(uint8_t row, const char *str){
    char buf[17];
    snprintf(buf, sizeof(buf), "%-16s", str);       // left-align, pad with spaces  *snprintf: lcd 화면에 무슨 말 쓸 지 버퍼에 저장하는 함수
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

// read rain sensor value -> polling!
//adc값을 읽어올 타이밍을 메인루프가 정함 -> 짧으니까 걍 poll로
void read_rainADC(void){
    clear_ADC_JEOC();
    rain_ao = JADC_read_poll();
}

void update_rain(void){
    uint8_t wet_now = 0, dry_now = 0;
    
    wet_now = (rain_ao < RAIN_WET_TH);  // 이 값보다 낮으면 wet한 상태로 보겠다
    dry_now = rain_ao > RAIN_DRY_TH;    // 이 값보다 높으면 dry한 상태로 보겠다

    if(wet_now) rain_wet = 1;

    if(!dry_now) dry_start = msTicks;       // 확실히 마르지 않음 -> 타이머 재시작
    else if((msTicks - dry_start) > RAIN_DRY_MS) rain_wet = 0;
    
}

void update_obstacle(void)
{
    if(!echo_ready) return;
    echo_ready = 0;

    dist_cm = echo_us / 58;     // 340 [m/s] 왕복: 1 cm = 58 us

    if(dist_cm < OBST_ON_CM){
        if(obst_cnt < OBST_N) obst_cnt++;
    }
    else obst_cnt = 0;

    if(obst_cnt >= OBST_N)           obst_flag = 1;    // N(2)번 연속 가까우면 flag 세움
    else if(dist_cm > OBST_OFF_CM)  obst_flag = 0;  // 멀어지면 해제
}

// ----------------------------- [ADD-4] RX packet parser -----------------------------
// byte-by-byte FSM : WAIT_STX -> WAIT_ID -> DATA -> CHK
void parse_rx(void){
    enum { P_STX, P_ID, P_DATA, P_CHK };
    static uint8_t pstate = P_STX;
    static uint8_t pbuf[STAT_LEN];
    static uint8_t pidx = 0, chk = 0;

    while(rx_tail != rx_head){                          // ring buffer not empty
        uint8_t c = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) % RX_BUF_SIZE;

        switch(pstate){
            case P_STX :
                if(c == PKT_STX) pstate = P_ID;
                break;

            case P_ID :
                if(c == ID_STAT){ chk = c; pidx = 0; pstate = P_DATA; }
                else pstate = (c == PKT_STX) ? P_ID : P_STX;    // 모르는 ID -> 다시 STX 찾기
                break;

            case P_DATA :
                pbuf[pidx++] = c;
                chk ^= c;
                if(pidx >= STAT_LEN) pstate = P_CHK;
                break;

            case P_CHK :
                if(c == chk){                               // valid packet
                    m1_state = pbuf[0];   m1_pan  = pbuf[1];   m1_tilt = pbuf[2];
                    m1_temp  = pbuf[3];   m1_info = pbuf[4];
                    last_rx_ms = msTicks;
                    stat_cnt++;
                    if(link_good_n < 255) link_good_n++;
                }
                else chk_err++;                             // 깨진 패킷은 버림
                pstate = P_STX;
                break;
        }
    }
}


// ----------------------------- [ADD-9] TX command packet -----------------------------
// [STX | 'C' | mode | jogX | jogY | CHK]  = 6 bytes, 9600 bps -> about 6.3 ms (blocking)
void send_cmd(void){
    uint8_t pkt[3 + CMD_LEN];
    int8_t jx = (cmd_mode == CMD_JOG) ? jog_x : 0;     // JOG일 때만 조이스틱 값 전달
    int8_t jy = (cmd_mode == CMD_JOG) ? jog_y : 0;

    pkt[0] = PKT_STX;
    pkt[1] = ID_CMD;
    pkt[2] = cmd_mode;
    pkt[3] = (uint8_t)jx;          // int8 -1 -> 0xFF (MCU1에서 int8_t로 다시 해석)
    pkt[4] = (uint8_t)jy;
    pkt[5] = pkt[1] ^ pkt[2] ^ pkt[3] ^ pkt[4];

    USART1_write(pkt, sizeof(pkt));
}


// ----------------------------- [ADD-5] link timeout -----------------------------
void update_link(void){
    if(stat_cnt == 0 || (msTicks - last_rx_ms) > LINK_TIMEOUT_MS){
        link_ok = 0;
        link_good_n = 0;                    // 다시 연속 N개를 세야 복귀
    }
    else if(link_good_n >= LINK_RECOVER_N){
        link_ok = 1;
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

// [ADD-3] TIM1 update : counter overflow (10 us tick x 65536 = 655 ms)
void TIM1_UP_TIM10_IRQHandler(void){
    if(is_UIF(TIM1)){
        ovf_cnt++;
        clear_UIF(TIM1);
    }
}


// [ADD-11] B1 (PC13) : physical E_STOP. 눌림 event만 (해제는 키보드 'r')
//          PB4/PB5 버튼 핸들러(EXTI4, EXTI9_5)는 버튼이 없어서 삭제.
//          예전 E_STOP 버튼의 [FIX-4] 극성 교훈은 여기도 같음: pull-up -> 눌림 = LOW
void EXTI15_10_IRQHandler(void){
    static uint32_t prev_press = 0;

    if(is_pending_EXTI(BTN_B1)){
        if(GPIO_read(BTN_B1) == LOW && (msTicks - prev_press) >= 200){   // debounce 200 ms
            flag_stop = 1;
            prev_press = msTicks;
        }
        clear_pending_EXTI(BTN_B1);
    }
}

// TIM1 capture : echo rise / fall
void TIM1_CC_IRQHandler(void){
    if(is_CCIF(TIM1, IC_1)){                        // rising edge -> start
        cap_rise = ICAP_read(OBST_ECHO, IC_1);
        ovf_cnt = 0;                                // count overflows only inside the pulse
        clear_CCIF(TIM1, IC_1);
    }
    if(is_CCIF(TIM1, IC_2)){                        // falling edge -> width
        uint32_t cap_fall = ICAP_read(OBST_ECHO, IC_2);
        echo_us = ((cap_fall - cap_rise) + ovf_cnt * (TIM1->ARR + 1)) * OBST_TICK_US;
        echo_ready = 1;
        clear_CCIF(TIM1, IC_2);
    }
}


// USART2 RX (HC-06): echo char, detect command keys, assemble string until END_CHAR
void USART2_IRQHandler(){          	// USART2 Interrupt - when receiving string from the other
	if(is_USART2_RXNE()){
		key_rxData = USART2_read();		// RX from HC-06
        key_flag = 1;
    }
}

void USART1_IRQHandler(){
    if(is_USART1_RXNE()){
        uint8_t c = 0, next = 0;
        
        c = USART1_read();
        next = (rx_head + 1) % RX_BUF_SIZE;
        if(next != rx_tail){            // buffer full -> drop byte (checksum이 깨진 패킷을 걸러냄)
            rx_buf[rx_head] = c;
            rx_head = next;
        }
    }
}