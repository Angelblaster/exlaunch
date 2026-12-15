# DSTS 6인 배틀 스위치 이식 — PC ↔ 스위치 대응표 (1차)

- 대상: 디지몬 스토리 타임 스트레인저 스위치판 v262144
  - main 빌드 ID: `135C83CDEA06AEC2D858E1BC7D53D72F7257166C`
  - 타이틀 ID: `010062E01FE0C000`
- 원본 모드: DSTS Waiting Slot Digimon Battle Crash Collector 1.0.1
  - 내부: `DSTS.FourBattle.dll` / "Six Active 1.0.5 CrossArts UI Bounds Fix Test (based on EXP FIX 1.0.1)"
  - PC exe 빌드 고정: TimeDateStamp 0x6a1d7f84 (2026-06-01), SizeOfImage 0x20fc000
  - 패치 292곳 = 후킹 7 + 호출 리다이렉트 3 + BattleArea 158 + HUD 121 + 기타 3
- 신뢰도: ◎ 코드로 확인 / ○ 정황상 유력 / △ 미확정

## 1. 구조체 대응

### BattleArea (battle_area.cpp)
| 항목 | PC | 스위치 | 비고 |
|---|---|---|---|
| 크기 | 0x2c0 | 0x2e0 | ◎ |
| 생성자 | (에필로그 0xc3ab57) | 0x7d593c (끝 0x7d5a84) | ◎ |
| 진영(side, 0=플레이어) | +0xec | +0xdc | ◎ |
| 셋업 모드 인자 저장 | (+0xf4 추정) | +0xe4 | ◎ 셋업 시작 시 w1 저장, 이후 불변 |
| 참전 슬롯 [7] | +0x118 | +0x108 | ◎ |
| 대기 슬롯 [3] | +0x150 | +0x140 | ◎ |
| 특수 슬롯 [4] | +0x168 | +0x158 | ◎ |
| 모드 적용 후 대기 슬롯 이전 위치 | +0x2c0 | +0x2e0 (제안) | 할당 0x2e0 → 0x300 |

### Unit (전투 유닛)
| 항목 | PC | 스위치 |
|---|---|---|
| 크기 | ? | 0x9790 (생성자 0x5d8810) ◎ |
| 식별 블록(종/UID/인덱스/종류) | +0xe8~ | +0xd8~ ○ |
| 상태(3이면 제외) | +0xf4 | +0xe4 ◎ |
| PC 후킹이 보는 플래그(==1) | +0xf8 | +0xe8 ○ |

### 파티 HUD (상태 패널)
| 항목 | PC | 스위치 |
|---|---|---|
| 크기 | 0x1908 | 0x19f8 ◎ (할당 0xa514c8, 생성자 0x1b4810) |
| 패널 6칸 | +0x40, 간격 0x380 | +0x50, 간격 0x3a0 ◎ (생성자 호출이 6번 펼쳐짐) |
| 게스트 패널 | +0x1540 | +0x1610 ◎ |
| 패널 사용 플래그 | 패널+0x378 | 패널+0x398 ◎ |
| 패널 슬롯 인덱스 | (패널+0x37c 추정) | 패널+0x39c ◎ |
| 패널 레이아웃 포인터 | 패널+0x58 | 패널+0xa0 ○ |
| HUD 레이아웃 루트 | +0x30 | +0x40 ◎ |
| 뒤쪽 필드 | 0x18b8~0x1900 | 0x19a8~0x19f0 (+0xF0) ◎ |

## 2. 후킹 대응 (7개 + 추가)

| PC | 역할 | 스위치 | 신뢰도 |
|---|---|---|---|
| #000 0xc435ba | 셋업 끝: Refresh→Position 직전 대기→참전 승격 | 0x7d80f0~0x7d80fc (`bl 0x7d8668` / `bl 0x7d890c`) | ◎ |
| #001 0x61baf0 | HUD 패널 배치 함수 통째 교체 | 0x1b5290 HUD::LayoutPanels(this, count) | ◎ |
| #002 0x61cec0 | 패널 슬롯 인덱스 ≤2 → ≤9 | 0x1b639c~0x1b6468 `cmp w8,#2` 11곳 (+다른 곳 추가 조사) | ○ |
| #003 0xa18fa0 | 크로스 아츠 UI 벡터 범위 검사 | 미확정 | △ |
| #004 0xc3ab57 | 생성자 끝에서 이전된 대기 슬롯 0 초기화 | 0x7d593c 끝(0x7d5a84) | ◎ |
| #005 0xc42b16 | 유효 슬롯 스캔(7→10) | 0x7d76c0~0x7d7850 (결과 w25 → [sp+0x1c]) | ◎ |
| #006 0xc4303d | 인덱스 3~5 → 대기 슬롯 | 0x7d7fc4 `add x27, x19, #0x140` (+분기 0x7d8030) | ◎ |
| #007~#010 | 파티 인덱스 3~5 → 유닛 (UID 검색) | 0x5674a0 GetPlayerPartyUnit 중앙 수정 권장 | ○ |
| #289/#290 0xc6e226 | 루프 break→continue | 미확정 | △ |

## 3. 함수 대응

| PC | 의미 | 스위치 |
|---|---|---|
| 0xa40f60 | IsValid(unit) | 0x5dfd9c ◎ |
| 0xc3c230 | BattleArea::Refresh | 0x7d8668 ◎ (#10 상수 있음) |
| 0xc41ab0 | BattleArea::Position | 0x7d890c ◎ |
| (셋업 함수) | BattleArea::Setup(area, mode) | 0x7d7010 ◎ (일반 전투 mode=-1) |
| 0x9e5950 | 플레이어 BattleArea 얻기 | 스위치는 인라인 (0x5674a0 앞부분 로직) ○ |
| 0x9e59d0 | 파티 인덱스 → 유닛 | 0x5674a0 ○ |
| 0x99f990/0x99f930/0x98f600 | 파티 멤버 정보 조회 | 0x525f94 → 0x526810 → 0x50c658(idx) 후보 △ |
| 0x2b2770 | 이름 해시 | 0xb00e20 ◎ |
| 0xdc6410 | 레이아웃에서 패널 찾기 | 0xa8cd10 ◎ |
| 0x617df0 | 패널을 앵커에 붙이기 | 0x1b3b28(panel, parent, anchorName) ◎ |
| 0xdc8910 | 패널 좌표 지정 | 미확정 (레이아웃 라이브러리 0xa8xxxx) △ |
| 0x618700 | 패널 표시/갱신(1) | 미확정 △ |
| 0x21c7f0 / 0x9d6ce0 | #003 관련 | 미확정 △ |

### 슬롯 접근 함수 (스위치에만 따로 있음 → 고치면 호출부 일괄 해결)
- 0x7e1a78 GetActiveSlot(i≤6) / 0x7d96d8 SetActiveSlot(i≤6)
- 0x7e1a94 GetReserveSlot(i≤2) / 0x7d96ec SetReserveSlot(i≤2)
- 0x7e1ab0 Contains(unit): 참전 7 + 특수 4만 검사
- 0x5673a0 GetPlayerActiveUnit(i), 0x567420 GetPlayerReserveUnit(i), 0x5674a0 GetPlayerPartyUnit(0~5)

### 할당 크기 패치
- BattleArea: 0x5c1cbc `mov w20,#0x2e0` (플레이어·적 공용), 0x5cbf94 `mov w0,#0x2e0`
- HUD: 0xa514c8 `mov w0,#0x19f8` (PC는 +0xE00 → 스위치는 패널 4칸 x 0x3a0 = +0xE80)

## 4. HUD 배치 관련 확인 사항
- 기본 게임 앵커 테이블 0x131d598 (패널 수 1~4만 지원):
  - 1: status_pos01_01 / 2: status_pos00_01~02 / 3: status_pos01_00~02 / 4: status_pos00_00~03
- 부모 패널 이름: ui_btl_status_pos (GOT 0x13900a8), 그 외 ring_pos, buff_pos%02d
- PC 모드 배치 좌표 상수: 열당 4칸(7개 이하)·초과 시 ceil(n/2),
  간격 0.105(≤7) / 0.085(>7), x = -0.32(1열) / 0.03(2열), y = 0.045 - 행*간격 - 열*0.05

## 5. PC 후킹 동작 요약 (스위치 재구현 기준)
- 승격(#000): mode ∈ {-1, 0} && side == 0 일 때, 대기[0..2]의 유효 유닛을 참전 슬롯의 첫 빈칸(최대 10칸)으로 교환 → 그 다음 Refresh, Position 호출
- 카운트(#005): 10칸 중 유효 유닛 i에 대해 max(i + (state != 3)), 없으면 -1
- UI 인덱스(#007): 3~5만 처리. 파티 멤버 UID → 참전 10칸 → 대기 3칸 순으로 (flag==1 && UID 일치) 유닛 검색
- #003: obj2=[obj+0x2158]; obj2 벡터(+8/+0x10) 비어 있지 않고 첫 원소가 null이 아닐 때만 원래 호출

## 6. 남은 일
- #003, #289/#290 위치 확정 (PC exe 있으면 쉬움)
- 패널 좌표 지정·표시 API 확정
- exefs 파일 목록 확인(subsdk 빈 슬롯) → exlaunch 템플릿 포크 + GitHub Actions 빌드 환경
- BattleArea·HUD 오프셋 패치 전수 목록 작성 (펼쳐진 함수는 후킹으로 재작성)

## 7. 실기 로그로 확인 (probe v0.2) · v0.3에서 쓰는 것

- Setup의 두 번째 인자는 "모드"가 아니라 **encount_group ID**예요 (`0x54af70`이 `encount_group` 테이블에서 검색). 실제 전투는 예: 4044002, 전투가 아닌 재구성은 -1.
- Setup 끝(0x7d80f0)에서 `Refresh(0x7d8668)` → `Position(0x7d890c)`. Refresh 호출은 Setup 안에서 이 한 곳뿐이라, Setup 중의 Refresh 진입 = PC #000 위치예요.
- 전투 시작 정보: `GetGame(0x525f94)`+0x80. +0x24 = 전투가 직접 만드는 고정 유닛 ID(-1 = 없음). PC #000의 조건(-1 또는 0)을 이 값으로 적용해요.
- 실기 슬롯 구성: 참전[0~2] 내 디지몬, [3] 게스트, [4~6] 빈칸 / 대기[0~2] / 특수[0] 에이전트(유닛 +0xe8 = 2).
- 유닛 +0xdc = 개체마다 고유한 32비트 값(셋업이 바뀌어도 유지) → 승격한 유닛 재검색에 사용.
- GetPlayerPartyUnit(0~5) 호출 함수: 0x51c64, 0x523e0, 0x1515f0, 0x808470 (모두 0~5를 펼쳐서 호출). 대기 칸 직접 조회 GetPlayerReserveUnit(0x567420)은 0x808470, 0x816320.
- HUD:
  - 패널 수 = 0x1b4f20 (used && 상태 3/5/6인 패널 수, 게스트 포함).
  - 패널 상태 +0x90 (3 = 표시, 5/6 = 등장 중), 다음 상태 +0x94, 등장 0x1b29a8 / 퇴장 0x1b2a0c.
  - 유닛 → 패널: 패널 번호 = 유닛 +0xcfc(파티 번호), 슬롯 = 0x5d93f4(유닛) → `SetPanelSlot(0x1b65e0)` (패널 ≤5, **슬롯 ≤3** 제한).
  - Attach 0x1b3b28은 앵커 이름만 기록하고, 매 프레임 "앵커 위치 + 오프셋(노드 impl +0x7f0, 기본 0)"으로 배치돼요.
  - 오프셋 지정 = `Layout::SetPaneOffset(0xa8d060)(layout, &hash("ui_btl_status_panel"), vec4)` → PC 0xdc8910과 같은 역할.
  - PC #001의 고정 앵커(g_1aa7788) = `status_pos00_00` (스위치 전역 0x13aa870과 같은 위치).
