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


//==================================================================
//  EC Library Include
//==================================================================

#include "ecSTM32F4v2.h"
#include "stm32f411xe.h"

//==================================================================
// User GPIO Pin definitions
//==================================================================

// Button 
#define     BUTTON_PIN      PC_13

// 4 channel Cds (light detected sensor)
#define     CdS_UL          PA_0
#define     CdS_UR          PA_1
#define     CdS_LL          PA_4
#define     CdS_LR          PB_0

// Surface temperaturre sensor (LM35DT)
#define     SURFACE_TEMP    PC_4

// Servo Motors 
#define     SERVO_PAN       PB_5     // 좌우 서보모터 
#define     SERVO_TILT      PB_4     // 상하 서보모터 
#define     SERVO_SHADE     PC_8     // 가림막 

// RGB Light 
#define     LED_RED         PA_6
#define     LED_GREEN       PA_7
#define     LED_BLUE        PB_10

// Bluetooth (Slave)
#define     BT_TX           PA_9
#define     BT_RX           PA_10 

// On-board LED
#define     LED_PIN         PA_5

// FND
PinName_t pinFND[8] = {PB_12, PB_13, PB_14, PB_15, PC_6, PC_9, PC_10, PC_11};


//==================================================================
// Variables, functions
//==================================================================

// ======================= FSM =======================
typedef enum {
     INIT,         // 초기 위치 및 시스템 설정  
     SCAN,         // 빛 방향 감지 
     TRACK,        // 조도 센서를 이용한 자동 추적 
     MANUAL,       // 조이스틱을 이용한 수동 조종 (키보드 대체)
     HOLD,         // 장애물, 비상 정지, 통신 끊김 대응 
     STOW_POS,     // 빗물 세척 자세 및 야간 복귀 자세 
     SHADE         // 고온 감지 및 가림막 제어  
} State_t;

State_t state = INIT;          // current state
State_t prev_state = INIT;     // state of the previous tick -> used to detect entry

// ======================== GLobal Variables ======================== 

// Servo Motors 
int32_t pan_pulse = 1500; 
int32_t tilt_pulse = 1500; 
int32_t shade_pulse = 1500; 

// Cds (JADC)
volatile uint32_t cds_ul = 0; 
volatile uint32_t cds_ur = 0;
volatile uint32_t cds_ll = 0;
volatile uint32_t cds_lr = 0;

PinName_t seqCHn[4] = {CdS_UL, CdS_UR, CdS_LL, CdS_LR}; 

// BLuetooth (UART)
uint8_t key_cmd = 0; 

// Surface Temeperature (ADC) 


 // TIM1 & counters
volatile uint8_t tick_flag = 0;         // TIM1 ISR: set to 1 every 250 ms
volatile uint32_t tick_count = 0;       // TIM1 ISR: +1 every 250 ms (reset on state entry -> time in state)

// Button 



// FSM input flags 
uint8_t flagRain = 0;  
uint8_t flagTemp = 0; 

// ============= Functions declaration =============

// FSM functions
void nextState(
    uint8_t flagInit, 
    uint8_t flagLight, 
    uint8_t flagNight, 
    uint8_t flagTemp, 
    uint8_t flagRain, 
    uint8_t flagObstacle, 
    uint8_t flagStop, 
    uint8_t flagLink, 
    uint8_t flagManual, 
    uint8_t flagRestart
);  // 입력 조건을 확인하고 다음 FSM 상태 결정
void output(void);  // 현재 FSM 상태에 맞는 동작 실행

// Solar tracking functions 
void scanLight(void);  // 패널을 움직이며 빛의 방향 탐색
void trackLight(void);  // 조도 센서 4개를 비교하여 빛을 자동 추적
void manualControl(void);  // MCU 2의 조이스틱 명령에 따라 패널 이동

// Servo control functions 
void initServoPosition(void);  // 초기 자세 
void stowPosition(void);  // 빗물 세척 자세 또는 야간 복귀 자세로 이동
void shadeControl(void);  // 가림막을 펼치거나 접음 

// Status display function 
void displayState(void);  // 현재 상태에 따라 FND 및 RGB LED 제어

// Bluetooth communication functions 
void receiveCommand(void); // MCU 2에서 받은 UART 패킷 해석
void sendStatus(void);    // MCU 2에 현재 상태, 온도, 각도, 전압 전송

//==================================================================
//  Setup
//==================================================================

void setup(void){
    RCC_PLL_init();                 // system clock 84 MHz (PLL)
    SysTick_init();                 // 1 ms msTicks (used for debounce, delay_ms)

    // Cds (JADC) Initialization 
    JADC_init(CdS_UL);
    JADC_init(CdS_UR);
    JADC_init(CdS_LL);
    JADC_init(CdS_LR);

    JADC_sequence(seqCHn, 4); 
    JADC_trigger_init(TIM4, 10, ADC_RISE); 


    // TIM1: main loop tick (250ms)
    TIM_UI_init_ms(TIM1, 250) ;   

    // Button Initialization 

    // Temperature & Humidity Sensor (DHT) Initialization 

    // Servo Motors (PWM) Initialization 

    // RGB LED Initialization 
    GPIO_init(LED_RED, OUTPUT); 
    GPIO_init(LED_GREEN, OUTPUT); 
    GPIO_init(LED_BLUE, OUTPUT); 

    GPIO_write(LED_RED, LOW);
    GPIO_write(LED_GREEN, LOW);
    GPIO_write(LED_BLUE, LOW);

    // FND Initialization 
    FND_init(pinFND);

    // Bluetooth (USART1) Initialization 



    // other initializations
    
    USART_write(USART6, (uint8_t*)"\r\n--------------------\r\nMCU initialized\r\n", 41);
    lcd_line(0, "MCU initialized");
    delay_ms(1000);

}

//==================================================================
//  Main
//==================================================================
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


//==================================================================
//  Functions
//==================================================================

// nextState(): state transition only (no output here)
void nextState(uint8_t flagInit, uint8_t flagLight, uint8_t flagNight, uint8_t flagTemp, uint8_t flagRain, 
               uint8_t flagObstacle, uint8_t flagStop, uint8_t flagLink, uint8_t flagManual, uint8_t flagRestart){

    // Priority 1: Safety stop 
    if(flagStop || flagObstacle || !flagLink){
        state = HOLD; 
        return;
    }

    // HOLD: Wait for restart command
    if(state == HOLD && !flagRestart) return;

    // Priority 2: Overheat protection 
    if(flagTemp){
        state = SHADE; 
        return; 
    }

    // Priority 3: Rain cleaning 
    if(flagRain){
        state = STOW_POS; 
        return; 
    }

    // State transition
    switch(state){
        
        case INIT:
            if(flagInit) state = SCAN; 
            break; 
        
        case SCAN: 
            if     (flagManual) state = MANUAL; 
            else if(flagNight)  state = STOW_POS; 
            else if(flagLight)  state = TRACK; 
            break; 
        
        case TRACK:
            if     (flagManual) state = MANUAL; 
            else if(flagNight)  state = STOW_POS; 
            else if(!flagLight) state = SCAN; 
            break; 
        
        case MANUAL:
            if(!flagManual) state = SCAN; 
            break; 
        
        case HOLD: 
            if(flagRestart) state = INIT; 
            break;
    
        case STOW_POS:
            if     (flagManual)              state = MANUAL; 
            else if(!flagNight && !flagRain) state = SCAN; 
            break;

        case SHADE: 
            if(!flagTemp) state = SCAN;
            break;
    }
}

// output(): Control outputs accordingt to current state
void output(void){

    switch(state){

        case INIT:
            initServoPosition(); 
        break;

        case SCAN:
            scanLight(); 
        break;

        case TRACK:
            trackLight(); 
        break;

        case MANUAL:
            manualControl(); 
        break;

        case HOLD: 
            // stop movement and hold current angle
        break;
        
        case STOW_POS: 
            stowPosition();
        break;

        case SHADE: 
           // Pan and Tilt 유지, 아래에서 가림막 제어 
        break;
    }

    // Shade control 
    if(state != HOLD) shadeControl();  // 비상 정지 및 장애물 감지 상태가 아니라면 
    // 과열 여부에 따라 가림막을 펼치거나 접음 

    // Status display (FND & RGB LED)
    displayState(); 

    // Send status data to MCU 2
    sendStatus(); 

}

// initServoPosition(): Set the initial servo positons 
void initServoPosition(){
    pan_pulse = 1500; 
    tilt_pulse = 1500; 
    shade_pulse = 1500; 

    PWM_pulsewidth_us(SERVO_PAN, pan_pulse); 
    PWM_pulsewidth_us(SERVO_TILT, tilt_pulse);
    PWM_pulsewidth_us(SERVO_SHADE, shade_pulse); 
}

//trackLight(): Dual-axis automatice solar tracking 
void trackLight(void){

    // Copy ADC values 
    __disable_irq(); 
    int32_t ul = cds_ul;
    int32_t ur = cds_ur;
    int32_t ll = cds_ll;
    int32_t lr = cds_lr;
    __enable_irq();
    
    // Calculate average light intensity 
    int32_t left   = (ul + ll) / 2;
    int32_t right  = (ur + lr) / 2;
    int32_t top    = (ul + ur) / 2;
    int32_t bottom = (ll + lr) / 2; 

    // Calculate light intensity difference 
    int32_t error_x = left - right; 
    int32_t error_y = top - bottom; 

    // Pan control 
    if     (error_x >  150) pan_pulse += 20; 
    else if(error_x < -150) pan_pulse -= 20; 

    // Tilt control 
    if     (error_y >  150) tilt_pulse += 20; 
    else if(error_y < -150) tilt_pulse -= 20; 

    // Limit pulse width 
    if     (pan_pulse > 2500) pan_pulse = 2500; 
    else if(pan_pulse <  500) pan_pulse = 500; 

    if     (tilt_pulse > 2500) tilt_pulse = 2500; 
    else if(tilt_pulse <  500) tilt_pulse = 500; 
    
    // Update servo positions 
    PWM_pulsewidth_us(SERVO_PAN, pan_pulse);
    PWM_pulsewidth_us(SERVO_TILT, tilt_pulse); 

}

// scanLight(): Search for a light source 
void scanLight(void){

    static int32_t scan_dir = 1; 

    // Pan movement 
    pan_pulse += scan_dir * 40; 

    // Change scanning direction
    if(pan_pulse >= 2500){
        pan_pulse = 2500; 
        scan_dir = -1; 
    }
    else if(pan_pulse <= 500){
        pan_pulse = 500; 
        scan_dir = 1; 
    }

    // Update servo position
    PWM_pulsewidth_us(SERVO_PAN, pan_pulse); 

}

// manualControl(): Manual panel control using joystick inputs
void manualControl(void){
    
    // Keyboard control
    switch(key_cmd){

        case 'A':
            pan_pulse+= 40; 
        break; 

        case 'D':
            pan_pulse -= 40; 
        break; 

        case 'W':
            tilt_pulse += 40;
        break;

        case 'S':
            tilt_pulse -= 40; 
        break; 

        default:  // 방향 명령이 없으면 현재 위치 유지 
        break; 
    }

    // Limit pulse width 
    if     (pan_pulse > 2500) pan_pulse = 2500; 
    else if(pan_pulse < 500 ) pan_pulse = 500;

    if     (tilt_pulse > 2500) tilt_pulse = 2500; 
    else if(tilt_pulse < 500 ) tilt_pulse = 500; 

    // Update servo positions 
    PWM_pulsewidth_us(SERVO_PAN, pan_pulse); 
    PWM_pulsewidth_us(SERVO_TILT, tilt_pulse); 

    // Clear keyboard command 
    key_cmd = 0; 
}

// stowPosition(): Set the panel position for rain cleaning or nighttime 
void stowPosition(void){

    // Rain cleaning positon 
    if(flagRain == 1){
        pan_pulse = 1500; 
        tilt_pulse = 2300; 
    }
    
    // Nighttime position
    else {
        pan_pulse = 1500; 
        tilt_pulse = 1500; 
    }

    // Update servo positions
    PWM_pulsewidth_us(SERVO_PAN, pan_pulse); 
    PWM_pulsewidth_us(SERVO_TILT, tilt_pulse); 
}

// shadeControl(): Shade control for overheat protection 
void shadeControl(void){

    if(flagTemp == 1) shade_pulse = 2500; 
    else              shade_pulse = 1500;

    // Update servo positon 
    PWM_pulsewidth_us(SERVO_SHADE, shade_pulse); 

}

// displayState(): Display the current FSM state using FND and RGB LED
void displayState(void){

    // FND display
    FND_display(state);  // 현재 FSM 상태에 해당하는 숫자(0~6) 표시 
    
    // RGB LED control 
    switch(state){

        // White LED
        case INIT:
            GPIO_write(LED_RED, HIGH); 
            GPIO_write(LED_GREEN, HIGH);
            GPIO_write(LED_BLUE, HIGH);
        break; 

        // Blue LED
        case SCAN: 
            GPIO_write(LED_RED, LOW);
            GPIO_write(LED_GREEN, LOW);
            GPIO_write(LED_BLUE, HIGH);
        break; 

        // Yellow LED
        case MANUAL: 
            GPIO_write(LED_RED, HIGH); 
            GPIO_write(LED_GREEN, HIGH);
            GPIO_write(LED_BLUE, HIGH);
        break; 

        // RED LED
        case HOLD:
            GPIO_write(LED_RED, HIGH); 
            GPIO_write(LED_GREEN, LOW);
            GPIO_write(LED_BLUE, LOW);
        break; 

        // Cyan LED
        case STOW_POS: 
            GPIO_write(LED_RED, LOW); 
            GPIO_write(LED_GREEN, HIGH);
            GPIO_write(LED_BLUE, HIGH);
        break; 

        // Purple
        case SHADE: 
            GPIO_write(LED_RED, HIGH); 
            GPIO_write(LED_GREEN, LOW);
            GPIO_write(LED_BLUE, HIGH);
        break; 
    }

}


//==================================================================
//  ISR (Interrupt Service Routines)
//==================================================================
// ISRs only set flags / store data; all decisions are made in main loop


//==================================================================
//  Timer Interrupt Service Routine 
//==================================================================

// TIM1 update: 250 ms system tick
void TIM1_UP_TIM10_IRQHandler(void){
    if(is_UIF(TIM1)){           // Check UIF(update interrupt flag)
        tick_flag = 1;
        tick_count++;

        clear_UIF(TIM1);        // Clear TIM_UI flag
    }
}


//==================================================================
//  ADC Interrupt Service Routine
//==================================================================

void ADC_IRQHandler(void){

    if(is_ADC_JEOC()){

        cds_ul = JADC_read(1);
        cds_ur = JADC_read(2);
        cds_ll = JADC_read(3);
        cds_lr = JADC_read(4);

        clear_ADC_JEOC();
    }

}

//==================================================================
//  UART Interrupt Service Routine  
//==================================================================


//==================================================================
//  EXTI Interrupt Service Routines
//==================================================================









//==================================================================
//  Mode update, Output 
//==================================================================

//==================================================================
//  Input Capture Interrupt Service Routine : the ECHO pulse
//==================================================================



