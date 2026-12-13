# Pan-Tilt 추적 시스템 설계 문서

2026-12-13 · Chaeeun Yu

> 원본: Claude Docs "Pan-Tilt 추적 시스템 설계 문서" (2026-12-13 기준). 이 파일은 팀원이 직접 또는 AI로 수정할 수 있도록 내보낸 Markdown 사본입니다. 회로도는 [`circuit/`](https://github.com/chaeeunyu/EC-STM32F4-22200476/tree/main/ProjectDesign/circuit), 배치 그림은 [배치안](https://github.com/chaeeunyu/EC-STM32F4-22200476/blob/main/ProjectDesign/Layout/Solar_Tracker_Layout.md)에 있습니다.

## 0. 개요

**최종 확정 (11/30):** MCU 2개가 Bluetooth로 연결된 2축 태양광 추적 시스템입니다. **MCU1 Tracker**가 LDR 4개로 빛을 따라 pan/tilt 서보를 움직이고, **MCU2 Ground Station**이 빗물·접근 감지와 사용자 입력으로 시스템 모드를 결정해 명령합니다. 제어는 PID 없이 deadband + 고정 Δ step + FSM(rule-based)으로 만들고, 두 MCU가 각자 FSM을 가진 계층형 FSM(hierarchical FSM) 구조입니다.

- 기구 (12/10 변경): WEKIT 키트 배송이 늦어져 키트 없이 만듭니다. SG90 서보 3개(pan, tilt, 가림막)와 낱개 LDR 4개를 폼보드 몸체에 붙이고, 태양광 패널이 없어 패널 전압 측정은 뺍니다. 조이스틱 모듈(버튼 포함)도 없어 MCU2 수동 조작은 PC 키보드, 물리 비상정지는 보드 B1 버튼으로 합니다.
- 평가: 오차, 정착 시간 같은 성능 지표 대신 기능 데모(pass/fail)로 보여줍니다.
- 응용 분야: 태양광 패널 추적, 안테나/위성 지향(pointing), 카메라 짐벌, seeker의 LOS 추적.
- 발표 12/14, 팀 2명(MCU 1개 = 조원 1명 몫), 언어 C, EC 수업 드라이버(ec*2.h) 사용.

## 1. 과제 요건 충족표

모든 필수 요건을 넘기고, 센서·액추에이터·MCU 수에서 가산점을 노립니다.

| 요건 (템플릿) | 기준 | 이 프로젝트 |
| --- | --- | --- |
| 센서 | 3개 이상, analog + digital 포함 | analog 6입력: LDR ×4, LM35DT, 빗물 AO. digital 5입력: 빗물 DO, DHT11 (온습도, 1-wire), HC-SR04, B1 ×2 (MCU1 재보정, MCU2 물리 E_STOP) |
| 액추에이터 | 2개 이상 | SG90 서보 ×3 (pan, tilt, 가림막), RGB LED |
| 표시 · HMI | - | FND (MCU1), I2C LCD 1602 (MCU2), PC 키보드 터미널 (MCU2 USART2: 모드, jog, E_STOP) |
| 무선 통신 | 1개 이상 | Bluetooth HC-06 ×2: MCU2 master (AT+ROLE=M) ↔ MCU1 slave |
| Timer interrupt IRQ | 1개 이상 | MCU1 TIM5 UI, MCU2 TIM3 UI (+ ADC JEOC, TIM1 capture) |
| 모드 | 3개 이상 | System FSM 5개 + Tracker FSM 7개 |
| MCU | 많을수록 가산 | NUCLEO-F411RE ×2 |

## 2. Hardware 표

12/10부터 키트 없이 개별 부품과 폼보드로 만듭니다. 가격이 "보유"인 것은 이미 있는 부품이고, 구매 비용은 구매목록.xlsx에서 따로 관리합니다. 몸체 제작 방법은 프로젝트 파일 hardware/NoKit_Build_Plan.md에, 폼보드 도면과 단계별 조립 매뉴얼은 hardware/foam_build/Assembly_Manual.pdf(0~12단계, 9~11단계가 가림막 스탠드와 ㄱ자 가림막)에 있습니다.

| Item | Model / Description | Qty | MCU | 가격 (원) |
| --- | --- | --- | --- | --- |
| MCU | NUCLEO-F411RE | 2 | 1, 2 | 보유 |
| Actuator | SG90 서보 (pan, tilt, 가림막) | 3 | 1 | 빌림 |
| Analog sensor | CdS LDR GL5537 + 분압 저항 10 kΩ 5% (예비 4.7 kΩ/22 kΩ), 십자 칸막이 헤드 | 4 | 1 | 보유 확인 |
| Analog sensor | LM35DT 온도 센서 (TO-220, 헤드 뒷면) | 1 | 1 | 7,780 |
| Analog + digital sensor | 빗물 감지 SZH-SSBH-022 (LM393, AO/DO) | 1 | 2 | 1,500 |
| Digital sensor | 초음파 HC-SR04 | 1 | 2 | 보유 |
| Digital sensor | DHT11 온습도 모듈 (1-wire, ecDHT11) | 1 | 2 | 보유 |
| Digital input | NUCLEO B1 버튼 (MCU1 재보정, MCU2 물리 E_STOP) | 2 | 1, 2 | 보드 내장 |
| HMI | PC 키보드 + 시리얼 터미널 (USART2, 9600 bps) | 1 | 2 | 보유 |
| Actuator | RGB LED (또는 LED 3개 + 저항) | 1 | 1 | 보유 |
| Display | FND 1자리 7-segment, 공통 양극 (common anode) | 1 | 1 | 보유 |
| Display | I2C LCD 1602 | 1 | 2 | 보유 |
| Communication | HC-06 ×2 (MCU2 master / MCU1 slave) | 2 | 1, 2 | 보유 |
| 기구 | 폼보드 5 mm + 글루건 (몸체, 센서 헤드, ㄱ자 가림막 판·가림막 스탠드·공통 바닥판 S0), 철사 약 150 mm (가림막 팔) | 1 | 1 | 12/11 구매 |
| Power | 서보용 5 V 2~3 A (12 V 어댑터면 buck 컨버터), MCU2용 USB 보조배터리 | 1 | 1, 2 | 보유 확인 |

빠진 항목: WEKIT 키트(배송 지연), 조이스틱 모듈 ELB070682(버튼 포함), 태양광 패널과 패널 전압 측정, 28BYJ-48 스텝모터, ULN2003, 원점 스위치, 턴테이블, 부저, PT0100. (DHT11은 12/12에 다시 넣음)

**Software:** VS Code + PlatformIO, CMSIS, EC 드라이버(ecGPIO2, ecTIM2, ecPWM2, ecADC2, ecCAP2, ecEXTI2, ecUART2, ecI2C2, ecSysTick2, ecDHT11).

## 3. MCU 역할 분배

MCU 1개가 조원 1명의 몫으로 평가되므로, MCU1은 **실행(executor)**, MCU2는 판단(supervisor)을 맡아 반반으로 나눕니다. 실제 태양광 발전소에서 기상 관측 장치가 비를 감지해 추적기에 STOW를 명령하는 구조와 같습니다.

**담당 (12/03 확정):** MCU1 Tracker = 파트너, MCU2 Ground Station = Chaeeun.

|  | MCU1 · Tracker (실행) | MCU2 · Ground Station (판단) |
| --- | --- | --- |
| 위치 | 폼보드 베이스 위 pan-tilt 헤드 옆 | 1~3 m 떨어진 별도 박스 |
| analog 센서 | LDR ×4, LM35DT | 빗물 AO |
| digital 센서 | B1 버튼 (현장 재보정) | 빗물 DO, DHT11 (온습도), HC-SR04, B1 버튼 (물리 E_STOP) |
| 사람 입력 (HMI) | - | PC 키보드 (USART2): w/a/s/d jog, m 모드, space E_STOP, r 해제 |
| 액추에이터 · 표시 | SG90 서보 ×3, RGB LED, FND | I2C LCD, LD2 (링크 표시) |
| 주요 주변장치 | ADC injected, TIM2 trigger, TIM3 PWM | ADC injected (SW start), EXTI, I2C1, TIM1 ICAP, TIM4 PWM, USART1 + USART2, GPIO 1-wire (DHT11) |
| FSM | Tracker FSM (7상태) | System FSM (5상태) |
| 통신 | HC-06 slave. 명령 실행, 상태 보고 | HC-06 master (AT+ROLE=M). 모드 결정, 명령 송신, 링크 감시 |
| 발표에서 설명할 핵심 | 추적 규칙, LDR 보정, 가림막 hysteresis, 명령별 안전 동작 | 모드 우선순위, 빗물·습도·접근 판단, 패킷과 link timeout, 입력 추상화 (키보드·버튼 → 같은 event) |

```mermaid
flowchart LR
  subgraph MCU2["MCU2 · Ground Station (판단)"]
    R[빗물 AO/DO] --> SF[System FSM]
    H[DHT11 온습도] --> SF
    J[PC 키보드 · B1] --> SF
    U[HC-SR04] --> SF
    SF --> L[I2C LCD]
  end
  subgraph MCU1["MCU1 · Tracker (실행)"]
    LDR[LDR ×4] --> TF[Tracker FSM]
    T[LM35DT] --> TF
    TF --> SV[서보 ×3]
    TF --> D[RGB LED · FND]
  end
  SF -- "CMD: mode, jog (HC-06 M → HC-06 S)" --> TF
  TF -- "STAT: state, 각도, 온도, V" --> SF
```

## 4. Mode 표 (FSM)

MCU2의 System FSM이 시스템 모드를 정해 명령을 보내고, MCU1의 Tracker FSM이 그 명령과 자기 센서를 보고 실제 동작을 정합니다. 임계값(?)은 직접 정하고, 정해지면 이 표를 확정값으로 바꿉니다.

### 4-1. System FSM (MCU2)

| MODE | 하는 일 | 들어가는 조건 | 나가는 조건 |
| --- | --- | --- | --- |
| AUTO | MCU1에 자동 추적 명령, LCD에 각도·온도 표시 | 전원 후 기본, 다른 모드 해제 | 아래 조건 |
| MANUAL | 키보드 w/a/s/d를 JOG 명령(-1/0/+1)으로 송신 | m 키 | m 키 다시 → AUTO |
| RAIN_STOW | STOW 명령 송신, LCD 경고 | 빗물 DO falling(EXTI0), DO LOW, AO < 2000, 또는 예비 STOW (HUMID_HIGH이고 AO < ?: 젖기 시작) | AO > 3000이고 DO HIGH인 상태가 5 s 유지 → 이전 모드 |
| E_STOP | HOLD 명령 송신, LCD 경고 | HC-SR04 거리 < 15 cm 연속 2회, space 키, 또는 B1 | r 키 + 거리 > 25 cm + E_STOP에 1 s 이상 → AUTO |
| LINK_LOST | LCD에 링크 끊김 표시, HOLD 명령 계속 송신 | 상태 패킷 500 ms(5개 연속) 미수신 | 상태 패킷 연속 3개 수신 → 이전 모드 |

우선순위(확정): E_STOP > RAIN_STOW > LINK_LOST > MANUAL / AUTO. MCU2 임계값은 코드의 예시값이고, 실측 후 이 표를 고칩니다.

**고습 경고 (HUMID_HIGH, 12/12 추가):** DHT11 습도가 H_HIGH(? %)를 넘으면 모드는 그대로 두고 LCD에 HUMID_HIGH 경고만 띄웁니다. 이때 빗물 AO도 젖는 쪽(AO < ?, 2000~3000 사이)이면 비가 오기 전이라도 RAIN_STOW로 먼저 들어갑니다(예비 STOW). 해제는 습도 < H_LOW(? %)로 hysteresis를 둡니다.

### 4-2. Tracker FSM (MCU1)

| 상태 | 하는 일 | 나가는 조건 | RGB / FND |
| --- | --- | --- | --- |
| INIT/CALIB | 서보 중앙, 가림막 열기, LDR offset 측정 | calibration 완료 → SCAN | 흰색 / 0 |
| SCAN | 정해진 패턴으로 훑어 밝은 방향 찾기 | 밝기 합 > ? → TRACK | 노랑 / 1 |
| TRACK | 5장 규칙으로 추적 | 밝기 합 < ? → SCAN | 초록 / 2 |
| JOG | MCU2 JOG 명령(키보드)대로 Δ씩 이동 | AUTO 명령 → SCAN | 파랑 / 3 |
| HOLD | 서보 정지 | HOLD 해제 명령 → 이전 상태 | 빨강 / 4 |
| STOW_POS | tilt 90°로 세우고 정지 | STOW 해제 명령 → SCAN | 보라 / 5 |
| SHADE | SHADE 위치(pan 90°, tilt 90°)로 Δ씩 이동 → 도착(명령값 도달 + settle 시간) 후 가림막 닫기 → 유지. 하위 단계 SH_MOVE → SH_CLOSE → SH_HOLD → SH_OPEN. 가림막이 닫혀 있는 동안 pan/tilt 잠금(interlock). MCU1이 혼자 판단 | 온도 < ? °C (hysteresis) → 먼저 가림막 열기(SH_OPEN), 열린 뒤에 SCAN. 다른 명령으로 나갈 때도 먼저 열고 이동 | 청록 / 6 |

어느 상태에서든 명령 또는 링크 끊김이 오면 HOLD 또는 STOW_POS로 갑니다. 온도 > ? °C이면 어느 상태에서든 SHADE로 갑니다. 가림막은 본체 옆 고정 스탠드에 있어서 SHADE 위치에서만 덮을 수 있습니다(상세: code/MCU1_SHADE_Sequence.md). 색과 번호는 예시입니다.

## 5. 추적 규칙 (TRACK 상태)

추적은 PID 없이 "오차가 충분히 크면 정해진 각도만큼 움직이고, 작으면 멈춘다"는 규칙입니다. 구체적인 식과 값은 직접 정하도록 질문으로 남겨 두었습니다.

- 센서 배치: 2×2 사분면 UL, UR, LL, LR. 좌우 오차 = (왼쪽 합 − 오른쪽 합), 상하 오차 = (위 합 − 아래 합)에서 시작합니다.
- 기본 규칙: |오차| ≤ deadband이면 정지, 아니면 오차 부호 방향으로 Δ만큼 이동, 각도는 [θ_min, θ_max]로 제한.
- 생각해볼 것: 두 합으로 나눠 정규화(normalize)하면, 방이 밝아져도 같은 방향 오차가 같은 값이 될까요? 어두울 때는 어떻게 행동할까요?
- 생각해볼 것: Δ와 deadband는 어떤 관계여야 chattering이 없을까요? (힌트: Δ만큼 움직였을 때 오차가 얼마나 바뀌는지 먼저 측정)
- 생각해볼 것: 멈추는 임계값과 다시 움직이는 임계값을 다르게(hysteresis) 두면 무엇이 좋아질까요?
- 생각해볼 것: pan과 tilt를 매 주기 동시에 움직일까요, 번갈아 움직일까요?
- 서보는 20 ms마다 한 번 명령을 반영합니다. ADC는 더 빠르게 샘플링해 N개 평균(oversampling)하고, 규칙은 20 ms에 한 번 적용하는 방식도 가능합니다.

## 6. MCU Configuration과 핀 배정

ec*2 드라이버의 핀맵(ADC_pinmap, PWM_pinmap, ICAP_pinmap, I2C1_init)으로 충돌이 없는 것을 확인했습니다. 두 보드 모두 System Clock은 PLL 84 MHz, delay는 SysTick입니다. 배선은 8장의 회로도를 참고하세요.

### 6-1. MCU1 · Tracker

| Functions | Register | PORT_PIN | Configuration |
| --- | --- | --- | --- |
| LDR ×4 | ADC1 injected (JDR1~4) | PA0, PA1, PA4, PB0 | TIM2 TRGO trigger, JEOC 인터럽트. 채널마다 3.3 V – LDR – 노드 – 10 kΩ – GND 분압, 노드를 ADC로. CALIB에서 채널별 보정 |
| LM35DT | ADC1 regular | PC4 | 10 mV/°C, 5 V 전원, 출력은 3.3 V 이하 |
| pan / tilt / 가림막 서보 | TIM3 CH2 / CH1 / CH3 | PB5 / PB4 / PC8 | SG90, PWM 20 ms, 펄스폭 0.5~2.5 ms, 외부 5 V |
| RGB LED | GPIO output | PA6, PA7, PB10 | push-pull, 공통 양극 (COM → 3V3, 핀 LOW = 켜짐) |
| FND (1자리) | GPIO output | PB12~PB15, PC6, PC9, PC10, PC11 | 세그먼트 a~dp, 저항 8개. 공통 양극(common anode): COM → 3V3, 세그먼트 핀 LOW = 켜짐 (active-low) |
| B1 버튼 | EXTI13 | PC13 | falling edge, CALIB 재진입 |
| Bluetooth HC-06 | USART1 | TX PA9, RX PA10 | 9600 bps, 8N1, RX 인터럽트 |
| PC 로그 | USART2 | PA2, PA3 | 115200 bps (디버그용) |
| Timer interrupt | TIM5 | - | UI 100 ms |

패널 전압(PC1)은 태양광 패널이 없어 뺍니다. 상태 패킷의 V칸은 형식을 유지하려고 0을 보냅니다.

### 6-2. MCU2 · Ground Station

| Functions | Register | PORT_PIN | Configuration |
| --- | --- | --- | --- |
| 빗물 AO | ADC1 injected (JDR1) | PA4 | TIM3 tick(50 ms)마다 software start (JSWSTART) |
| 빗물 DO | EXTI0 | PB0 | pull-up, falling edge (젖으면 LOW) |
| 물리 E_STOP (B1) | EXTI13 (EXTI15_10) | PC13 | 보드의 외부 pull-up, falling edge, 200 ms debounce |
| 키보드 입력 + PC 로그 | USART2 | TX PA2, RX PA3 | 9600 bps, RX 인터럽트. w/a/s/d jog, m 모드, space E_STOP, r 해제 |
| DHT11 | GPIO (1-wire, ecDHT11) | PA1 | main loop에서 2.5 s(slow tick 10번)마다 읽기. 타이머 대신 SysTick VAL로 µs 측정. DATA pull-up 4.7~10 kΩ → 3V3 (모듈에 없으면) |
| HC-SR04 trig | TIM4 CH1 PWM | PB6 | 10 µs pulse / 50 ms (1 µs tick) |
| HC-SR04 echo | TIM1 CH1 ICAP | PA8 | rise → IC1, fall → IC2, 10 µs tick. TIM1_CC_IRQn은 직접 enable. echo 5 V → 분압 권장 |
| I2C LCD 1602 | I2C1 | SCL PB8, SDA PB9 | 주소 0x27, LCD_init / LCD_print |
| Bluetooth HC-06 | USART1 | TX PA9, RX PA10 | 9600 bps, 8N1, master (AT+ROLE=M), slave와 같은 PIN |
| 링크 LED | GPIO output | PA5 (LD2) | 연결 중 켜짐 |
| Timer interrupt | TIM3 | - | UI 50 ms, 5 tick마다 250 ms (FSM·LCD) |

조이스틱(PA0, PA1)과 버튼(PB4, PB5)은 부품이 없어 뺍니다. 비게 된 PA1은 DHT11이 씁니다.

## 7. 인터럽트, Flags, 통신 패킷

ISR은 flag만 세우고, FSM 전이는 main loop에서 flag를 보고 하는 구조를 권장합니다.

### 7-1. 인터럽트

| MCU | 인터럽트 | 주기 / 조건 | 하는 일 |
| --- | --- | --- | --- |
| MCU1 | ADC JEOC (TIM2 trigger) | ? ms | LDR 4값 저장, ADC_READY 세트 (추적 주기) |
| MCU1 | TIM5 UI | 100 ms | LM35 읽기, 상태 패킷 송신, link timeout 카운트 |
| MCU1 | USART1 RX | 바이트 수신 | 패킷 조립, CMD_RX 세트 |
| MCU1 | EXTI13 | B1 누름 | CALIB 요청 |
| MCU2 | TIM3 UI | 50 ms | tick_flag, 5번마다 slow_flag (250 ms) |
| MCU2 | TIM1 capture / update | echo edge / overflow | echo 폭 저장, echo_ready 세트 |
| MCU2 | EXTI0 / EXTI15_10 | 빗물 DO / B1 | flag_rain / flag_stop |
| MCU2 | USART1 RX | 바이트 수신 | ring buffer에 저장만 (패킷 해석은 main) |
| MCU2 | USART2 RX | 키 입력 | key_rx 저장, key_flag 세트 |
| MCU2 | SysTick | 1 ms | debounce, link timeout, 빗물 마름 타이머 |

DHT11은 인터럽트를 쓰지 않고 main loop에서 읽습니다. 읽는 동안 40 bit 구간(약 4~5 ms)은 ecDHT11이 `__disable_irq()`로 막기 때문에 USART1 수신 바이트가 밀려 overrun(ORE)이 날 수 있습니다. USART1 RX ISR에서 ORE를 처리(SR → DR 읽기)하고, 상태 패킷 1개 정도의 checksum 실패는 link timeout(5개 연속)에 걸리지 않습니다.

### 7-2. Flags

| MCU | Flag | 의미 |
| --- | --- | --- |
| MCU1 | ADC_READY | 새 LDR 샘플 준비됨 |
| MCU1 | DARK_FLAG | LDR 합 < ? (빛이 없음) |
| MCU1 | HOT_FLAG | 패널 온도 > ? °C (해제는 < ? °C) |
| MCU1 | CMD_RX | MCU2 명령 패킷 수신 완료 |
| MCU1, MCU2 | LINK_OK | 상대 패킷이 timeout 안에 도착 (MCU2: 500 ms, 복귀는 연속 3개) |
| MCU2 | flag_rain → rain_wet | 비 감지 event → 빗물 판정 (진입 빠르게, 해제는 5 s 마름) |
| MCU2 | HUMID_HIGH | DHT11 습도 > H_HIGH(? %), 해제는 < H_LOW(? %). LCD 경고, AO와 함께 예비 RAIN_STOW 조건 |
| MCU2 | OBST_FLAG | HC-SR04 거리 < 15 cm 연속 2회 (해제는 > 25 cm) |
| MCU2 | flag_mode, flag_stop, flag_release | m 키 / space 키·B1 / r 키 event |
| MCU2 | STAT_RX | MCU1 상태 패킷 수신 완료 (checksum OK) |

### 7-3. Bluetooth 패킷

형식은 [STX | ID | DATA | CHK]이고, 두 종류만 씁니다.

- MCU2 → MCU1 (명령, 50 ms, 6 B): [0x02 | 'C' | mode, jogX, jogY | CHK]. mode 0 AUTO, 1 JOG, 2 STOW, 3 HOLD. jogX/jogY는 int8 -1/0/+1.
- MCU1 → MCU2 (상태, 100 ms, 8 B): [0x02 | 'S' | state, pan, tilt, temp, V×10 | CHK]. 패널이 없어 V칸은 0으로 보냅니다(형식 유지).
- CHK는 ID부터 마지막 DATA까지 XOR. link timeout: MCU2는 상태 패킷이 500 ms(5개 연속) 안 오면 LINK_LOST, 연속 3개를 받으면 복귀. MCU1은 명령이 끊기면 HOLD.

### 7-4. HC-06 설정 절차 (12/03)

TA가 HC-05 구매를 거절해서 보유한 HC-06 2개를 씁니다. linvorV1.8 펌웨어는 `AT+ROLE=M`을 받아들여서(응답 `OK+ROLE:M`) master로 쓸 수 있습니다.

1. NUCLEO를 UART bridge로 씁니다: PC VCP(USART2) ↔ USART1(TX PA9, RX PA10) ↔ HC-06. 연결 전(LED 깜빡임) 상태에서 AT 명령을 보냅니다.
2. 두 모듈 모두 `AT+BAUD4`(9600 bps)로 맞춥니다.
3. 두 모듈 모두 같은 고유 PIN(`AT+PINxxxx`)으로 바꿉니다. 기본 PIN 1234를 그대로 두면 master가 다른 팀 모듈에 붙을 수 있습니다.
4. MCU2 모듈만 `AT+ROLE=M`으로 master로 바꿉니다(완료). MCU1 모듈은 slave 그대로 둡니다.
5. 두 모듈 전원을 켜고 master가 slave에 자동 연결되는지 LED로 확인합니다.

## 8. 회로와 배치

부품 부착 위치, 가림막 장착안, MCU 연결 블록도는 [Solar Tracker 배치안](https://github.com/chaeeunyu/EC-STM32F4-22200476/blob/main/ProjectDesign/Layout/Solar_Tracker_Layout.md)에 있습니다. 아래는 회로도 초안입니다(보고서 반영 여부는 미정).

![MCU1 Tracker 회로도](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/circuit/MCU1_Tracker_circuit.png)

![MCU2 Ground Station 회로도](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/circuit/MCU2_GroundStation_circuit.png)

SVG 원본: [MCU1](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/circuit/MCU1_Tracker_circuit.svg), [MCU2](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/circuit/MCU2_GroundStation_circuit.svg)

- 헤드(같이 움직임): 폼보드 판, LDR 4개(십자 칸막이), tilt 서보, LM35DT(판 뒷면). 가림막은 헤드에 달지 않습니다(헤드를 가볍게).
- 가림막 스탠드(본체 옆, 고정): 폼보드 30×30×110 사각 기둥에 가림막 SG90(축 높이 94, 축은 광원 쪽), 철사 팔(약 150 mm), ㄱ자 폼보드 가림막(앞판 V2 90×85 + 윗판 V3 90×45). 열림 = 서보 90°(팔 위, 판은 스탠드 바깥), 닫힘 = 헤드 쪽으로 90° 내려와 V2가 헤드 앞, V3가 헤드 위(8 mm 틈)를 덮음. 본체와 함께 공통 바닥판 S0(170×130)에 고정하고, SHADE 위치(pan 90°, tilt 90°)에서만 닫습니다. 배치·치수: hardware/foam_build/04_stand_layout.png.
- 베이스(고정): 폼보드 상자 + 무게추, pan 서보(혼이 위로), RGB LED, FND, MCU1 + 브레드보드 + HC-06.
- Ground Station(1~3 m 떨어진 별도 박스): 빗물 센서(윗면 25° 경사), DHT11(박스 옆면, 빗물 센서 근처 그늘), HC-SR04(추적기로 가는 길목을 향함), LCD, MCU2 + HC-06(master). MCU2는 USB로 PC에 연결해 키보드 터미널로 조작합니다.
- 케이블은 헤드 뒤로 묶어 내리고, pan은 0~180°로 제한해 꼬임을 막습니다.
- 전원: SG90 3개는 외부 5 V 2~3 A, MCU는 USB. GND는 MCU1과 서보 전원을 공통으로 묶습니다. 가림막 판(폼보드 ㄱ자)과 철사는 합쳐 약 6~7 g, 가림막 서보 토크는 약 0.05 kg·cm로 SG90 정격(약 1.8 kg·cm)의 3% 정도입니다.
- 회로도와 배치안 그림은 12/12에 6장 핀 표 기준으로 다시 그렸습니다(GL5537 ×4 + 10 kΩ 분압, RGB·FND 공통 양극, DHT11 PA1, B1·키보드 입력, 가림막 별도 스탠드). 12/03 그림은 프로젝트 파일 backup/circuit_layout_backup_20261212/에 있습니다.

## 9. 역할 분담과 일정

MCU 하나씩 맡아 병렬로 만들고, 패킷 형식(7-3)만 먼저 함께 정해 두면 나중에 합치기 쉽습니다. 부품은 12/2까지 주문해야 합니다.

| 날짜 | MCU1 · 파트너 (Tracker) | MCU2 · Chaeeun (Ground Station) | 마일스톤 |
| --- | --- | --- | --- |
| 11/30~12/2 | 부품 주문, ADC injected 4ch + TIM2 (가변저항으로), 서보 PWM | 부품 주문, 조이스틱 ADC, 버튼 EXTI, LCD | 각자 입출력 동작 |
| 12/3~12/5 | 키트 조립, 1축 → 2축 추적 규칙 | HC-06 master/slave 설정·페어링 (ROLE=M 완료), 패킷 송수신, link timeout | 2축 추적 + 무선 명령 |
| 12/6~12/8 | Tracker FSM 7상태, LM35 + 가림막, 패널 전압, FND/RGB | System FSM 5상태, 빗물 센서, HC-SR04 E_STOP | 두 FSM 완성 |
| 12/9~12/11 | 통합, 모든 모드 전이 시험 (함께) | (함께) | 데모 리허설 |
| 12/12~12/13 | 보고서, 발표 자료, 데모 영상 (함께) | (함께) | 12/14 발표 |

12/10 일정 조정(키트 배송 지연): 12/10 MCU2 단독 테스트(키보드, B1, 초음파, 빗물, LCD), 12/11 폼보드·글루건 구매 후 몸체 제작과 LDR 4개 회로·보정, 12/12 통합과 모든 모드 전이 시험, 12/13 보고서·영상.

부품이 오기 전에는 가변저항(조도 대신), LAB에서 쓴 SG90, UART 루프백(블루투스 대신)으로 코드를 먼저 확인합니다. 일정이 밀리면 SCAN 패턴과 패널 전압 표시는 단순하게 줄입니다.

### 데모 체크리스트 (pass/fail)

- [ ] 패널이 움직이는 광원을 따라감 (TRACK)
- [ ] 키보드(w/a/s/d)로 헤드가 움직임 (MANUAL / JOG)
- [ ] 빗물 센서에 물을 떨어뜨리면 tilt 90° (RAIN_STOW / STOW_POS)
- [ ] LM35를 손으로 데우면 가림막이 닫힘 (SHADE)
- [ ] 스테이션에 손을 가까이 하거나 space·B1을 누르면 정지, r로 해제 (E_STOP / HOLD)
- [ ] MCU2 전원을 끄면 추적기가 HOLD (LINK_LOST)
- [ ] DHT11에 입김을 불면 LCD에 HUMID_HIGH 경고, 그 상태에서 빗물 센서를 살짝 적시면 RAIN_STOW (예비 STOW)
- [ ] LCD에 모드, 각도, 온도, 습도, 링크 상태 표시

## 10. 생각해볼 질문

답이 정해지면 4장과 7장의 ? 칸을 채우면 됩니다.

1. LDR 분압 회로에서 고정 저항 R을 얼마로 고르면 관심 있는 밝기 근처에서 출력 전압 변화가 가장 커질까요? (아날로그 회로 수업 연결)
2. LM35는 10 mV/°C입니다. 12-bit ADC(3.3 V)에서 1 LSB는 몇 °C일까요? 과열 임계값을 45 °C로 두면 ADC 값은 얼마일까요?
3. (패널 제외로 해당 없음) 패널 Voc가 6 V라면 3.3 V ADC에 넣기 위한 분압비는? 부하 저항을 달고 재는 것과 개방 전압을 재는 것은 무엇이 다를까요?
4. Δ가 1°일 때와 5°일 때, 따라갈 수 있는 최대 각속도는 각각 얼마일까요? (Δ와 규칙 적용 주기로 계산)
5. 비가 와서 MCU2가 RAIN_STOW를 보냈는데 그 순간 링크가 끊기면 MCU1은 어떻게 해야 안전할까요?
6. System FSM의 우선순위를 E_STOP > RAIN_STOW로 둔 이유는? 비가 오는데 사람이 다가오면 어느 쪽이 더 위험할까요?
7. 가림막이 내려오면 CdS도 가려집니다. SHADE에서 나올 때 바로 TRACK이 아니라 SCAN으로 가는 이유는?
8. 버튼 채터링(bounce)은 EXTI에서 어떻게 막을까요? (SysTick 시간 비교 vs 하드웨어 RC)
