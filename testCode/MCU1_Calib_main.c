/*----------------------------------------------------------------
  MCU1_Calib_main.c  —  LDR 4개 보정(calibration) 단독 실행 파일 (헤더 없이 한 파일)
  필요한 것: 기존 EC 드라이버만

  PC 터미널(Tera Term, 9600 bps) 키
    k : CALIB 실행  (빛을 헤드 정면에서 비춘 상태로, 1.6 s 동안 가만히)
    r : 보정 초기화 (gain = 1.000)
    m : ex, ey 최소/최대 기록 초기화 (deadband 정할 때)
    space : 출력 정지 / 재개

  출력 한 줄 (순서 UL UR LL LR)
    C raw .... | cal .... | ex  ey [ex min~max  ey min~max]
    맨 앞 C = 보정됨, - = 보정 전
----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"
#include <stdio.h>

/*---------------- LDR 보정 함수 설명 ----------------
  MCU1 Tracker, ecADC2 injected group 사용 (UL PA0, UR PA1, LL PA4, LR PB0)

  사용 순서
    LDR_init();                       // ADC injected 4ch 설정 (software start)
    ...빛을 헤드 정면에서 4개에 똑같이 비춘 상태로...
    if (LDR_calibrate() == 0) { OK }  // 약 1.6 s 블로킹. 실패하면 gain은 이전 값 유지
    ...
    LDR_update();                     // 읽기 + 보정 (제어 주기마다)
    int ex, ey;
    if (LDR_error(&ex, &ey) == 0) { ex, ey 사용 }   // -1이면 DARK

  보정 = 채널별 GAIN(곱하기) 정규화, Q10 고정소수점(1.0 = 1024)
    gain[i] = avg_all / avg[i],  cal[i] = raw[i] * gain[i] / 1024
  오차 (‰, -1000 ~ +1000)
    ex = (L - R) * 1000 / (L + R)   + : 왼쪽이 밝음   (L = UL+LL, R = UR+LR)
    ey = (U - D) * 1000 / (U + D)   + : 위쪽이 밝음   (U = UL+UR, D = LL+LR)
----------------------------------------------------------------*/

// ================= LDR 설정 =================
enum { LDR_UL = 0, LDR_UR, LDR_LL, LDR_LR };

#define LDR_CAL_N        32     // CALIB 평균 횟수
#define LDR_CAL_DT_MS    50     // 샘플 간격 (32 × 50 ms = 1.6 s)
#define LDR_CAL_MIN     200     // 이보다 어두운 채널이 있으면 CALIB 실패
#define LDR_SAT        4050     // 포화(saturation) 기준
#define LDR_DARK_SUM    400     // L+R 또는 U+D가 이보다 작으면 DARK
#define LDR_Q10        1024

// ================= LDR 함수 =================
static PinName_t ldr_pin[4] = { PA_0, PA_1, PA_4, PB_0 };   // UL, UR, LL, LR

static uint32_t ldr_raw[4];
static uint32_t ldr_cal[4];
static uint32_t ldr_gain[4] = { LDR_Q10, LDR_Q10, LDR_Q10, LDR_Q10 };

static void LDR_init(void) {
    for (int i = 0; i < 4; i++) JADC_init(ldr_pin[i]);   // GPIO ANALOG + 샘플링 시간
    JADC_sequence(ldr_pin, 4);                            // UL→JDR1 ... LR→JDR4
}

// injected 4ch software start. SCAN=1이라 JEOC는 4개 다 끝나야 set, clear는 직접
static void LDR_read_raw(void) {
    JADC_start();
    while (!is_ADC_JEOC()) { ; }
    for (int i = 0; i < 4; i++) ldr_raw[i] = JADC_read(i + 1);
    clear_ADC_JEOC();
}

static void LDR_update(void) {
    LDR_read_raw();
    for (int i = 0; i < 4; i++) {
        uint32_t v = ldr_raw[i] * ldr_gain[i] / LDR_Q10;   // 4095 × 2048 정도, 32 bit 충분
        ldr_cal[i] = (v > 4095) ? 4095 : v;
    }
}

static int LDR_calibrate(void) {
    uint32_t acc[4] = { 0, 0, 0, 0 };
    int sat = 0;

    for (int n = 0; n < LDR_CAL_N; n++) {
        LDR_read_raw();
        for (int i = 0; i < 4; i++) {
            acc[i] += ldr_raw[i];
            if (ldr_raw[i] >= LDR_SAT) sat = 1;
        }
        delay_ms(LDR_CAL_DT_MS);
    }

    uint32_t avg[4], avg_all = 0;
    for (int i = 0; i < 4; i++) { avg[i] = acc[i] / LDR_CAL_N; avg_all += avg[i]; }
    avg_all /= 4;

    // 실패하면 gain을 바꾸지 않음 (어두우면 gain이 너무 커지고, 포화면 차이가 안 보임)
    for (int i = 0; i < 4; i++) if (avg[i] < LDR_CAL_MIN) return -1;
    if (sat) return -2;

    for (int i = 0; i < 4; i++) ldr_gain[i] = avg_all * LDR_Q10 / avg[i];
    return 0;
}

static void LDR_calib_reset(void) {
    for (int i = 0; i < 4; i++) ldr_gain[i] = LDR_Q10;
}

// (a - b) * 1000 / (a + b)
static int norm_err(uint32_t a, uint32_t b) {
    return (int)(((int32_t)a - (int32_t)b) * 1000 / (int32_t)(a + b));
}

static int LDR_error(int *ex, int *ey) {
    uint32_t L = ldr_cal[LDR_UL] + ldr_cal[LDR_LL];
    uint32_t R = ldr_cal[LDR_UR] + ldr_cal[LDR_LR];
    uint32_t U = ldr_cal[LDR_UL] + ldr_cal[LDR_UR];
    uint32_t D = ldr_cal[LDR_LL] + ldr_cal[LDR_LR];

    if (L + R < LDR_DARK_SUM || U + D < LDR_DARK_SUM) { *ex = 0; *ey = 0; return -1; }
    *ex = norm_err(L, R);
    *ey = norm_err(U, D);
    return 0;
}

static int LDR_is_saturated(void) {
    for (int i = 0; i < 4; i++) if (ldr_raw[i] >= LDR_SAT) return 1;
    return 0;
}

// ================= main =================
#define PRINT_MS  200

static volatile uint8_t key_rx = 0;

int main(void) {
    RCC_PLL_init();
    SysTick_init();
    USART_init(USART2, PA_2, PA_3, BAUD_9600);
    LDR_init();

    printf("\r\n=== LDR calibration ===\r\n");
    printf("light the head from the FRONT, then press k\r\n");

    int calibrated = 0, print_on = 1;
    int ex_min = 1000, ex_max = -1000, ey_min = 1000, ey_max = -1000;
    uint32_t t_print = 0;

    while (1) {
        uint8_t k = key_rx;
        if (k) {
            key_rx = 0;
            if (k == 'k') {
                printf("\r\n[CALIB] hold still 1.6 s ...\r\n");
                int r = LDR_calibrate();
                if (r == 0) {
                    calibrated = 1;
                    for (int i = 0; i < 4; i++)
                        printf("[CALIB] ch%d gain %lu.%03lu\r\n", i,
                               (unsigned long)(ldr_gain[i] / LDR_Q10),
                               (unsigned long)((ldr_gain[i] % LDR_Q10) * 1000 / LDR_Q10));
                    printf("[CALIB] OK (ch0 UL, ch1 UR, ch2 LL, ch3 LR)\r\n\r\n");
                }
                else if (r == -1) printf("[CALIB] FAIL: too dark\r\n");
                else              printf("[CALIB] FAIL: saturated, move light farther\r\n");
                ex_min = ey_min = 1000; ex_max = ey_max = -1000;
            }
            else if (k == 'r') { LDR_calib_reset(); calibrated = 0; printf("[CALIB] reset\r\n"); }
            else if (k == 'm') { ex_min = ey_min = 1000; ex_max = ey_max = -1000; printf("[min/max reset]\r\n"); }
            else if (k == ' ') print_on = !print_on;
        }

        if (print_on && (msTicks - t_print >= PRINT_MS)) {
            t_print = msTicks;
            LDR_update();

            int ex, ey;
            int dark = LDR_error(&ex, &ey);

            printf("%c raw %4lu %4lu %4lu %4lu | cal %4lu %4lu %4lu %4lu | ",
                   calibrated ? 'C' : '-',
                   (unsigned long)ldr_raw[0], (unsigned long)ldr_raw[1],
                   (unsigned long)ldr_raw[2], (unsigned long)ldr_raw[3],
                   (unsigned long)ldr_cal[0], (unsigned long)ldr_cal[1],
                   (unsigned long)ldr_cal[2], (unsigned long)ldr_cal[3]);
            if (dark) printf("DARK");
            else {
                if (ex < ex_min) ex_min = ex;
                if (ex > ex_max) ex_max = ex;
                if (ey < ey_min) ey_min = ey;
                if (ey > ey_max) ey_max = ey;
                printf("ex %5d ey %5d [ex %d~%d ey %d~%d]", ex, ey, ex_min, ex_max, ey_min, ey_max);
            }
            printf("%s\r\n", LDR_is_saturated() ? " SAT!" : "");
        }
    }
}

void USART2_IRQHandler(void) {
    if (is_USART2_RXNE()) key_rx = USART2_read();
}
