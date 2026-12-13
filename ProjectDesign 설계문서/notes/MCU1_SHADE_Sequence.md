# MCU1 SHADE 시퀀스 변경안 — 가림막이 별도 스탠드로 옮겨진 뒤 (2026-12-12)

> 이 문서는 **설계(FSM 표 + flag + 구조 힌트)** 입니다. 전체 코드는 일부러 넣지 않았습니다. 필요하면 요청하세요.
> MCU1 코드는 레포(`EC-STM32F4-22200476`)와 프로젝트 폴더에 아직 없어서, 설계 문서의 Tracker FSM(7상태)과 MCU1 타이밍(TIM5 UI 100 ms)을 기준으로 썼습니다. 파트너 코드가 올라오면 이름만 맞추면 됩니다.

## 0. 무엇이 바뀌었나

| 항목 | 전 (헤드에 가림막) | 후 (옆 스탠드에 가림막) |
| --- | --- | --- |
| 가림막 위치 | 헤드를 따라다님 → 아무 자세에서나 닫기 가능 | **고정**. 헤드가 SHADE 위치(pan 90°, tilt 90°)에 있을 때만 덮을 수 있음 |
| SHADE 진입 | 바로 가림막 닫기 | ① 위치로 이동 → ② 도착 확인 → ③ 닫기 |
| SHADE 탈출 | 바로 열고 SCAN | ① 먼저 열기 → ② 열림 확인 → ③ 그다음에만 pan/tilt 이동 |
| 충돌 위험 | 없음 | 닫힌 판(앞 65 mm)과 움직이는 헤드 → **닫혀 있는 동안 pan/tilt 잠금(interlock)** |
| 핀 | PC8, TIM3_CH3 | **그대로** (선만 스탠드에서 바로 브레드보드로) |
| 각도 | 가림막 90° = 팔 위 | 열림 = 90°(팔 위), 닫힘 = 헤드 쪽으로 90° (실측 후 `SHADE_CLOSE_DEG`) |

## 1. SHADE 하위 단계 (sub-state)

SHADE를 큰 상태 하나로 두고, 안에 `shade_step` 변수로 4단계를 둡니다(계층형 FSM, hierarchical FSM). 상태 개수(7개)는 그대로라 설계 문서의 표와 FND 번호도 유지됩니다.

| shade_step | 출력 (Moore) | 다음 단계로 가는 조건 |
| --- | --- | --- |
| SH_MOVE | pan/tilt 명령값을 SHADE_PAN/SHADE_TILT 쪽으로 **틱마다 Δ씩**(TRACK과 같은 고정 step). 가림막은 열림 유지 | 명령값 = 목표값이 된 뒤 **settle 시간**(예: 3틱 = 300 ms) 지남 → SH_CLOSE |
| SH_CLOSE | 가림막 서보 → 닫힘 각도. pan/tilt 잠금 | 가림막 이동 시간(예: 5틱 = 500 ms) 지남 → SH_HOLD |
| SH_HOLD | 전부 정지, RGB 청록 / FND 6 | 온도 < T_LOW (hysteresis) **또는** 더 높은 우선순위 명령이 와서 다른 상태로 가야 함 → SH_OPEN |
| SH_OPEN | 가림막 서보 → 열림(90°). pan/tilt 여전히 잠금 | 가림막 이동 시간 지남 → `after_shade`에 기억해 둔 상태로 (보통 SCAN) |

진입 조건(설계 문서 그대로): 어느 상태에서든 온도 > T_HIGH → SHADE (shade_step = SH_MOVE).

### 왜 "도착 확인"이 타이머인가

SG90에는 위치 피드백(encoder)이 없어서 "실제로 도착했는지"를 직접 읽을 수 없습니다. 그래서
1. **명령값(command)이 목표에 도달** + 2. 서보가 따라올 **여유 시간(settling time)** 을 "도착"으로 봅니다.
서보 데이터시트의 속도(SG90 약 0.1 s/60°)로 최악의 이동 시간을 계산해 보면 settle 시간을 정할 수 있습니다.

## 2. 추가 flag / 변수 (예시 이름)

| 이름 | 타입 | 뜻 |
| --- | --- | --- |
| `shade_step` | enum | SH_MOVE / SH_CLOSE / SH_HOLD / SH_OPEN |
| `shade_closed` | flag | 가림막이 닫혔거나 움직이는 중이면 1 → **pan/tilt 잠금 조건** |
| `step_cnt` | uint | 하위 단계 안에서 틱 세기 (settle, 이동 시간) |
| `after_shade` | state | SHADE가 끝나면 갈 상태 (기본 SCAN, 우선순위 명령이 오면 그 상태) |

## 3. 구조 힌트 (작은 조각만)

**(a) interlock: 서보를 실제로 움직이는 곳은 한 군데만.** FSM 여러 곳에서 PWM을 직접 부르지 말고, 서보 출력 함수 하나가 잠금을 검사하게 하면 실수로 부딪힐 일이 없습니다.

```c
// 매 틱 마지막에 한 번만 호출
void servo_output(void) {
    if (!shade_closed) {              // 가림막이 닫혀(또는 움직이는 중) 있으면 pan/tilt 그대로
        PWM_pulsewidth_us(PAN_PIN,  angle_to_us(pan_cmd));
        PWM_pulsewidth_us(TILT_PIN, angle_to_us(tilt_cmd));
    }
    PWM_pulsewidth_us(SHADE_PIN, angle_to_us(shade_cmd));
}
```

**(b) "목표 쪽으로 Δ씩" 함수 하나를 SCAN·JOG·SH_MOVE·STOW_POS가 같이 씀.** `step_toward(&pan_cmd, SHADE_PAN, DELTA)` 같은 함수가 도착하면 1을 돌려주게 만들면, SH_MOVE의 전이 조건이 `pan 도착 && tilt 도착 && step_cnt >= N_SETTLE` 한 줄이 됩니다. (함수 내용은 직접 짜 보세요: 남은 거리가 Δ보다 작을 때 어떻게 할지가 핵심.)

**(c) SHADE 안에서 우선순위 명령 처리.** SH_HOLD에서 STOW 명령이 오면 바로 STOW_POS로 가는 게 아니라 `after_shade = STOW_POS; shade_step = SH_OPEN;` → 열린 뒤에 이동. E_STOP/HOLD는 "움직이지 않기"라 열지 않고 바로 가도 안전합니다(이게 맞는지 아래 질문 2).

## 4. 생각해볼 질문

1. SH_MOVE 도중(아직 이동 중) 온도가 T_LOW 아래로 내려가면? SH_OPEN을 거칠 필요가 있을까요, 아니면 바로 SCAN으로 가도 될까요? (`shade_closed`가 언제 1이 되는지로 판단해 보세요.)
2. HOLD(link lost)나 E_STOP이 SH_CLOSE 중에 오면 가림막을 반쯤 닫힌 채로 멈출까요, 마저 닫을까요? 어느 쪽이 더 "안전한 상태(safe state)"일까요?
3. 비(RAIN_STOW)와 과열이 동시에 오면? 설계 문서의 STOW_POS가 "tilt 90°"이고 SHADE 위치도 tilt 90°라면, 두 위치를 **같은 자세로 통일**하면 FSM이 얼마나 단순해질까요?
4. SH_HOLD에서 LDR 4개 평균이 확 떨어졌는지 보면 "가림막이 진짜 닫혔다"를 **센서로 확인**할 수 있습니다(피드백 없는 서보의 대안). 떨어지지 않으면 어떤 상태로 보내면 좋을까요? → 보고서의 Creativity 포인트가 될 수 있음.
5. 열림 ↔ 닫힘을 한 번에 펄스폭만 바꾸면 긴 철사 팔이 출렁입니다. 가림막에도 pan/tilt처럼 Δ step을 쓰면 SH_CLOSE의 끝 조건은 어떻게 바뀔까요?

## 5. 조립 후 실측해서 정할 값

| 상수 | 정하는 법 |
| --- | --- |
| `SHADE_PAN`, `SHADE_TILT` | 90°, 90° (헤드 정면). 조립 매뉴얼 11단계에서 확인 |
| `SHADE_OPEN_DEG` | 90° (팔이 위) |
| `SHADE_CLOSE_DEG` | 0° 또는 180° 쪽. 5°씩 바꿔 V2가 헤드 앞에서 수직(V3는 수평)이 되는 값. 더 돌리면 ㄱ자 윗판 V3가 헤드 윗면(8 mm 틈)을 누르니 넘기지 말 것 |
| `N_SETTLE`, `N_SHADE_MOVE` | 이동 시간 계산값 + 여유, 실제로 보고 조정 |
| `T_HIGH`, `T_LOW` | LM35 실험 후 (hysteresis 폭은 직접 결정) |
