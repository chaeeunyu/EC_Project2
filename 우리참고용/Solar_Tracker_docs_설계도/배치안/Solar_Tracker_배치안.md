# Solar Tracker 배치안

> 원본: Artifact "Solar Tracker 배치안" v3 (2026-11-30). 그림은 `img/` 폴더에 SVG(텍스트라 직접/AI로 수정 가능)와 PNG로 들어 있습니다. SVG를 고친 뒤 PNG가 필요하면 브라우저로 열어 캡처하거나 변환 도구를 쓰세요.

WEKIT 태양발전 키트 위에 추가 부품을 어디에 붙이고, MCU 2개를 어디에 둘지 정리한 문서입니다. 두 MCU 역할 분배(실행 / 판단)는 확정이고, HC-SR04는 MCU2로 옮기고 DHT11과 부저는 뺐습니다. 핀 번호는 설계 문서(`../설계문서/`)에서 확정합니다.

## 1. 키트 위 부품 위치 (정면도, front view)

원칙은 하나입니다. 패널과 같이 움직여야 하는 것만 헤드에 올리고, 나머지는 움직이지 않는 베이스(fixed base)에 둡니다. 헤드에 올라가는 선이 적을수록 pan 회전 시 케이블 꼬임과 서보 부하(load)가 줄어듭니다.

![키트 정면도와 부품 위치](img/front_view.svg)

PNG: [img/front_view.png](img/front_view.png)

범례: 나무색 = 키트 기구, 남색 = 태양광 패널, 빨강 = 직접 붙이는 부품, 보라 = 헤드에서 베이스로 내려가는 케이블.

## 2. 가림막 서보를 어디에 달까

핵심은 패널이 어디를 보든 가림막이 패널 앞을 덮을 수 있어야 한다는 점입니다. 고정된 기둥이나 베이스에 달면 패널이 돌아간 뒤에는 덮을 수 없으므로, 헤드에 달아서 패널과 같이 움직이게 합니다.

### A안 (확정): 헤드 윗변 "차양(visor)"

- 세 번째 서보(SG90, LAB 보유품)를 CdS 모듈 뒤, 헤드 윗변에 글루건이나 볼트로 고정합니다.
- 서보 혼에 폼보드를 잘라 만든 가림판(양쪽 패널 폭 정도)을 붙입니다. 평소에는 뒤로 젖혀 두고(0°), 과열되면 앞으로 내려 패널 면을 덮습니다(약 150~180°).
- 장점: 패널 방향과 상관없이 항상 덮을 수 있고, 서보 1개로 끝납니다.
- 주의: tilt 서보가 가림막 무게까지 들어야 하므로 판은 15 g 이하로 가볍게 만듭니다. 판이 내려오면 CdS도 가려집니다.

### B안 (채택 안 함): 패널마다 작은 덮개 2개

- 양쪽 패널 바깥 끝에 서보를 하나씩 달아 덮개를 접었다 폅니다.
- 액추에이터가 4개로 늘어 가산점에는 유리합니다.
- 단점: 패널 끝에 무게가 실려서 pan 관성(inertia)과 tilt 부하가 커지고, 선과 PWM 채널도 하나 더 필요합니다.

**생각해볼 것:** A안에서 가림막이 내려와 CdS까지 가려지면, 그동안 LDR 값으로 추적을 계속하면 어떻게 될까요? SHADE 상태에서 어떤 센서를 무시하고, 어떤 조건(온도 하한, hysteresis)으로 다시 추적으로 돌아갈지 정하면 그게 그대로 FSM 전이 조건이 됩니다.

## 3. MCU 역할 반반 나누기 (확정)

MCU 하나가 조원 한 명의 몫으로 평가되므로, MCU1은 "실행(executor)", MCU2는 "판단(supervisor)"을 맡도록 나눴습니다. MCU2는 단순 리모컨이 아니라 1~3 m 떨어진 지상 관제 스테이션(ground station)입니다. 실제 태양광 발전소도 기상 관측 장치(weather station)가 비를 감지해 추적기 전체에 STOW 명령을 내리는 구조라서, 응용 스토리와도 맞습니다.

두 MCU가 각자 자기 FSM을 갖습니다. MCU2의 System FSM이 시스템 모드를 정해 명령을 보내고, MCU1의 Tracker FSM이 그 명령과 자기 센서를 보고 실제 동작을 정합니다(계층형 FSM, hierarchical FSM).

|  | MCU1 · Tracker (실행) | MCU2 · Ground Station (판단) |
| --- | --- | --- |
| 위치 | 키트 옆 베이스 판 뒤 | 1~3 m 떨어진 별도 박스 (책상 위) |
| analog 센서 | LDR ×4, LM35DT (패널 온도), 패널 전압 | 빗물 AO, 조이스틱 X/Y |
| digital 센서 | B1 버튼 (현장 재보정 CALIB) | 빗물 DO, 버튼 ×2, HC-SR04 (작업 구역 접근 감지) |
| 액추에이터 · 표시 | 서보 ×3 (pan, tilt, 가림막), RGB LED, FND | I2C LCD, LD2 (링크 상태) |
| 주요 주변장치 | ADC injected + regular, TIM2 trigger, TIM3 PWM, GPIO | ADC sequence, EXTI, I2C1, TIM1 ICAP, TIM4 PWM, GPIO |
| 인터럽트 | ADC JEOC (추적 주기), TIM5 UI 100 ms, USART1 RX | EXTI ×3, TIM3 UI 50 ms, TIM1 capture, USART1 RX, SysTick |
| FSM | Tracker FSM: INIT/CALIB, SCAN, TRACK, JOG, HOLD, STOW_POS, SHADE | System FSM: AUTO, MANUAL, RAIN_STOW, E_STOP, LINK_LOST |
| 통신 역할 | HC-06 slave. 명령을 받아 실행하고, 각도·온도·패널 전압을 상태 패킷으로 보고 | HC-05 master. 모드를 결정해 명령을 보내고, 상태를 LCD에 표시, 링크 감시 |
| 본인이 설명할 핵심 | deadband + Δ 추적 규칙, 과열 시 가림막 hysteresis, 명령별 안전 동작 | 모드 결정 규칙(우선순위), 빗물·접근 판단, 패킷 프로토콜과 link timeout |

![MCU1과 MCU2 블록도](img/mcu_block.svg)

PNG: [img/mcu_block.png](img/mcu_block.png)

같은 블록도를 Mermaid로 쓴 버전입니다(GitHub, Notion, VS Code 등에서 그림으로 보이고, 텍스트라 고치기 쉽습니다).

```mermaid
flowchart LR
  subgraph MCU1["MCU1 · Tracker (실행)"]
    LDR["LDR ×4"] -->|ADC injected| TF[Tracker FSM]
    T["LM35DT · 패널 전압"] -->|ADC regular| TF
    TF -->|TIM3 PWM| SV["서보 ×3"]
    TF -->|GPIO| D["RGB LED · FND"]
  end
  subgraph MCU2["MCU2 · Ground Station (판단)"]
    R["빗물 AO/DO"] -->|ADC · EXTI| SF[System FSM]
    J["조이스틱 · 버튼 ×2"] -->|ADC · EXTI| SF
    U["HC-SR04"] -->|TIM1 ICAP| SF
    SF -->|I2C1| L["LCD 1602"]
  end
  SF -- "명령: MODE, JOG (HC-05 → HC-06)" --> TF
  TF -- "상태: 각도, 온도, V" --> SF
```

전원: 서보는 5 V 2~3 A 외부 전원(GND 공통), MCU2는 USB 보조배터리.

## 4. 부품별 위치 요약

| 부품 | MCU | 붙이는 곳 | 이유 |
| --- | --- | --- | --- |
| 4채널 CdS (키트) | MCU1 | 헤드 위 십자 칸막이 | 패널과 같은 방향을 봐야 오차가 의미 있음 |
| tilt / pan 서보 MG90S (키트) | MCU1 | 키트 원래 자리 | 개조 없음 |
| 가림막 서보 SG90 + 폼보드 판 | MCU1 | 헤드 윗변, CdS 뒤 | 패널과 같이 tilt해서 항상 덮을 수 있음 |
| LM35DT | MCU1 | 오른쪽 패널 뒷면 | 패널 표면 온도, 앞면은 빛을 가림 |
| 패널 전압 분압 회로 | MCU1 | MCU1 브레드보드 | 패널 출력선을 그대로 받음 |
| RGB LED (키트), FND | MCU1 | 베이스 박스 앞면과 옆 | 추적기 상태 색, Tracker FSM 상태 번호 |
| HC-06 | MCU1 | MCU1 브레드보드 | slave 전용 |
| 빗물 센서 SZH-SSBH-022 | MCU2 | 스테이션 박스 윗면, 25° 경사 | 기상 관측 역할, 물이 흘러 다시 마름 |
| HC-SR04 | MCU2 | 스테이션 박스 앞면, 추적기로 가는 길목을 향함 | 사람이 작업 구역에 들어오면 E_STOP 명령 |
| 조이스틱 + 버튼 ELB070682 | MCU2 | 스테이션 박스 앞면 | MANUAL 조작, 모드 전환, E_STOP |
| I2C LCD 1602 | MCU2 | 스테이션 박스 윗면 | 시스템 모드, 각도, 온도, 패널 전압 |
| HC-05 (구매) | MCU2 | MCU2 브레드보드 | master로 HC-06에 자동 연결 |

## 5. 확인이 필요한 것

- 빗물 센서 출력: 보통 AO와 DO가 둘 다 있어서, AO는 ADC로, DO는 EXTI로 쓰면 analog와 digital 센서를 한 번에 보여줄 수 있습니다. 받으면 핀을 확인하세요.
