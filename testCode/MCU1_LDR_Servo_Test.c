/*----------------------------------------------------------------
  MCU1_LDR_Servo_Test.c  —  LDR 4개 + pan/tilt 서보 배선 확인용 테스트
  MCU1 (NUCLEO-F411RE), EC 드라이버(ecADC2, ecPWM2, ecUART2, ecSysTick2)

  ※ 최종 추적 코드가 아님. "배선이 맞나 / 방향이 맞나 / 값이 어떻게 나오나"만 봄.

  핀 (설계 문서 6-1)
    LDR UL  PA0 (ADC1_IN0)  → JDR1       서보 pan   PB5 (TIM3_CH2)
    LDR UR  PA1 (ADC1_IN1)  → JDR2       서보 tilt  PB4 (TIM3_CH1)
    LDR LL  PA4 (ADC1_IN4)  → JDR3       PC 터미널  USART2 PA2/PA3, 9600 bps
    LDR LR  PB0 (ADC1_IN8)  → JDR4

  배선
    LDR: 3.3 V – LDR – 노드(→ADC 핀) – 10 kΩ(또는 4.7 kΩ) – GND
         밝을수록 LDR 저항 ↓ → 노드 전압 ↑ → ADC 값 ↑
    서보: 외부 5 V, GND는 NUCLEO GND와 공통

  ADC 방식 (테스트라 가장 단순하게)
    injected group 4ch + software start (JADC_start → JEOC 대기 → JDR1~4).
    regular group은 EOCS=1이라 4ch scan이 번거로워서 injected 사용.
    최종 코드에서는 JADC_trigger_init(TIM2, ...) + ADC_IRQHandler로 바꾸면 됨.

  PC 터미널 키 (Tera Term 등, 9600 bps)
    a / d : pan  -5° / +5°        w / s : tilt +5° / -5°
    c     : pan, tilt 모두 90°     p     : 자동 sweep on/off (pan 60~120°, tilt 70~110°)
    space : 출력 일시정지 / 재개
----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"
#include <stdio.h>

#define SERVO_PERIOD_MS   20
#define PULSE_0_US       500
#define PULSE_180_US    2500
#define ANG_MIN           10      // 기구 끝에 부딪히지 않게 여유
#define ANG_MAX          170
#define JOG_STEP           5
#define PRINT_MS         200

#define PAN_PIN   PB_5
#define TILT_PIN  PB_4

static PinName_t ldr_pin[4] = { PA_0, PA_1, PA_4, PB_0 };   // UL, UR, LL, LR
static const char *ldr_name[4] = { "UL", "UR", "LL", "LR" };

static volatile uint8_t key_rx = 0;       // USART2 ISR → main
static int pan_deg = 90, tilt_deg = 90;
static uint32_t ldr_raw[4];

static uint32_t angle_to_us(int deg) {
    if (deg < 0)   deg = 0;
    if (deg > 180) deg = 180;
    return PULSE_0_US + (uint32_t)(PULSE_180_US - PULSE_0_US) * (uint32_t)deg / 180;
}

static int clamp_ang(int deg) {
    if (deg < ANG_MIN) return ANG_MIN;
    if (deg > ANG_MAX) return ANG_MAX;
    return deg;
}

static void servo_update(void) {
    pan_deg  = clamp_ang(pan_deg);
    tilt_deg = clamp_ang(tilt_deg);
    PWM_pulsewidth_us(PAN_PIN,  angle_to_us(pan_deg));
    PWM_pulsewidth_us(TILT_PIN, angle_to_us(tilt_deg));
}

// injected 4ch 한 번 변환 (software start). SCAN=1이면 JEOC는 4개 다 끝난 뒤에 set.
static void ldr_read_all(void) {
    JADC_start();
    while (!is_ADC_JEOC()) { ; }
    for (int i = 0; i < 4; i++) ldr_raw[i] = JADC_read(i + 1);
    clear_ADC_JEOC();                       // JDR을 읽어도 JEOC는 안 지워짐
}

int main(void) {
    RCC_PLL_init();                         // 84 MHz
    SysTick_init();
    USART_init(USART2, PA_2, PA_3, BAUD_9600);   // printf → USART2, RX 인터럽트 on

    // ADC: 핀마다 JADC_init(GPIO ANALOG + 샘플링 시간), 마지막에 4ch 시퀀스
    for (int i = 0; i < 4; i++) JADC_init(ldr_pin[i]);
    JADC_sequence(ldr_pin, 4);              // UL→JDR1, UR→JDR2, LL→JDR3, LR→JDR4

    PWM_init(PAN_PIN,  SERVO_PERIOD_MS);    // 둘 다 TIM3, 같은 20 ms 주기
    PWM_init(TILT_PIN, SERVO_PERIOD_MS);
    servo_update();                         // 90°, 90°에서 시작

    printf("\r\n=== MCU1 LDR + Servo test ===\r\n");
    printf("a/d pan, w/s tilt, c center, p sweep, space pause\r\n");

    uint32_t t_print = 0, t_sweep = 0;
    int sweep = 0, print_on = 1, dir = 1;

    while (1) {
        // ---- 1. 키 입력 처리 ----
        uint8_t k = key_rx;
        if (k) {
            key_rx = 0;
            switch (k) {
                case 'a': pan_deg  -= JOG_STEP; break;
                case 'd': pan_deg  += JOG_STEP; break;
                case 'w': tilt_deg += JOG_STEP; break;
                case 's': tilt_deg -= JOG_STEP; break;
                case 'c': pan_deg = 90; tilt_deg = 90; sweep = 0; break;
                case 'p': sweep = !sweep; pan_deg = 90; tilt_deg = 90; break;
                case ' ': print_on = !print_on; break;
                default: break;
            }
            servo_update();
            printf(">> key '%c'  pan %d  tilt %d\r\n", k, pan_deg, tilt_deg);
        }

        // ---- 2. 자동 sweep: 1°씩 30 ms마다 (SG90 약 0.1 s/60°보다 느리게) ----
        if (sweep && (msTicks - t_sweep >= 30)) {
            t_sweep = msTicks;
            pan_deg  += dir;
            tilt_deg  = 90 + (pan_deg - 90) * 2 / 3;   // tilt도 같이 70~110°
            if (pan_deg >= 120 || pan_deg <= 60) dir = -dir;
            servo_update();
        }

        // ---- 3. LDR 읽고 출력 ----
        if (print_on && (msTicks - t_print >= PRINT_MS)) {
            t_print = msTicks;
            ldr_read_all();

            for (int i = 0; i < 4; i++) {
                uint32_t mv = ldr_raw[i] * 3300 / 4095;     // 정수 연산(printf float 회피)
                printf("%s %4lu(%4lumV)  ", ldr_name[i],
                       (unsigned long)ldr_raw[i], (unsigned long)mv);
            }
            // 참고용: 보정 안 한 raw 합의 차이. 부호가 손으로 가렸을 때 예상대로 바뀌는지 확인
            long lr = (long)(ldr_raw[0] + ldr_raw[2]) - (long)(ldr_raw[1] + ldr_raw[3]);
            long ud = (long)(ldr_raw[0] + ldr_raw[1]) - (long)(ldr_raw[2] + ldr_raw[3]);
            printf("| L-R %5ld  U-D %5ld | pan %3d tilt %3d\r\n", lr, ud, pan_deg, tilt_deg);
        }
    }
}

// USART2 RX (PC 키보드): ISR에서는 저장만, 처리는 main
void USART2_IRQHandler(void) {
    if (is_USART2_RXNE()) {
        key_rx = USART2_read();
    }
}
