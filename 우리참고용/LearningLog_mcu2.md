# Learning Log (배운 것 · 실수 · 기억할 것 · 보고서 소재)

> 새로 배운 내용, 틀렸던 내용, 기억할 것, 보고서에 쓸 만한 내용을 날짜별로 기록.
> 태그: [배움] [실수] [기억] [보고서]

## 2026-12-03 — Bluetooth HC-06 master/slave 설정

- [배움] HC-06은 보통 slave 전용으로 알려져 있지만, 펌웨어 **linvorV1.8**은 `AT+ROLE=M`(master) / `AT+ROLE=S`(slave)를 지원함. 응답 `OK+ROLE:M` 확인. 설정은 모듈 내부 메모리에 저장되어 전원을 꺼도 유지.
- [배움] master/slave는 **누가 연결을 시작하느냐(connection initiation)**만 정함. 연결 후에는 UART처럼 양방향(full-duplex) 통신이라 FSM의 supervisor/executor 역할과는 별개.
- [배움] AT 명령 설정 방법: NUCLEO를 **UART bridge**로 사용. PC ↔ USART2(PA2/PA3, ST-Link VCP), HC-06 ↔ USART1(PA9 TX / PA10 RX). TX↔RX 교차(cross) 연결. 받은 바이트를 반대쪽 UART로 넘겨주기만 하면 됨.
- [배움] AT 명령은 모듈이 **미연결 상태(LED 깜빡임)**일 때만 동작. 연결 중에는 데이터로 처리됨. 구형 linvor는 line ending 없이, 짧은 시간 안에 명령이 들어와야 함.
- [실수] "HC-06 두 개로는 master/slave 구성이 안 된다"고 생각했지만, 펌웨어 버전에 따라 가능했음 → 먼저 `AT+VERSION`으로 확인하는 게 정답.
- [기억] 두 모듈의 **PIN을 같은 고유값**(`AT+PINxxxx`)으로 바꿀 것. 기본 PIN(1234)이면 master가 다른 팀 모듈에 자동 연결될 수 있음. baud rate는 둘 다 9600.
- [기억] 구성: MCU2(Ground Station, Chaeeun 담당) = master, MCU1(Tracker, 파트너 담당) = slave. 모듈에 role 스티커 표시.
- [보고서] HC-05 구매 없이 보유한 HC-06×2를 AT 설정으로 master/slave 구성 → 비용 절감(52,480원 → 46,480원), 설정 절차(UART bridge)를 Hardware/MCU Configuration 섹션에 기술.
