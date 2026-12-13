# Solar Tracker 프로젝트 설계 문서 (2026-12-12 기준)

- [`DesignDoc/Pan-Tilt_DesignDoc.md`](DesignDoc/Pan-Tilt_DesignDoc.md) : 최종 설계 문서 (표, Mermaid 블록도, 8장에 회로도)
- [`Layout/Solar_Tracker_Layout.md`](Layout/Solar_Tracker_Layout.md) : 부품 배치안. 그림은 `Layout/img/` (SVG + PNG)
- [`circuit/`](circuit/) : MCU1 Tracker, MCU2 Ground Station 회로도 (12/12 다시 그림, SVG + PNG)
- [`hardware/foam_build/`](hardware/foam_build/) : 폼보드 제작 가이드, 도면(01~04), 조립 매뉴얼 PDF(0~12단계), 단계별 그림 `steps/`
- [`notes/MCU1_SHADE_Sequence.md`](notes/MCU1_SHADE_Sequence.md) : 가림막(SHADE) 동작 순서 설계 메모

md 안의 회로도·배치안 그림은 이 레포 main 브랜치의 raw.githubusercontent.com 절대 주소(`ProjectDesign/...`)로 연결되어 있어서, md 파일만 따로 AI에 넣어도 그림 위치를 찾을 수 있습니다.
폴더 이름이나 위치를 바꾸면 md 안의 주소도 같이 바꿔야 합니다.
SVG는 텍스트 파일이라 AI가 글자·좌표·색을 직접 고칠 수 있습니다. Mermaid 코드 블록은 GitHub, VS Code, Notion 등에서 그림으로 보입니다.
