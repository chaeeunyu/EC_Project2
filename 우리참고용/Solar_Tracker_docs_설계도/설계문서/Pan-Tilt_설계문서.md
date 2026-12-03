# Pan-Tilt 추적 시스템 설계 문서

Nov 30, 2026 · @Chaeeun Yu

## 0. 개요

**최종 확정 (11/30):** MCU 2개가 Bluetooth로 연결된 2축 태양광 추적 시스템입니다. **MCU1 Tracker**가 LDR 4개로 빛을 따라 pan/tilt 서보를 움직이고, **MCU2 Ground Station**이 빗물·접근 감지와 사용자 입력으로 시스템 모드를 결정해 명령합니다. 제어는 PID 없이 deadband + 고정 Δ step + FSM(rule-based)으로 만들고, 두 MCU가 각자 FSM을 가진 계층형 FSM(hierarchical FSM) 구조입니다.

- 기구: 디바이스마트 WEKIT "\[우주 기술 키트\] 태양발전 편"을 그대로 쓰고(서보 2개), 가림막 서보와 센서를 직접 부착합니다. 스텝모터 개조는 하지 않습니다.
- 평가: 오차, 정착 시간 같은 성능 지표 대신 기능 데모(pass/fail)로 보여줍니다.
- 응용 분야: 태양광 패널 추적, 안테나/위성 지향(pointing), 카메라 짐벌, seeker의 LOS 추적.
- 발표 12/14, 팀 2명(MCU 1개 = 조원 1명 몫), 언어 C, EC 수업 드라이버(ec\*2.h) 사용.

## 1. 과제 요건 충족표

모든 필수 요건을 넘기고, 센서·액추에이터·MCU 수에서 가산점을 노립니다.

| 요건 (템플릿) | 기준 | 이 프로젝트 |
| --- | --- | --- |
| 센서 | 3개 이상, analog + digital 포함 | analog 9입력: LDR ×4, LM35DT, 패널 전압, 빗물 AO, 조이스틱 X/Y. digital 5입력: 빗물 DO, HC-SR04, 버튼 ×2, B1 |
| 액추에이터 | 2개 이상 | 서보 ×3 (pan, tilt, 가림막), RGB LED |
| 표시 | - | FND (MCU1), I2C LCD 1602 (MCU2) |
| 무선 통신 | 1개 이상 | Bluetooth HC-06 ×2: MCU2 master (AT+ROLE=M) ↔ MCU1 slave |
| Timer interrupt IRQ | 1개 이상 | MCU1 TIM5 UI, MCU2 TIM3 UI (+ ADC JEOC, TIM1 capture) |
| 모드 | 3개 이상 | System FSM 5개 + Tracker FSM 7개 |
| MCU | 많을수록 가산 | NUCLEO-F411RE ×2 |

## 2. Hardware 표

구매목록.xlsx 기준이고, 새로 사는 부품의 합계는 **46,480원**입니다(폼보드 제외). 가격이 비어 있는 것은 이미 보유한 부품입니다.

| Item | Model / Description | Qty | MCU | 가격 (원) |
| --- | --- | --- | --- | --- |
| MCU | NUCLEO-F411RE | 2 | 1, 2 | 보유 |
| 기구 키트 | WEKIT 태양발전 편 (MG90S ×2, 4채널 CdS, RGB LED, 태양광패널 ×2, MDF) | 1 | 1 | 30,000 |
| Analog sensor | LM35DT 온도 센서 (TO-220, 패널 뒷면) | 1 | 1 | 7,780 |
| Analog sensor | 패널 전압 (분압 저항) | 1 | 1 | 보유 |
| Analog + digital sensor | 빗물 감지 SZH-SSBH-022 (LM393, AO/DO) | 1 | 2 | 1,500 |
| Analog + digital sensor | 조이스틱 + 버튼 ELB070682 (X/Y, 버튼 2개) | 1 | 2 | 7,200 |
| Digital sensor | 초음파 HC-SR04 | 1 | 2 | 보유 |
| Actuator | 가림막 서보 SG90 + 폼보드 판 | 1 | 1 | 보유 / 폼보드 소액 |
| Display | FND 1자리 | 1 | 1 | 보유 |
| Display | I2C LCD 1602 | 1 | 2 | 보유 |
| Communication | HC-06 ×2 (MCU2 master / MCU1 slave) | 2 | 1, 2 | 보유 |
| Power | 서보용 5 V 2\~3 A (12 V 어댑터면 buck 컨버터), MCU2용 USB 보조배터리 | 1 | 1, 2 | 보유 확인 |

빠진 항목: 28BYJ-48 스텝모터, ULN2003, 원점 스위치, 턴테이블, 부저, PT0100, DHT11.

**Software:** VS Code + PlatformIO, CMSIS, EC 드라이버(ecGPIO2, ecTIM2, ecPWM2, ecADC2, ecCAP2, ecEXTI2, ecUART2, ecI2C2, ecSysTick2).

## 3. MCU 역할 분배

MCU 1개가 조원 1명의 몫으로 평가되므로, MCU1은 **실행(executor)**, MCU2는 판단(supervisor)을 맡아 반반으로 나눕니다. 실제 태양광 발전소에서 기상 관측 장치가 비를 감지해 추적기에 STOW를 명령하는 구조와 같습니다.

**담당 (12/03 확정):** MCU1 Tracker = 파트너, MCU2 Ground Station = Chaeeun.

|  | MCU1 · Tracker (실행) | MCU2 · Ground Station (판단) |
| --- | --- | --- |
| 위치 | 키트 옆 베이스 판 뒤 | 1\~3 m 떨어진 별도 박스 |
| analog 센서 | LDR ×4, LM35DT, 패널 전압 | 빗물 AO, 조이스틱 X/Y |
| digital 센서 | B1 버튼 (현장 재보정) | 빗물 DO, 버튼 ×2, HC-SR04 |
| 액추에이터 · 표시 | 서보 ×3, RGB LED, FND | I2C LCD, LD2 (링크 표시) |
| 주요 주변장치 | ADC injected + regular, TIM2 trigger, TIM3 PWM | ADC sequence, EXTI, I2C1, TIM1 ICAP, TIM4 PWM |
| FSM | Tracker FSM (7상태) | System FSM (5상태) |
| 통신 | HC-06 slave. 명령 실행, 상태 보고 | HC-06 master (AT+ROLE=M). 모드 결정, 명령 송신, 링크 감시 |
| 발표에서 설명할 핵심 | 추적 규칙, 가림막 hysteresis, 명령별 안전 동작 | 모드 우선순위, 빗물·접근 판단, 패킷과 link timeout |

## 4. Mode 표 (FSM)

MCU2의 System FSM이 시스템 모드를 정해 명령을 보내고, MCU1의 Tracker FSM이 그 명령과 자기 센서를 보고 실제 동작을 정합니다. 임계값(?)은 직접 정하고, 정해지면 이 표를 확정값으로 바꿉니다.

### 4-1. System FSM (MCU2)

| MODE | 하는 일 | 들어가는 조건 | 나가는 조건 |
| --- | --- | --- | --- |
| AUTO | MCU1에 자동 추적 명령, 상태를 LCD에 표시 | 전원 후 기본, 다른 모드 해제 | 아래 조건 |
| MANUAL | 조이스틱 값을 JOG 명령으로 송신 | MODE 버튼 | MODE 버튼 다시 → AUTO |
| RAIN\_STOW | STOW 명령 송신, LCD 경고 | 빗물 AO > ? 또는 DO 인터럽트 | ? 초 동안 마름 → 이전 모드 |
| E\_STOP | HOLD 명령 송신, LCD 경고 | HC-SR04 거리 < ? cm 또는 E\_STOP 버튼 | 거리 > ? cm가 ? 초 유지 + 버튼으로 해제 |
| LINK\_LOST | LCD에 링크 끊김 표시, 재연결 시도 | 상태 패킷이 ? ms 동안 안 옴 | 패킷 다시 수신 → 이전 모드 |

우선순위 초안: E\_STOP > RAIN\_STOW > LINK\_LOST > MANUAL > AUTO. 왜 이 순서여야 하는지는 10장 질문에서 직접 정합니다.

### 4-2. Tracker FSM (MCU1)

| 상태 | 하는 일 | 나가는 조건 | RGB / FND |
| --- | --- | --- | --- |
| INIT/CALIB | 서보 중앙, 가림막 열기, LDR offset 측정 | calibration 완료 → SCAN | 흰색 / 0 |
| SCAN | 정해진 패턴으로 훑어 밝은 방향 찾기 | 밝기 합 > ? → TRACK | 노랑 / 1 |
| TRACK | 5장 규칙으로 추적 | 밝기 합 < ? → SCAN | 초록 / 2 |
| JOG | 조이스틱 명령대로 Δ씩 이동 | AUTO 명령 → SCAN | 파랑 / 3 |
| HOLD | 서보 정지 | HOLD 해제 명령 → 이전 상태 | 빨강 / 4 |
| STOW\_POS | tilt 90°로 세우고 정지 | STOW 해제 명령 → SCAN | 보라 / 5 |
| SHADE | 가림막 닫기, 추적 멈춤 (MCU1이 혼자 판단) | 온도 < ? °C (hysteresis) → 가림막 열고 SCAN | 청록 / 6 |

어느 상태에서든 명령 또는 링크 끊김이 오면 HOLD 또는 STOW\_POS로 갑니다. 온도 > ? °C이면 어느 상태에서든 SHADE로 갑니다. 색과 번호는 예시입니다.

## 5. 추적 규칙 (TRACK 상태)

추적은 PID 없이 "오차가 충분히 크면 정해진 각도만큼 움직이고, 작으면 멈춘다"는 규칙입니다. 구체적인 식과 값은 직접 정하도록 질문으로 남겨 두었습니다.

- 센서 배치: 2×2 사분면 UL, UR, LL, LR. 좌우 오차 = (왼쪽 합 − 오른쪽 합), 상하 오차 = (위 합 − 아래 합)에서 시작합니다.
- 기본 규칙: |오차| ≤ deadband이면 정지, 아니면 오차 부호 방향으로 Δ만큼 이동, 각도는 \[θ\_min, θ\_max\]로 제한.
- 생각해볼 것: 두 합으로 나눠 정규화(normalize)하면, 방이 밝아져도 같은 방향 오차가 같은 값이 될까요? 어두울 때는 어떻게 행동할까요?
- 생각해볼 것: Δ와 deadband는 어떤 관계여야 chattering이 없을까요? (힌트: Δ만큼 움직였을 때 오차가 얼마나 바뀌는지 먼저 측정)
- 생각해볼 것: 멈추는 임계값과 다시 움직이는 임계값을 다르게(hysteresis) 두면 무엇이 좋아질까요?
- 생각해볼 것: pan과 tilt를 매 주기 동시에 움직일까요, 번갈아 움직일까요?
- 서보는 20 ms마다 한 번 명령을 반영합니다. ADC는 더 빠르게 샘플링해 N개 평균(oversampling)하고, 규칙은 20 ms에 한 번 적용하는 방식도 가능합니다.

## 6. MCU Configuration과 핀 배정

ec\*2 드라이버의 핀맵(ADC\_pinmap, PWM\_pinmap, ICAP\_pinmap, I2C1\_init)으로 충돌이 없는 것을 확인했습니다. 두 보드 모두 System Clock은 PLL 84 MHz, delay는 SysTick입니다.

### 6-1. MCU1 · Tracker

| Functions | Register | PORT\_PIN | Configuration |
| --- | --- | --- | --- |
| LDR ×4 | ADC1 injected (JDR1\~4) | PA0, PA1, PA4, PB0 | TIM2 TRGO trigger, JEOC 인터럽트, 모듈 VCC 3.3 V |
| 패널 전압 | ADC1 regular | PC1 | 분압 필수 (Voc 측정 후 비율 결정) |
| LM35DT | ADC1 regular | PC4 | 10 mV/°C, 5 V 전원, 출력은 3.3 V 이하 |
| pan / tilt / 가림막 서보 | TIM3 CH2 / CH1 / CH3 | PB5 / PB4 / PC8 | PWM 20 ms, 펄스폭 0.5\~2.5 ms, 외부 5 V |
| RGB LED | GPIO output | PA6, PA7, PB10 | push-pull, 공통 양극/음극 확인 |
| FND (1자리) | GPIO output | PB12\~PB15, PC6, PC9, PC10, PC11 | 세그먼트 a\~dp, 저항 8개 |
| B1 버튼 | EXTI13 | PC13 | falling edge, CALIB 재진입 |
| Bluetooth HC-06 | USART1 | TX PA9, RX PA10 | 9600 bps, 8N1, RX 인터럽트 |
| PC 로그 | USART2 | PA2, PA3 | 115200 bps (디버그용) |
| Timer interrupt | TIM5 | - | UI 100 ms |

### 6-2. MCU2 · Ground Station

| Functions | Register | PORT\_PIN | Configuration |
| --- | --- | --- | --- |
| 조이스틱 X / Y, 빗물 AO | ADC1 regular sequence | PA0, PA1, PA4 | TIM3 ISR에서 읽기 |
| 빗물 DO | EXTI0 | PB0 | falling edge (모듈 출력 확인 후 결정) |
| MODE / E\_STOP 버튼 | EXTI4, EXTI9\_5 | PB4, PB5 | pull-up, falling edge |
| HC-SR04 trig | TIM4 CH1 PWM | PB6 | 10 µs pulse / 50 ms |
| HC-SR04 echo | TIM1 CH1 ICAP | PA8 | both edge, echo 5 V → 분압 권장 |
| I2C LCD 1602 | I2C1 | SCL PB8, SDA PB9 | 주소 0x27, LCD\_init / LCD\_print |
| Bluetooth HC-06 | USART1 | TX PA9, RX PA10 | 9600 bps, 8N1, master (AT+ROLE=M), slave와 같은 PIN |
| 링크 LED | GPIO output | PA5 (LD2) | 연결 중 켜짐 |
| Timer interrupt | TIM3 | - | UI 50 ms |

## 7. 인터럽트, Flags, 통신 패킷

ISR은 flag만 세우고, FSM 전이는 main loop에서 flag를 보고 하는 구조를 권장합니다.

### 7-1. 인터럽트

| MCU | 인터럽트 | 주기 / 조건 | 하는 일 |
| --- | --- | --- | --- |
| MCU1 | ADC JEOC (TIM2 trigger) | ? ms | LDR 4값 저장, ADC\_READY 세트 (추적 주기) |
| MCU1 | TIM5 UI | 100 ms | LM35·패널 전압 읽기, 상태 패킷 송신, link timeout 카운트 |
| MCU1 | USART1 RX | 바이트 수신 | 패킷 조립, CMD\_RX 세트 |
| MCU1 | EXTI13 | B1 누름 | CALIB 요청 |
| MCU2 | TIM3 UI | 50 ms | 조이스틱·빗물 AO 읽기, 명령 패킷 송신 |
| MCU2 | TIM1 capture | echo edge | 거리 계산, OBST\_FLAG |
| MCU2 | EXTI0 / 4 / 9\_5 | 빗물 DO, 버튼 | RAIN\_FLAG, BTN\_MODE, BTN\_ESTOP |
| MCU2 | USART1 RX | 바이트 수신 | 상태 패킷 조립, STAT\_RX 세트 |
| MCU2 | SysTick | 1 ms | LCD 갱신 주기, link timeout |

### 7-2. Flags

| MCU | Flag | 의미 |
| --- | --- | --- |
| MCU1 | ADC\_READY | 새 LDR 샘플 준비됨 |
| MCU1 | DARK\_FLAG | LDR 합 < ? (빛이 없음) |
| MCU1 | HOT\_FLAG | 패널 온도 > ? °C (해제는 < ? °C) |
| MCU1 | CMD\_RX | MCU2 명령 패킷 수신 완료 |
| MCU1, MCU2 | LINK\_OK | 상대 패킷이 timeout 안에 도착 |
| MCU2 | RAIN\_FLAG | 비 감지 |
| MCU2 | OBST\_FLAG | HC-SR04 거리 < ? cm |
| MCU2 | BTN\_MODE, BTN\_ESTOP | 버튼 눌림 (debounce 필요) |
| MCU2 | STAT\_RX | MCU1 상태 패킷 수신 완료 |

### 7-3. Bluetooth 패킷

형식은 \[STX | ID | DATA | CHK\]이고, 두 종류만 씁니다.

- MCU2 → MCU1 (명령, 50 ms): \[STX | CMD | mode, jogX, jogY | CHK\]
- MCU1 → MCU2 (상태, 100 ms): \[STX | STAT | state, pan, tilt, temp, V | CHK\]
- link timeout: 상대 패킷이 ? ms 동안 안 오면 LINK\_OK = 0. MCU1은 HOLD, MCU2는 LINK\_LOST.

### 7-4. HC-06 설정 절차 (12/03)

TA가 HC-05 구매를 거절해서 보유한 HC-06 2개를 씁니다. linvorV1.8 펌웨어는 `AT+ROLE=M`을 받아들여서(응답 `OK+ROLE:M`) master로 쓸 수 있습니다.

1. NUCLEO를 UART bridge로 씁니다: PC VCP(USART2) ↔ USART1(TX PA9, RX PA10) ↔ HC-06. 연결 전(LED 깜빡임) 상태에서 AT 명령을 보냅니다.
2. 두 모듈 모두 `AT+BAUD4`(9600 bps)로 맞춥니다.
3. 두 모듈 모두 같은 고유 PIN(`AT+PINxxxx`)으로 바꿉니다. 기본 PIN 1234를 그대로 두면 master가 다른 팀 모듈에 붙을 수 있습니다.
4. MCU2 모듈만 `AT+ROLE=M`으로 master로 바꿉니다(완료). MCU1 모듈은 slave 그대로 둡니다.
5. 두 모듈 전원을 켜고 master가 slave에 자동 연결되는지 LED로 확인합니다.

## 8. 회로와 배치

부품 부착 위치, 가림막 장착안, MCU 연결 블록도는 [Solar Tracker 배치안](https://claude.ai/artifact/C8mMXthZGAZEF5MtHDoRi2)에 있습니다. 보고서용 Circuit Diagram은 손그림 없이 툴(예: Fritzing, draw.io)로 다시 그려야 합니다.

- 헤드(패널과 같이 움직임): 4채널 CdS, tilt 서보, 가림막 SG90(헤드 윗변 visor, 폼보드 판), LM35DT(패널 뒷면).
- 베이스(고정): pan 서보(박스 안), RGB LED, FND, MCU1 + 브레드보드 + HC-06, 패널 전압 분압 회로.
- Ground Station(1\~3 m 떨어진 별도 박스): 빗물 센서(윗면 25° 경사), HC-SR04(추적기로 가는 길목을 향함), 조이스틱, LCD, MCU2 + HC-06(master).
- 케이블은 기둥 가운데 구멍으로 내리고, pan은 0\~180°로 제한해 꼬임을 막습니다.
- 전원: 서보 3개는 외부 5 V 2\~3 A, MCU는 USB. GND는 MCU1과 서보 전원을 공통으로 묶습니다. 가림판은 15 g 이하로 가볍게 만듭니다.

## 9. 역할 분담과 일정

MCU 하나씩 맡아 병렬로 만들고, 패킷 형식(7-3)만 먼저 함께 정해 두면 나중에 합치기 쉽습니다. 부품은 12/2까지 주문해야 합니다.

| 날짜 | MCU1 · 파트너 (Tracker) | MCU2 · Chaeeun (Ground Station) | 마일스톤 |
| --- | --- | --- | --- |
| 11/30\~12/2 | 부품 주문, ADC injected 4ch + TIM2 (가변저항으로), 서보 PWM | 부품 주문, 조이스틱 ADC, 버튼 EXTI, LCD | 각자 입출력 동작 |
| 12/3\~12/5 | 키트 조립, 1축 → 2축 추적 규칙 | HC-06 master/slave 설정·페어링 (ROLE=M 완료), 패킷 송수신, link timeout | 2축 추적 + 무선 명령 |
| 12/6\~12/8 | Tracker FSM 7상태, LM35 + 가림막, 패널 전압, FND/RGB | System FSM 5상태, 빗물 센서, HC-SR04 E\_STOP | 두 FSM 완성 |
| 12/9\~12/11 | 통합, 모든 모드 전이 시험 (함께) | (함께) | 데모 리허설 |
| 12/12\~12/13 | 보고서, 발표 자료, 데모 영상 (함께) | (함께) | 12/14 발표 |

부품이 오기 전에는 가변저항(조도 대신), LAB에서 쓴 SG90, UART 루프백(블루투스 대신)으로 코드를 먼저 확인합니다. 일정이 밀리면 SCAN 패턴과 패널 전압 표시는 단순하게 줄입니다.

### 데모 체크리스트 (pass/fail)

- [ ] 패널이 움직이는 광원을 따라감 (TRACK)
- [ ] 조이스틱으로 패널이 움직임 (MANUAL / JOG)
- [ ] 빗물 센서에 물을 떨어뜨리면 tilt 90° (RAIN\_STOW / STOW\_POS)
- [ ] LM35를 손으로 데우면 가림막이 닫힘 (SHADE)
- [ ] 스테이션에 손을 가까이 하면 정지 (E\_STOP / HOLD)
- [ ] MCU2 전원을 끄면 추적기가 HOLD (LINK\_LOST)
- [ ] LCD에 모드, 각도, 온도, 패널 전압 표시

## 10. 생각해볼 질문

답이 정해지면 4장과 7장의 ? 칸을 채우면 됩니다.

1. LDR 분압 회로에서 고정 저항 R을 얼마로 고르면 관심 있는 밝기 근처에서 출력 전압 변화가 가장 커질까요? (아날로그 회로 수업 연결)
2. LM35는 10 mV/°C입니다. 12-bit ADC(3.3 V)에서 1 LSB는 몇 °C일까요? 과열 임계값을 45 °C로 두면 ADC 값은 얼마일까요?
3. 패널 Voc가 6 V라면 3.3 V ADC에 넣기 위한 분압비는? 부하 저항을 달고 재는 것과 개방 전압을 재는 것은 무엇이 다를까요?
4. Δ가 1°일 때와 5°일 때, 따라갈 수 있는 최대 각속도는 각각 얼마일까요? (Δ와 규칙 적용 주기로 계산)
5. 비가 와서 MCU2가 RAIN\_STOW를 보냈는데 그 순간 링크가 끊기면 MCU1은 어떻게 해야 안전할까요?
6. System FSM의 우선순위를 E\_STOP > RAIN\_STOW로 둔 이유는? 비가 오는데 사람이 다가오면 어느 쪽이 더 위험할까요?
7. 가림막이 내려오면 CdS도 가려집니다. SHADE에서 나올 때 바로 TRACK이 아니라 SCAN으로 가는 이유는?
8. 버튼 채터링(bounce)은 EXTI에서 어떻게 막을까요? (SysTick 시간 비교 vs 하드웨어 RC)
