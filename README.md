# EC-STM32F4-Project2
Team Project Using the Firmware for STM32F4, Embedded Controller, HGU


--------------------------------------------------------------------------

## 깃 연동 방법
- 작업 시작 전
git pull                 ← 팀원이 올린 걸 먼저 받기

- ... 코드 작업 ...

- 작업 끝
git status               ← 뭐가 올라가는지 확인
git add .
git commit -m "변경사항"
git pull                 ← 그 사이 팀원이 올린 게 있으면 합치기
git push 또는 git push origin main


*commit 변경사항 작성 예시*
*feat: 서보 각도 제어 추가. 11/30, 유챙
fix: 타이머 인터럽트 주기 오류 수정. 11/30, 유챙
docs: README에 핀맵 추가. 11/30, 유챙
refactor: 센서 함수 모듈 분리. 11/30, 유챙*
