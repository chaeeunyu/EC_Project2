# Solar Tracker 배치안

> 원본: Artifact "Solar Tracker 배치안" v4 (2026-12-12, 폼보드 버전). 그림은 [`Layout/img/`](https://github.com/chaeeunyu/EC-STM32F4-22200476/tree/main/ProjectDesign/Layout/img) 폴더에 SVG(텍스트라 직접/AI로 수정 가능)와 PNG로 들어 있습니다. 그림 생성 스크립트는 프로젝트 파일 `circuit/_src/` (front.py, block.py)에 있습니다. 12/03 버전은 `backup/circuit_layout_backup_20261212/`에 있습니다.

키트 없이 폼보드로 만든 몸체 위에 부품을 어디에 붙이고, MCU 2개를 어디에 둘지 정리한 문서입니다. 핀 번호와 FSM은 [설계 문서](https://github.com/chaeeunyu/EC-STM32F4-22200476/blob/main/ProjectDesign/DesignDoc/Pan-Tilt_DesignDoc.md)가 기준이고, 몸체 치수와 조립 순서는 프로젝트 파일 `hardware/foam_build/Assembly_Manual.pdf`(0~12단계)에 있습니다.

**12/12 바뀐 점:** WEKIT 키트(MG90S, 4채널 CdS 모듈, 태양광 패널) → SG90 ×3 + 낱개 GL5537 ×4 + 폼보드 몸체. 패널 전압 측정 삭제. 조이스틱·버튼 → PC 키보드(USART2) + 보드 B1. 가림막은 헤드가 아니라 **본체 옆 별도 스탠드**. RGB LED 10Φ와 FND 1자리는 둘 다 공통 양극(common anode, 핀 LOW = 켜짐). DHT11(온습도)을 MCU2 PA1에 추가.

**12/13 바뀐 점:** DHT11을 MCU1 PC4로 옮기고 LM35DT는 뺌(온도는 DHT11로 SHADE 판단, 30 °C / 27 °C). MCU2 고습 경고 HUMID_HIGH 삭제. 그림(정면도, 블록도, 회로도)은 아직 옛 배치입니다.

## 1. 부품 위치 (정면도, front view)

원칙은 그대로입니다. 헤드와 같이 움직여야 하는 것(LDR)만 헤드에 올리고, 나머지는 움직이지 않는 베이스나 스탠드에 둡니다. 헤드에서 내려가는 선은 LDR 5가닥뿐입니다(12/13 LM35 삭제).

![폼보드 몸체 정면도와 부품 위치](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/Layout/img/front_view.svg)

PNG: [front_view.png](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/Layout/img/front_view.png)

색은 조립 매뉴얼과 같습니다: 베이스(주황), 회전판(노랑), 타워(초록), 헤드판(하늘), 칸막이(보라), 가림막 판(분홍), 스탠드·바닥판(회색), 서보(남색). 점선 = 헤드 뒤에 있어서 앞에서 안 보이는 부품.

## 2. 가림막: 본체 옆 별도 스탠드 (12/12 확정)

- 가림막 서보(SG90, PC8 · TIM3_CH3)를 헤드에서 떼어 본체 오른쪽 스탠드(30×30×110, 축 높이 94)에 답니다. 헤드가 가벼워져서 tilt 서보 부하(load)가 줄어듭니다.
- 철사 팔(약 150 mm) 끝에 ㄱ자 폼보드 가림막(앞판 V2 90×85 + 윗판 V3 90×45)을 붙입니다.
- 열림(평소) = 서보 90°, 팔이 위, 판은 스탠드 바깥 공중. 닫힘 = 헤드 쪽으로 90° 내려와 V2가 헤드 앞(칸막이 끝보다 15 mm 앞), V3가 헤드 위(8 mm 틈)를 덮음.
- 본체와 스탠드는 공통 바닥판 S0(170×130)에 같이 붙여 상대 위치를 고정합니다. 스탠드는 헤드가 도는 원(반경 ≈ 61) 밖이라 TRACK 중에 부딪히지 않습니다.
- 가림막이 따라다니지 않으므로 **SHADE 위치(pan 90°, tilt 90°)에서만** 닫을 수 있습니다. 그래서 SHADE는 SH_MOVE → SH_CLOSE → SH_HOLD → SH_OPEN 하위 단계로 나누고, 닫혀 있는 동안 pan/tilt를 잠급니다(interlock). 자세한 순서는 `code/MCU1_SHADE_Sequence.md`.

**생각해볼 것:** 가림막이 닫히면 CdS도 가려집니다. SH_HOLD에서 LDR 평균이 실제로 떨어졌는지 보면 "가림막이 정말 닫혔는지"를 센서로 확인할 수 있을까요?

## 3. MCU 역할 반반 나누기 (확정)

MCU 하나가 조원 한 명의 몫으로 평가되므로, MCU1은 "실행(executor)", MCU2는 "판단(supervisor)"을 맡습니다. MCU2는 1~3 m 떨어진 지상 관제 스테이션(ground station)입니다. 두 MCU가 각자 FSM을 갖는 계층형 FSM(hierarchical FSM)입니다.

|  | MCU1 · Tracker (실행, 파트너) | MCU2 · Ground Station (판단, Chaeeun) |
| --- | --- | --- |
| 위치 | 폼보드 몸체 옆 (MCU1 + 브레드보드 + HC-06) | 1~3 m 떨어진 별도 박스, PC에 USB 연결 |
| analog 센서 | LDR(GL5537) ×4 | 빗물 AO |
| digital 센서 · 입력 | DHT11 (1-wire, 온도), B1 버튼 (현장 재보정 CALIB) | 빗물 DO, HC-SR04 (접근 감지), B1 (물리 E_STOP), PC 키보드 (USART2) |
| 액추에이터 · 표시 | SG90 ×3 (pan, tilt, 가림막), RGB LED, FND | I2C LCD, LD2 (링크 상태) |
| 주요 주변장치 | ADC injected, TIM2 trigger, TIM3 PWM, GPIO (DHT11 1-wire), EXTI13 | ADC injected (SW start), EXTI0/13, I2C1, TIM1 ICAP, TIM4 PWM, USART2 |
| 타이머 인터럽트 | TIM5 UI 100 ms (+ ADC JEOC) | TIM3 UI 50 ms (+ TIM1 capture, SysTick) |
| FSM | Tracker FSM: INIT/CALIB, SCAN, TRACK, JOG, HOLD, STOW_POS, SHADE | System FSM: AUTO, MANUAL, RAIN_STOW, E_STOP, LINK_LOST |
| 통신 | HC-06 slave. 명령 실행, 상태 보고 | HC-06 master (AT+ROLE=M). 모드 결정, 명령 송신, 링크 감시 |
| 온도 | DHT11 (PC4, GPIO 1-wire, ecDHT11). ≥ 30 °C → SHADE, ≤ 27 °C 해제 | - |

![MCU1과 MCU2 블록도](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/Layout/img/mcu_block.svg)

PNG: [mcu_block.png](https://raw.githubusercontent.com/chaeeunyu/EC-STM32F4-22200476/main/ProjectDesign/Layout/img/mcu_block.png)

같은 블록도를 Mermaid로 쓴 버전입니다.

```mermaid
flowchart LR
  subgraph MCU1["MCU1 · Tracker (실행)"]
    LDR["LDR GL5537 ×4"] -->|ADC injected| TF[Tracker FSM]
    T["DHT11"] -->|GPIO 1-wire| TF
    B1a["B1"] -->|EXTI13| TF
    TF -->|TIM3 PWM| SV["SG90 ×3"]
    TF -->|GPIO| D["RGB LED · FND"]
  end
  subgraph MCU2["MCU2 · Ground Station (판단)"]
    R["빗물 AO/DO"] -->|ADC · EXTI0| SF[System FSM]
    K["PC 키보드"] -->|USART2| SF
    B1b["B1 (E_STOP)"] -->|EXTI13| SF
    U["HC-SR04"] -->|TIM4 PWM · TIM1 ICAP| SF
    SF -->|I2C1| L["LCD 1602"]
  end
  SF -- "명령: mode, jogX, jogY (HC-06 M → S)" --> TF
  TF -- "상태: state, pan, tilt, temp" --> SF
```

전원: 서보 3개는 외부 5 V 2~3 A(GND 공통), MCU1은 USB, MCU2는 PC USB(키보드 터미널 겸용).

## 4. 부품별 위치 요약

| 부품 | MCU | 붙이는 곳 | 이유 |
| --- | --- | --- | --- |
| GL5537 ×4 + 십자 칸막이 | MCU1 | 헤드판 70×70 앞면 (UL/UR/LL/LR) | 헤드와 같은 방향을 봐야 오차가 의미 있음 |
| 10 kΩ ×4 (분압) | MCU1 | 브레드보드 | 헤드를 가볍게, 고치기 쉽게 |
| DHT11 (PC4) | MCU1 | 베이스 옆면 (헤드 근처, 그늘) | 주변 온도. ≥ 30 °C면 SHADE |
| tilt 서보 SG90 | MCU1 | 타워 오른쪽 판 | 헤드를 위아래로 |
| pan 서보 SG90 | MCU1 | 베이스 윗판, 혼이 위 | 몸 전체를 좌우로 |
| 가림막 서보 SG90 + ㄱ자 판 | MCU1 | 본체 옆 스탠드 (S0 위) | 헤드를 가볍게, SHADE 위치에서만 덮음 |
| RGB LED 10Φ, FND 1자리 | MCU1 | 베이스 앞면 | 추적기 상태 색, Tracker FSM 상태 번호 |
| HC-06 (slave) | MCU1 | MCU1 브레드보드 | MCU2와 같은 PIN |
| 빗물 센서 SZH-SSBH-022 | MCU2 | 스테이션 박스 윗면, 25° 경사 | 기상 관측 역할, 물이 흘러 다시 마름 |
| HC-SR04 | MCU2 | 스테이션 박스 앞면, 추적기로 가는 길목 | 사람이 다가오면 E_STOP |
| I2C LCD 1602 | MCU2 | 스테이션 박스 윗면 | 시스템 모드, 각도, 온도, 링크 상태 |
| HC-06 (master) | MCU2 | MCU2 브레드보드 | AT+ROLE=M, 같은 PIN의 slave에 자동 연결 |
| PC 키보드 | MCU2 | ST-LINK USB (USART2) | 수동 조작, 모드, E_STOP, 해제 |

## 5. 확인이 필요한 것

- DHT11 (12/13 MCU1 PC4로 이동): FSM 역할은 SHADE 온도 판단(30 / 27 °C). 고습 경고 HUMID_HIGH는 삭제. 모듈에 DATA pull-up이 있는지 확인(없으면 4.7~10 kΩ → 3V3).
- 그림 다시 그리기: 정면도(LM35 삭제), 블록도·회로도(DHT11 MCU2 PA1 → MCU1 PC4).
