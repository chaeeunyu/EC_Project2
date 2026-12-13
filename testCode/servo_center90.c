/*----------------------------------------------------------------
  Servo_Center90.c  —  조립 전 SG90 서보를 90°(중앙)로 맞추는 코드
  MCU1 (NUCLEO-F411RE), EC 드라이버(ecPWM2, ecSysTick2) 사용

  핀 (설계 문서 MCU1 기준, 모두 TIM3)
    pan    서보  PB5  (TIM3_CH2)
    tilt   서보  PB4  (TIM3_CH1)
    가림막 서보  PC8  (TIM3_CH3)

  배선 (서보 1개씩 연결해도 되고, 3개 동시에도 됨)
    SG90 갈색(brown)  = GND    → 외부 5 V 전원 GND + NUCLEO GND (공통 GND 필수)
    SG90 빨강(red)    = +5 V   → 외부 5 V (1개만 잠깐 돌릴 땐 NUCLEO 5V 핀도 가능)
    SG90 주황(orange) = 신호   → PB5 / PB4 / PC8 중 하나

  사용법
    1) 업로드 → 서보 1개 연결 → 2초 안에 90°로 이동하고 멈춰 있음
    2) 그 상태에서 혼(horn)을 "정면/중앙" 방향으로 끼우고 혼 나사(M2)로 고정
    3) 다음 서보로 신호선만 옮겨 꽂기 (3개 핀 모두 1.5 ms가 나오고 있음)
    4) TEST_SWEEP을 1로 바꾸면 60°→90°→120°를 반복: 혼 방향이 맞는지 확인용
----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"

#define TEST_SWEEP   0          // 0: 90°에 고정, 1: 좌우로 조금 흔들어 확인

#define SERVO_PERIOD_MS  20     // 서보 PWM 주기 20 ms (50 Hz)
#define PULSE_0_US      500     // 0°   = 0.5 ms
#define PULSE_180_US   2500     // 180° = 2.5 ms

#define SERVO_ONE       PB_5

static const PinName_t servo_pin[3] = { PB_5, PB_4, PC_8 };   // pan, tilt, 가림막


// 각도[deg] → 펄스폭[us] (0.5 ms ~ 2.5 ms 선형 변환)
static uint32_t angle_to_us(uint32_t deg) {
    if (deg > 180) deg = 180;
    return PULSE_0_US + (PULSE_180_US - PULSE_0_US) * deg / 180;
}

static void servo_all(uint32_t deg) {
    for (int i = 0; i < 3; i++)
        PWM_pulsewidth_us(servo_pin[i], angle_to_us(deg));
}

static void servo_one(uint32_t deg){
    PWM_pulsewidth_us(SERVO_ONE, angle_to_us(deg));
}

int main(void) {
    RCC_PLL_init();                         // 84 MHz
    SysTick_init();                         // delay_ms용 1 ms tick

    // for (int i = 0; i < 3; i++)
    //     PWM_init(servo_pin[i], SERVO_PERIOD_MS);   // 세 핀 모두 TIM3, 같은 20 ms 주기

    //servo_all(90);                          // 1.5 ms → 90°

    PWM_init(SERVO_ONE, SERVO_PERIOD_MS);
    servo_one(90);

    while (1) {
#if TEST_SWEEP
        servo_all(60);  delay_ms(1000);
        servo_all(90);  delay_ms(1000);
        servo_all(120); delay_ms(1000);
        servo_all(90);  delay_ms(1000);

        servo_one(60);  delay_ms(1000);
        servo_one(90);  delay_ms(1000);
        servo_one(120); delay_ms(1000);
        servo_one(90);  delay_ms(1000);
#endif
    }
}
