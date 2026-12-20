# EC Design Project: Final Presentation Script (Dual-MCU Smart Solar Tracker)

발표: 구두 약 5분 + 데모 영상 30초. 영어 대본 약 630단어(분당 130단어 기준 약 4.8분).

분담: 채은 = 1~5, 8, 9장 / 서윤 = 6, 7, 11, 12장. 13장(부록)은 참고용이라 발표에서는 넘어갑니다.

같은 대본이 PPT 슬라이드 노트(Notes)에도 들어 있습니다.

---

## 1. Title

**EN**

Hello, everyone. We are Chaeeun Yu and Seoyoon Shin. Our project is a Dual-MCU Smart Solar Tracker. It follows the light with simple rules, and it protects itself from rain, heat, and people.

**KO**

> 안녕하세요. 저희는 유채은, 신서윤입니다. 저희 프로젝트는 Dual-MCU Smart Solar Tracker입니다. 간단한 규칙(rule)으로 빛을 따라가고, 비, 열, 사람으로부터 스스로를 보호합니다.

---

## 2. Background & Problem Statement

**EN**

A solar panel makes the most power when it faces the sun. But the sun moves all day, so a fixed panel loses light. It also lives outside, where rain and heat can damage it. And a person nearby, or a lost wireless link, must never cause unsafe motion. So our problem is: how can a low-cost tracker follow the light by itself through an FSM, and still react safely?

**KO**

> 태양광 패널은 해를 정면으로 볼 때 발전량이 가장 큽니다. 그런데 해는 하루 종일 움직이기 때문에 고정된 패널은 빛을 잃습니다. 또 밖에 있어서 비나 열(overheating)로 망가질 수 있고, 사람이 가까이 오거나 무선 링크(wireless link)가 끊겨도 위험하게 움직이면 안 됩니다. 그래서 문제는, 값싼 추적기가 FSM을 통해 혼자 빛을 따라가면서 안전하게 반응하게 만드는 것입니다.

---

## 3. Objective & Missions

**EN**

Our objective is a two-MCU system connected by Bluetooth. The Tracker follows the light, and the Ground Station decides the mode. We only use a deadband, a fixed step, and FSM rules. We set seven missions: tracking, manual jog, rain stow, shade on high temperature, emergency stop, link loss, and night mode with the LCD display.

**KO**

> 목표는 Bluetooth로 연결된 MCU 2개 시스템입니다. Tracker는 빛을 따라가고, Ground Station은 모드를 결정합니다. Deadband, 고정 step, FSM 규칙만 씁니다. 미션은 7개입니다: 추적(TRACK), 수동 조작(MANUAL jog), 비가 오면 STOW, 고온이면 가림막(SHADE), 비상정지(E_STOP), 링크 끊김(LINK_LOST), 그리고 야간 모드와 LCD 표시입니다.

---

## 4. System Overview

**EN**

This is our final build. MCU1, the Tracker, has a pan-tilt head with four LDRs, a shade panel on its own stand, a DHT11 temperature sensor, and an RGB LED. MCU2, the Ground Station, has a rain sensor, an ultrasonic sensor for people, an LCD, and the PC keyboard. They talk through HC-06 modules. MCU2 decides, and MCU1 acts.

**KO**

> 완성된 실물입니다. MCU1(Tracker)에는 LDR 4개가 달린 pan-tilt 헤드, 별도 스탠드의 가림막(shade), DHT11 온도 센서, RGB LED가 있습니다. MCU2(Ground Station)에는 빗물 센서, 사람을 감지하는 초음파 센서(HC-SR04), LCD, PC 키보드가 있습니다. 두 보드는 HC-06으로 통신합니다. MCU2가 판단(supervisor)하고, MCU1이 실행(executor)합니다.

---

## 5. Requirements vs. Our System

**EN**

We use seven sensors, five analog and two digital. For actuators, we use three servo motors for pan, tilt, and the shade, plus an RGB LED. We have two MCUs and twelve FSM states, Bluetooth for the wireless link, and timer interrupts on both boards. So every requirement is met.

**KO**

> 센서는 7개로, analog 5개와 digital 2개입니다. 액추에이터는 pan, tilt, 가림막용 서보 모터 3개와 RGB LED입니다. MCU 2개, FSM 상태 12개, 무선은 Bluetooth이고, 두 보드 모두 timer interrupt를 씁니다. 모든 요건을 만족합니다.

---

## 6. How the System Reacts: FSM Overview

**EN**

This slide shows what happens in each situation. Each row is one mission. When the light moves, MCU2 stays in AUTO, and MCU1 goes from SCAN to TRACK. When it rains, MCU2 goes to RAIN_STOW, and MCU1 stows the head. When the temperature reaches 30 degrees, MCU1 decides by itself and closes the shade. If a hand comes close, or the Ground Station turns off, MCU1 holds still. At night, the tracker stows and waits for five seconds of light before it starts again.

**KO**

> 이 슬라이드는 상황마다 어떻게 동작하는지 보여 줍니다. 한 줄이 미션 하나입니다. 빛이 움직이면 MCU2는 AUTO이고, MCU1은 SCAN에서 TRACK으로 갑니다. 비가 오면 MCU2가 RAIN_STOW로 바뀌고, MCU1은 헤드를 세워(STOW) 둡니다. 온도가 30 °C가 되면 MCU1이 스스로 판단해 가림막을 닫습니다. 손이 가까이 오거나 Ground Station이 꺼지면 MCU1은 그 자리에 멈춥니다(HOLD). 밤에는 STOW 자세로 있다가, 빛이 5초 동안 들어오면 다시 시작합니다.

---

## 7. MCU1 Tracker: How 4 LDRs Find the Light

**EN**

Now, how does the tracker find the light? Four LDRs sit in a two-by-two grid, split by a cross-shaped wall. When light comes in at an angle, the wall casts a shadow on the far-side LDRs. The shadow length is h times tan theta. Our wall is 20 millimeters tall, so shading starts at about 14 degrees. A taller wall reacts to smaller angles, but sees a narrower range. Each tick, we calibrate the gains, compute a ratio error, and if it is outside the deadband, the servo moves one fixed step toward the brighter side.

**KO**

> 그럼 추적기는 빛을 어떻게 찾을까요? LDR 4개가 2×2로 있고, 십자 모양 벽(cross wall)으로 나뉘어 있습니다. 빛이 비스듬히 들어오면 벽이 반대쪽 LDR에 그림자를 만듭니다. 그림자 길이는 h·tanθ입니다. 저희 벽 높이는 20 mm라서 약 14°부터 그늘이 생깁니다. 벽이 높으면 더 작은 각도에도 반응하지만, 볼 수 있는 범위는 좁아집니다. 매 주기마다 gain을 보정하고, 비율 오차(ratio error)를 계산해서, deadband 밖이면 밝은 쪽으로 서보를 고정 step만큼 움직입니다.

---

## 8. MCU2 Ground Station: System FSM

**EN**

MCU2 runs the System FSM as a priority ladder, where the highest active condition wins. E_STOP is on top. A hand closer than 15 centimeters, or the space key, stops everything, and only the r key releases it. Next is RAIN_STOW, which resumes after five dry seconds, shown as a countdown on the LCD. Then come LINK_LOST and the normal modes.

**KO**

> MCU2의 System FSM은 우선순위 사다리(priority ladder)라서, 활성화된 조건 중 가장 높은 것이 이깁니다. 맨 위는 E_STOP입니다. 손이 15 cm보다 가깝거나 space 키를 누르면 모두 멈추고, r 키로만 해제됩니다. 다음은 RAIN_STOW로, 5초 동안 마르면 LCD countdown 후 복귀합니다. 그다음이 LINK_LOST와 평소 모드입니다.

---

## 9. Communication & Fail-safe

**EN**

The boards use two small packets with an XOR checksum. MCU2 sends a command every 50 milliseconds, and MCU1 sends its status every 100. Both sides watch a 500 millisecond timeout, so a lost link always ends in a safe state.

**KO**

> 두 보드는 XOR checksum이 있는 작은 패킷 두 종류를 씁니다. MCU2는 50 ms마다 명령(CMD), MCU1은 100 ms마다 상태(STAT)를 보냅니다. 양쪽 모두 500 ms timeout을 감시해서, 링크가 끊기면 항상 안전한 상태로 끝납니다.

---

## 10. Demo Video  ((video), 0:30)

**EN**

Here's our demo video.

**KO**

> (데모 영상 재생)

---

## 11. Results & Analysis

**EN**

We tested each mission as pass or fail, and this is our evaluation index. As the video showed, all seven missions passed, from tracking to night mode.

**KO**

> 각 미션을 pass/fail로 시험했고, 이것이 저희 평가 지표(evaluation index)입니다. 영상에서 보신 것처럼, 추적부터 야간 모드까지 미션 7개를 모두 성공했습니다.

---

## 12. Conclusion

**EN**

To conclude, we built a two-MCU tracker with the EC course drivers, using rule-based FSMs. MCU2 decides, and MCU1 acts safely. The same structure fits solar tracking, antenna pointing, and camera gimbals. Thank you.

**KO**

> 정리하면, EC 수업 드라이버로 rule-based FSM을 이용하여 MCU 2개 추적기를 만들었습니다. MCU2가 결정하고, MCU1이 안전하게 실행합니다. 같은 구조는 태양광 추적, 안테나 지향(pointing), 카메라 짐벌에도 쓸 수 있습니다. 감사합니다.

---

## 13. Appendix: MCU Configuration  ((reference), -)

**EN**

(Reference slide for pins and peripherals. Not presented.)

**KO**

> (핀과 주변장치 설정을 정리한 참고용 부록입니다. 발표에서는 넘어갑니다.)

---
