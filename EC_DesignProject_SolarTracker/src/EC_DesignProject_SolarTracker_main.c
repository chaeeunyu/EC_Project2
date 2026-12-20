/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Shin Seoyoon, Yu Chaeeun
Created          : Dec-14-2026
Language/ver     : C in VS Code

Description      : Project2 - Solar Tracker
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
#include <stdio.h>
#include <string.h>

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

// Temperature & Humidity Sensor (DHT11)
#define DHT_PIN      PC_4
#define TEMP_HIGH    30     // 차광막을 펼치는 온도
#define TEMP_LOW     27     // 차광막을 접는 온도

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

// Cds Calibration 
#define     GAIN_SCALE      1024
#define     CDS_SAT         4050
#define     CDS_DARK_SUM    2000
#define     CDS_SUNRISE_SUM 8000

#define     CDS_DB          30
#define     TRACK_STEP      20 
#define     PAN_LEFT_SIGN   -1
#define     TILT_UP_SIGN    -1

#define     CALIB_N         32  // 보정을 위한 측정 횟수
#define     CALIB_DT        50  // 측정 간격(ms)
#define     CALIB_MIN       200  // 보정 가능한 최소 평균 조도값

// Nighttime position
#define NIGHT_PAN       800
#define NIGHT_TILT      1300

#define NIGHT_TIME       2000
#define SUNRISE_TIME     5000

// Stow movement speed
#define STOW_STEP       20

// Manual jog step (MCU2는 방향 -1/0/+1만 보내고, 이동량 Δ는 MCU1이 정함)
#define JOG_STEP        40

// Bluetooth packet protocol (DesignDoc 7-3, MCU2_SystemFSM.c와 반드시 같은 값)
// MCU2 -> MCU1 (50 ms) : [STX | 'C' | mode | jogX | jogY | CHK]                 6 bytes
// MCU1 -> MCU2 (100 ms): [STX | 'S' | state | pan | tilt | temp | V | CHK]       8 bytes
// CHK = ID ^ DATA bytes (XOR, STX 제외)
#define PKT_STX             0x02
#define ID_CMD              'C'     // MCU2 -> MCU1 : mode, jogX, jogY
#define ID_STAT             'S'     // MCU1 -> MCU2 : state, pan, tilt, temp, V
#define CMD_LEN             3
#define STAT_LEN            5

#define CMD_AUTO            0       // 자동 추적 (SCAN/TRACK)
#define CMD_JOG             1       // 수동 jog -> MANUAL
#define CMD_STOW            2       // 빗물 -> STOW_POS
#define CMD_HOLD            3       // E_STOP / 장애물 / LINK_LOST -> HOLD

#define RX_BUF_SIZE         32
#define LINK_TIMEOUT_MS     500     // CMD 50 ms 주기 -> 10개 연속 놓치면 link lost
#define STATUS_PERIOD_MS    100     // STAT 송신 주기 (MCU2 link timeout 500 ms보다 충분히 짧게)


// FND (1-digit, common anode -> active-low: 세그먼트를 켜려면 LOW)
PinName_t pinFND[8] = {PB_12, PB_13, PB_14, PB_15, PC_6, PC_9, PC_10, PC_11};  // a, b, c, d, e, f, g, dp
const int dashFND[8] = {0,0,0,0,0,0,1,0};   // '-' : segment g only


//==================================================================
// Variables, functions
//==================================================================

// ======================= FSM =======================
typedef enum {
     INIT,         // 초기 위치 및 시스템 설정  
     SCAN,         // 빛 방향 감지 
     TRACK,        // 조도 센서를 이용한 자동 추적 
     MANUAL,       // 키보드 이용한 수동 조종 (키보드 대체)
     HOLD,         // 장애물, 비상 정지, 통신 끊김 대응 
     STOW_POS,     // 빗물 세척 자세 및 야간 복귀 자세 
     SHADE         // 고온 감지 및 가림막 제어  
} State_t;

State_t state = INIT;          // current state
State_t prev_state = INIT;     // state of the previous tick -> used to detect entry

const char *stateName[7] = {
    "INIT",
    "SCAN",
    "TRACK",
    "MANUAL",
    "HOLD",
    "STOW_POS",
    "SHADE"
};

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

// Calibration gain (UL, UR, LL, LR)
uint32_t cds_gain[4] = {1152, 981, 970, 1010}; 

uint32_t cds_raw[4] = {0}; 
uint32_t cds_cal[4] = {0}; 

int32_t error_x = 0; 
int32_t error_y = 0; 

uint8_t cds_dark = 0; 
uint8_t cds_sat = 0; 


// BLuetooth (UART)
volatile uint8_t rx_buffer[RX_BUF_SIZE];   // 수신 데이터 저장 (ring buffer)
volatile uint8_t rx_head = 0;     // 데이터 저장 위치
volatile uint8_t rx_tail = 0;     // 데이터 읽기 위치
volatile uint8_t rx_overflow = 0; // 버퍼 초과 여부

// Received CMD packet
uint8_t  cmd_mode    = CMD_HOLD;  // MCU2 명령 모드 (아직 못 받았으면 HOLD로 간주)
int8_t   jog_x       = 0;         // -1 left / 0 / +1 right
int8_t   jog_y       = 0;         // -1 down / 0 / +1 up
uint8_t  cmd_rx_once = 0;         // 유효 패킷을 한 번이라도 받았는지
uint32_t last_cmd_ms = 0;         // 마지막 유효 패킷 수신 시각
uint32_t chk_err     = 0;         // checksum 오류 개수 (디버깅용)

// Temperature & Humidity Sensor
int temperature = -1;          // 측정 온도, -1은 미측정 상태
uint32_t last_temp_time = 0;   // 마지막 온도 측정 시도 시간


// TIM1 & counters
volatile uint8_t tick_flag = 0;         // TIM1 ISR: set to 1 every 50 ms
volatile uint32_t tick_count = 0;       // TIM1 ISR: +1 every 50 ms (reset on state entry -> time in state)

// Night mode 
uint32_t dark_start_time = 0;
uint32_t sunrise_start_time = 0;

uint8_t dark_timing = 0;
uint8_t sunrise_timing = 0;
uint8_t flagSunrise = 0;

// Button
volatile uint8_t  flagCalib = 0;    // 보정 버튼 입력 여부 


// FSM input flags
uint8_t flagInit     = 0;  // 초기화 완료 여부
uint8_t flagLight    = 0;  // 빛 감지 여부
uint8_t flagNight    = 0;  // 야간 감지 여부
uint8_t flagTemp     = 0;  // 고온 감지 여부
uint8_t flagRain     = 0;  // 빗물 감지 여부
uint8_t flagObstacle = 0;  // 장애물 감지 여부
uint8_t flagStop     = 0;  // 비상 정지 여부
uint8_t flagLink     = 0;  // Bluetooth 통신 상태
uint8_t flagManual   = 0;  // 자동(0), 수동(1)
uint8_t flagRestart  = 0;  // HOLD 해제 가능 여부 (MCU2 mode != HOLD && link OK)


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
);

void output(void);  // 현재 FSM 상태에 맞는 동작 실행

// Solar tracking functions 
void updateCds(void);  // Cds 센서 보정 및 정규화 오차 계산 
void scanLight(void);  // 패널을 움직이며 빛의 방향 탐색
void trackLight(void);  // 조도 센서 4개를 비교하여 빛을 자동 추적
void manualControl(void);  // MCU 2의 키보드 명령에 따라 패널 이동
int  calibrateCds(void); 

// Servo control functions 
void initServoPosition(void);  // 초기 자세 
void moveServoSmooth(int32_t *pulse, int32_t target);
void stowPosition(void);  // 빗물 세척 자세 또는 야간 복귀 자세로 이동
void shadeControl(void);  // 가림막을 펼치거나 접음 

// Status display function 
void displayState(void);  // FND(sunrise countdown) 및 RGB LED(상태) 제어
void FND_write_CA(const int *seg);  // common anode FND 출력 (ecGPIO2 세그먼트 표를 반전해서 씀)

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


    // TIM1: main loop tick (50 ms)
    TIM_UI_init_ms(TIM1, 50) ;   

    // Button Initialization 
    GPIO_init(BUTTON_PIN, INPUT); 
    GPIO_pupd(BUTTON_PIN, PULL_UP); 
    EXTI_init(BUTTON_PIN, FALL, 2); 


    // Temperature & Humidity Sensor (DHT) Initialization 
    DHT11_init(DHT_PIN);
    last_temp_time = msTicks;

    // Servo Motors (PWM) Initialization 
    PWM_init(SERVO_PAN, 20);    
    PWM_init(SERVO_TILT, 20);  
    PWM_init(SERVO_SHADE, 20); 
    
    initServoPosition();       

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
    USART_init(USART1, BT_TX, BT_RX, BAUD_9600);
    
    // Tera Term (USART2) Initialization
    USART_init(USART2, PA_2, PA_3, BAUD_9600);

    // other initializations
    printf("MCU 1 initialized\r\n");
}

//==================================================================
//  Main
//==================================================================

int main(void){

    uint8_t ev_calib = 0;

    setup();

    // Print initial state
    printf("MODE: %s\r\n", stateName[state]);

    while(1){
        if(tick_flag == 1){

        // ------ 1) Event flag snapshot & clear -----------
            __disable_irq();

            tick_flag = 0;
            ev_calib = flagCalib;  // 보정 버튼 입력 복사
            flagCalib = 0;        // 버튼 Flag 초기화

            __enable_irq();

        // ------ 2) Input -----------

            // Bluetooth command
            receiveCommand();     // MCU 2 명령 수신 및 Flag 설정 

            // CdS recalibration
            if(ev_calib && state == INIT &&
               flagLink && !flagStop && !flagObstacle &&
               !flagRain && !flagTemp){

                int result = calibrateCds();

                if(result == 0)
                    printf("CALIB SUCCESS\r\n");

                else if(result == -1)
                    printf("CALIB FAIL: DARK\r\n");

                else if(result == -2)
                    printf("CALIB FAIL: SATURATION\r\n");

                else if(result == -3)
                    printf("CALIB CANCELLED: SAFETY\r\n");
            }

            // CdS sensor update
            updateCds();

            // Light detection
            flagLight = !cds_dark;

            // Night detection
           // Night detection
            if(cds_dark){
            
                if(!dark_timing){
                    dark_start_time = msTicks;
                    dark_timing = 1;
                }
            
                if(msTicks - dark_start_time >= NIGHT_TIME)
                    flagNight = 1;
            }
            else{
                dark_timing = 0;
            }

            // Calculate total light intensity
            uint32_t light_sum = cds_cal[0] + cds_cal[1]
                               + cds_cal[2] + cds_cal[3];

            // Sunrise detection
            if(flagNight && light_sum >= CDS_SUNRISE_SUM){
            
                if(!sunrise_timing){
                    sunrise_start_time = msTicks;
                    sunrise_timing = 1;
                }
            
                if(msTicks - sunrise_start_time >= SUNRISE_TIME){
                    flagSunrise = 1;
                    flagNight = 0;
                    sunrise_timing = 0;
                }
            } 
            else{
                sunrise_timing = 0;
                flagSunrise = 0;
            }
            // Initialization check
            flagInit = (tick_count >= 60); // 50 ms x 60 = 3초 경과

            // Temperature detection
            if(msTicks - last_temp_time >= 2100){

                if(DHT11_read() == DHT11_OK){

                    temperature = DHT11_temperature();

                    if(temperature >= TEMP_HIGH)
                        flagTemp = 1;  // 고온 감지

                    else if(temperature <= TEMP_LOW)
                        flagTemp = 0;  // 정상 온도 복귀
                }

                last_temp_time = msTicks;
            }

        // ------ 3) Next state -----------
            nextState(flagInit, flagLight, flagNight,
                      flagTemp, flagRain, flagObstacle,
                      flagStop, flagLink, flagManual,
                      flagRestart);

        // ------ 4) Entry action -----------
            if(state != prev_state){

                __disable_irq();
                tick_count = 0;
                __enable_irq();

                // Print current mode
                if(state == STOW_POS){
                
                    if(flagRain)
                        printf("MODE: RAIN\r\n");
                
                    else
                        printf("MODE: NIGHT\r\n");
                }
                else{
                    printf("MODE: %s\r\n", stateName[state]);
                }                if(state == INIT && flagLink)
                initServoPosition();  // 재시작하여 INIT에 진입하면 초기 자세 복귀

                prev_state = state;
            }

        // ------ 5) Output -----------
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
    if(flagStop || flagObstacle){
        state = HOLD;       // 비상 정지 또는 장애물 감지
        return;
    }

    // Communication check
    if(!flagLink){
        if(state != INIT) state = HOLD;  // 초기화 중에는 연결 대기
        return;
    }

    // HOLD: MCU2가 HOLD를 풀어 줄 때까지 대기 (해제 판단은 MCU2 System FSM)
    if(state == HOLD && !flagRestart) return;

    // Priority 2: Overheat protection
    if(flagTemp){
        state = SHADE;      // 고온 감지 시 차광
        return;
    }

    // Priority 3: Rain cleaning
    if(flagRain){
        state = STOW_POS;   // 빗물 감지 시 세척 자세
        return;
    }

    // State transition
    switch(state){

        case INIT:
            if(flagInit){
                if     (flagManual) state = MANUAL;
                else if(flagNight)  state = STOW_POS;
                else if(flagLight)  state = TRACK;
                else                state = SCAN;
            }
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
            if(flagRestart) state = INIT;   // mode != HOLD && link OK -> 초기 자세부터 다시 시작
        break;

        case STOW_POS:
            if     (flagManual) state = MANUAL;
            else if(!flagNight) state = SCAN;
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
        // 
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
    if(state != HOLD && state != INIT && flagLink) shadeControl();  // 비상 정지 및 장애물 감지 상태가 아니라면 
    // 과열 여부에 따라 가림막을 펼치거나 접음 

    // Status display (FND & RGB LED)
    displayState(); 

    // Send status data to MCU 2
    static uint32_t last_status_time = 0;
    
    if(msTicks - last_status_time >= STATUS_PERIOD_MS){
        last_status_time = msTicks;
        sendStatus();
} 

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

// updateCds(): Apply calibration gain and calculate normalized errors 
void updateCds(void){

    // Copy ADC values
    __disable_irq(); 

    cds_raw[0] = cds_ul;   // 왼쪽 위 센서의 원본 ADC 값 
    cds_raw[1] = cds_ur;   // 오른쪽 위 센서
    cds_raw[2] = cds_ll;   // 왼쪽 아래 
    cds_raw[3] = cds_lr;   // 오른쪽 아래
    
    __enable_irq(); 

    // Calibration and saturation check
    cds_sat = 0; // 포화 감지 Flag 초기화 
    
    for(int i = 0; i < 4; i++) { 

        if(cds_raw[i] >= CDS_SAT) cds_sat = 1; 

        cds_cal[i] = cds_raw[i] * cds_gain[i] / GAIN_SCALE;
        
        if(cds_cal[i] > 4095) cds_cal[i] = 4095; 
    }

    // Calculate Light intensity 
    int32_t left   = cds_cal[0] + cds_cal[2];   // 왼쪽 센서 값의 합 
    int32_t right  = cds_cal[1] + cds_cal[3];   // 오른쪽 센서 값의 합 
    int32_t top    = cds_cal[0] + cds_cal[1];   // 위 
    int32_t bottom = cds_cal[2] + cds_cal[3];   // 아래 

    // Dark detection 
    if(left + right < CDS_DARK_SUM){

        cds_dark = 1;  // 전체 조도 값이 400 미만이면 어두운 상태 
        error_x = 0; 
        error_y = 0; 

        return; 

    }

    cds_dark = 0; 

    // Calcultate normalized errors 
    error_x = (left - right) * 1000 / (left + right); 
    error_y = (top - bottom) * 1000 / (top + bottom); 

}

// calibrateCds(): Calculate calibration gains
int calibrateCds(void){

    uint32_t sum[4] = {0};
    uint32_t avg[4] = {0};
    uint32_t avg_all = 0;

    // Collect ADC samples
    for(int n = 0; n < CALIB_N; n++){

        receiveCommand();  // 보정 중에도 Bluetooth 명령 확인

        // Safety check
        if(!flagLink || flagStop || flagObstacle ||
           flagRain || flagTemp)
            return -3;    // 보호 조건 발생 시 보정 중단

        updateCds();

        if(cds_sat) return -2;  // 센서 포화

        for(int i = 0; i < 4; i++){
            sum[i] += cds_raw[i];
        }

        if(n % 2 == 1) sendStatus();   // 보정(약 1.6 s) 중에도 100 ms마다 STAT 송신 -> MCU2 LINK_LOST 방지

        delay_ms(CALIB_DT);
    }

    // Final safety check
    receiveCommand();

    if(!flagLink || flagStop || flagObstacle ||
       flagRain || flagTemp)
        return -3;

    // Calculate average values
    for(int i = 0; i < 4; i++){

        avg[i] = sum[i] / CALIB_N;

        if(avg[i] < CALIB_MIN) return -1;

        avg_all += avg[i];
    }

    avg_all /= 4;

    // Calculate calibration gains
    for(int i = 0; i < 4; i++){

        cds_gain[i] = avg_all * GAIN_SCALE / avg[i];
    }

    return 0;  // 보정 성공
}

// trackLight(): Dual-axis automatic solar tracking
void trackLight(void){

    // Check sensor conditions
    if(cds_dark) return;

    // Rule-based control: deadband 밖이면 고정 step(TRACK_STEP)만 이동 (비례 제어 X)
    // Pan control
    if     (error_x >  CDS_DB) pan_pulse += PAN_LEFT_SIGN * TRACK_STEP;  // 왼쪽이 더 밝음
    else if(error_x < -CDS_DB) pan_pulse -= PAN_LEFT_SIGN * TRACK_STEP;  // 오른쪽이 더 밝음

    // Tilt control
    if     (error_y >  CDS_DB) tilt_pulse += TILT_UP_SIGN * TRACK_STEP;  // 위쪽이 더 밝음
    else if(error_y < -CDS_DB) tilt_pulse -= TILT_UP_SIGN * TRACK_STEP;  // 아래쪽이 더 밝음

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
    pan_pulse += scan_dir * 10;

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

// manualControl(): Manual panel control using jog direction from MCU2
void manualControl(void){

    // jog_x, jog_y의 부호(sign)만 보고 고정 step(JOG_STEP)만큼 이동
    if     (jog_x < 0) pan_pulse += PAN_LEFT_SIGN * JOG_STEP;   // 왼쪽 이동
    else if(jog_x > 0) pan_pulse -= PAN_LEFT_SIGN * JOG_STEP;   // 오른쪽 이동

    if     (jog_y > 0) tilt_pulse += TILT_UP_SIGN * JOG_STEP;   // 위쪽 이동
    else if(jog_y < 0) tilt_pulse -= TILT_UP_SIGN * JOG_STEP;   // 아래쪽 이동

    // Limit pulse width
    if     (pan_pulse > 2500) pan_pulse = 2500;
    else if(pan_pulse <  500) pan_pulse = 500;

    if     (tilt_pulse > 2500) tilt_pulse = 2500;
    else if(tilt_pulse <  500) tilt_pulse = 500;

    // Update servo positions
    PWM_pulsewidth_us(SERVO_PAN, pan_pulse);
    PWM_pulsewidth_us(SERVO_TILT, tilt_pulse);

    // 받은 jog는 한 번만 사용 (다음 CMD 패킷이 올 때까지 계속 움직이지 않도록)
    jog_x = 0;
    jog_y = 0;
}

// moveServoSmooth(): Gradually move toward target position
void moveServoSmooth(int32_t *pulse, int32_t target){

    if(*pulse < target){

        *pulse += STOW_STEP;  // 목표 위치 방향으로 이동

        if(*pulse > target)
            *pulse = target;  // 목표 위치 초과 방지
    }

    else if(*pulse > target){

        *pulse -= STOW_STEP;  // 반대 방향으로 이동

        if(*pulse < target)
            *pulse = target;  // 목표 위치 초과 방지
    }
}

// stowPosition(): Rain cleaning or nighttime position
void stowPosition(void){

    int32_t target_pan;
    int32_t target_tilt;

    // Rain cleaning position
    if(flagRain == 1){

        target_pan = 1500;
        target_tilt = 2300;
    }

    // Nighttime position
    else{

        target_pan = NIGHT_PAN;
        target_tilt = NIGHT_TILT;
    }

    // Smooth movement toward target position
    moveServoSmooth(&pan_pulse, target_pan);
    moveServoSmooth(&tilt_pulse, target_tilt);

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

    // FND display: sunrise countdown only
    // 일출 판정 중(sunrise_timing == 1)이면 남은 초를 표시 (5 -> 4 -> 3 -> 2 -> 1), 그 외에는 '-'
    if(sunrise_timing){

        uint32_t elapsed = msTicks - sunrise_start_time;
        uint32_t remain_ms = (elapsed < SUNRISE_TIME) ? (SUNRISE_TIME - elapsed) : 0;
        uint32_t remain_s  = (remain_ms + 999) / 1000;   // 올림(ceil): 5000 ms -> 5, 1 ms -> 1 (0은 안 보임)

        if(remain_s > 9) remain_s = 9;     // 1자리 FND
        if(remain_s < 1) remain_s = 1;

        FND_write_CA(numberFND[remain_s]);
    }
    else{
        FND_write_CA(dashFND);
    }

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

        // Green LED
        case TRACK:
            GPIO_write(LED_RED, LOW);
            GPIO_write(LED_GREEN, HIGH);
            GPIO_write(LED_BLUE, LOW);
        break;

        // Yellow LED
        case MANUAL:
            GPIO_write(LED_RED, HIGH);
            GPIO_write(LED_GREEN, HIGH);
            GPIO_write(LED_BLUE, LOW);
        break;

        // Red LED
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

        // Purple LED
        case SHADE:
            GPIO_write(LED_RED, HIGH);
            GPIO_write(LED_GREEN, LOW);
            GPIO_write(LED_BLUE, HIGH);
        break;
    }
}

// FND_write_CA(): Common anode FND output
// ecGPIO2의 numberFND 표는 active-high(common cathode) 기준 -> 값을 반전해서 출력
void FND_write_CA(const int *seg){
    for(int i = 0; i < 8; i++){
        GPIO_write(pinFND[i], seg[i] ? LOW : HIGH);   // 1(켜기) -> LOW
    }
}

// receiveCommand(): Parse CMD packets from MCU 2 and update FSM input flags
// byte-by-byte FSM : WAIT_STX -> WAIT_ID -> DATA -> CHK (MCU2 parse_rx()와 같은 구조)
void receiveCommand(void){
    enum { P_STX, P_ID, P_DATA, P_CHK };
    static uint8_t pstate = P_STX;
    static uint8_t pbuf[CMD_LEN];
    static uint8_t pidx = 0, chk = 0;

    // Buffer overflow check: 쌓인 바이트를 버리고 다음 STX부터 다시 동기화
    // (flagStop을 latch하지 않음 -> 다음 유효 패킷이 오면 정상 복귀)
    __disable_irq();
    if(rx_overflow){
        rx_overflow = 0;
        rx_tail = rx_head;
        pstate = P_STX;
    }
    __enable_irq();

    // Read received data
    while(rx_tail != rx_head){

        uint8_t c = rx_buffer[rx_tail];
        rx_tail = (rx_tail + 1) % RX_BUF_SIZE;

        switch(pstate){
            case P_STX:
                if(c == PKT_STX) pstate = P_ID;
                break;

            case P_ID:
                if(c == ID_CMD){ chk = c; pidx = 0; pstate = P_DATA; }
                else pstate = (c == PKT_STX) ? P_ID : P_STX;   // 모르는 ID -> 다시 STX 찾기
                break;

            case P_DATA:
                pbuf[pidx++] = c;
                chk ^= c;
                if(pidx >= CMD_LEN) pstate = P_CHK;
                break;

            case P_CHK:
                if(c == chk && pbuf[0] <= CMD_HOLD){           // valid packet
                    cmd_mode = pbuf[0];
                    jog_x    = (int8_t)pbuf[1];   // 0xFF -> -1
                    jog_y    = (int8_t)pbuf[2];
                    last_cmd_ms = msTicks;
                    cmd_rx_once = 1;
                }
                else chk_err++;                                 // 깨진 패킷은 버림
                pstate = P_STX;
                break;
        }
    }

    // Communication check: 500 ms 안에 유효 패킷을 받았는가
    flagLink = cmd_rx_once && (msTicks - last_cmd_ms <= LINK_TIMEOUT_MS);

    // cmd_mode -> FSM input flags (판단은 MCU2, MCU1은 mode를 flag로 번역만)
    flagManual   = flagLink && (cmd_mode == CMD_JOG);
    flagRain     = flagLink && (cmd_mode == CMD_STOW);
    flagStop     = flagLink && (cmd_mode == CMD_HOLD);
    flagObstacle = 0;                       // 장애물은 MCU2가 HOLD에 합쳐서 보냄
    flagRestart  = flagLink && (cmd_mode != CMD_HOLD);   // HOLD 해제 조건

    // Safety check: MANUAL이 아니면 jog 무시
    if(!flagManual || flagTemp){
        jog_x = 0;
        jog_y = 0;
    }
}

// sendStatus(): Send STAT packet to MCU 2
// [STX | 'S' | state | pan | tilt | temp | V | CHK] = 8 bytes, 9600 bps -> about 8.3 ms (blocking)
void sendStatus(void){

    uint8_t pkt[3 + STAT_LEN];

    // Convert pulse width to angle (500~2500 us -> 0~180 deg)
    int32_t pan_angle  = (pan_pulse  - 500) * 180 / 2000;
    int32_t tilt_angle = (tilt_pulse - 500) * 180 / 2000;

    if     (pan_angle  < 0)   pan_angle  = 0;
    else if(pan_angle  > 180) pan_angle  = 180;
    if     (tilt_angle < 0)   tilt_angle = 0;
    else if(tilt_angle > 180) tilt_angle = 180;

    // Temperature: 미측정(-1)이면 0
    int32_t temp = temperature;
    if     (temp < 0)   temp = 0;
    else if(temp > 255) temp = 255;

    // Create status packet
    pkt[0] = PKT_STX;
    pkt[1] = ID_STAT;
    pkt[2] = (uint8_t)state;
    pkt[3] = (uint8_t)pan_angle;
    pkt[4] = (uint8_t)tilt_angle;
    pkt[5] = (uint8_t)temp;
    pkt[6] = 0;                     // V*10 : 태양광 패널 없음 -> 0
    pkt[7] = pkt[1] ^ pkt[2] ^ pkt[3] ^ pkt[4] ^ pkt[5] ^ pkt[6];

    // Send status packet
    USART1_write(pkt, sizeof(pkt));
}


//==================================================================
//  Timer Interrupt Service Routine 
//==================================================================

// TIM1 update: 50 ms system tick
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

// USART2 Interrupt: PC serial input
void USART2_IRQHandler(void){

    if(is_USART2_RXNE()){
        USART2_read();  // MCU 1에서는 PC 키보드 입력을 사용하지 않으므로 읽고 버림
    }
}

// USART1 Interrupt: Receive Bluetooth data
void USART1_IRQHandler(void){

    if(is_USART1_RXNE()){

        uint8_t data = USART1_read();
        uint8_t next = (rx_head + 1) % RX_BUF_SIZE;

        if(next != rx_tail){
            rx_buffer[rx_head] = data;
            rx_head = next;
        }
        else{
            rx_overflow = 1;
        }
    }
}

//==================================================================
//  EXTI Interrupt Service Routines
//==================================================================

// EXTI Interrupt: Calibration button 
void EXTI15_10_IRQHandler(void){

    if(is_pending_EXTI(BUTTON_PIN)){

        flagCalib = 1;                  // 재보정 요청

        clear_pending_EXTI(BUTTON_PIN); // 인터럽트 Flag 초기화
    }
}