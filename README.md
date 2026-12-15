# DSTS Six Battle NX

디지몬 스토리 타임 스트레인저 **스팀판 6인 배틀 모드**를 **닌텐도 스위치판**으로 이식하는 작업 브랜치예요.
[exlaunch](https://github.com/shadowninja108/exlaunch) 기반의 코드 주입 플러그인(subsdk9)으로 만들어요.

## 현재 상태: 시험판 v0.7 (전투 정보창 수정)

- **일반 전투에서 대기 디지몬 3마리도 함께 싸워요.** 셋업이 끝날 때 대기 칸의 디지몬을 빈 참전 칸으로 옮겨요 (PC 모드 #000과 같은 위치·규칙).
  - 참전 칸이 원래 7칸이라 "내 디지몬 6 + 게스트 1"이 들어가요. PC 모드처럼 구조체를 늘리지 않아요.
  - 고정 유닛이 나오는 특수 전투와, 전투가 아닌 셋업(encount 없음)은 건드리지 않아요.
- 파티 3~5번 디지몬 조회(`GetPlayerPartyUnit`)는 옮겨진 디지몬을 찾아서 돌려줘요 (경험치·HP 반영용, PC #007~#010).
- HUD 패널이 5개 이상이면 2열로 배치해요 (PC #001 좌표). 4개 이하는 게임 원래 배치를 써요.
- 패널 번호 제한 확장: `SetPanelSlot` 3→6, 전체 패널 함수의 11곳 2→6 (PC #002).
- 모든 동작은 SD 카드 로그에 계속 기록돼요.
- v0.7: 전투 중 정보창이 칸 번호를 파티 번호로 써서, 올라온 디지몬이 다음 파티원의 성격·장비를 보여 주고 마지막 칸은 조작이 멈췄어요. 정보창(0x80a774)에만 파티 번호를 넘겨줘서 해결했어요. **실기 확인: 7마리 정보창 모두 정상, 유노몬 칸 멈춤 해결.**
- v0.6: 정보창 문제 추적용 진단판 (호출 위치별 기록).
- v0.5: 이미 만들어진 전투 칸으로 전투를 시작할 때(가벼운 셋업)는 게임이 대기 칸을 그대로 두고 끝나요. v0.4처럼 그 뒤에 승격하면 전투 시작에서 멈춰서, 대신 게임 자신의 "다시 만들기" 경로(+0xd8 플래그 불일치 → 유닛 정리 → 전체 셋업)를 타게 해요. 승격은 항상 실기에서 확인된 전체 셋업 끝에서만 해요.
- v0.4: HUD 표시 패널 수 상한 4 → 7 (0x1b506c). 5개 이상이어야 2열 배치가 동작해요.
- 아직 없는 것: PC #003(크로스 아츠 UI 범위 검사), #289/#290(루프 예외 처리)의 스위치 위치. 튕기면 크래시 로그로 찾을 예정이에요.

## 대상 버전

| 항목 | 값 |
|---|---|
| 게임 | 디지몬 스토리 타임 스트레인저 (스위치) |
| 타이틀 ID | `010062E01FE0C000` |
| 버전 | v262144 |
| main 빌드 ID | `135C83CDEA06AEC2D858E1BC7D53D72F7257166C` |

다른 버전에서는 플러그인이 시작할 때 명령어 서명 48곳을 확인하고, 하나라도 다르면 **게임을 전혀 건드리지 않아요.**

## 설치

1. [Releases](../../releases)의 `dev-latest`에서 `DSTS-SixBattle-NX.zip`을 받아요.
2. SD 카드 루트에 압축을 풀어요. 아래 두 파일이 생기면 돼요.
   - `atmosphere/contents/010062E01FE0C000/exefs/subsdk9`
   - `atmosphere/contents/010062E01FE0C000/exefs/main.npdm`
3. **세이브를 먼저 백업**하고(JKSV 등), 게임을 실행해 전투를 1~2번 한 다음 게임을 종료해요.
4. SD 카드 루트의 `dsts_six_battle_log.txt`를 확인해요. 타이틀 화면이 뜰 때 만들어지고, 맨 위에 서명 검사 결과(OK·MISMATCH)가 적혀요. (게임을 켤 때마다 새로 만들어져요.)

## 제거

`atmosphere/contents/010062E01FE0C000/exefs` 폴더를 지우면 원래대로 돌아와요. 원본 게임 파일은 건드리지 않아요.

## 주의

- 테스트 전에 **세이브를 백업**하세요 (JKSV 등).
- 게임이 부팅 중에 멈추거나 오류가 나면 위의 `exefs` 폴더를 지우고, `atmosphere/crash_reports`의 최신 로그를 알려주세요.
- `main.npdm`은 원본 게임 파일에서 아래 두 가지만 추가한 버전이에요 (`tools/patch_npdm.py`).
  - `svcMapProcessMemory`, `svcUnmapProcessMemory` (exlaunch가 코드 영역을 고칠 때 필요)
  - SD 로그 기록용 FS 권한 `SdCard`(bit 21), ACID·ACI 양쪽 (Debug 비트만으로는 정식 기기에서 SD를 못 열어요)

## 빌드

`dsts-six-battle` 브랜치에 푸시하면 GitHub Actions(`devkitpro/devkita64`)가 빌드해요.

- 성공하면 `dev-latest` 프리릴리스에 SD 패키지가 올라가요.
- 빌드 로그는 `ci-logs` 브랜치의 `build.log`, `status.txt`에 남아요.

## 크레딧

- 원본 PC 모드: DSTS Waiting Slot Digimon Battle (Crash Collector 1.0.1), 작성자 DSTS Venusmon Mod
- 코드 주입 프레임워크: [exlaunch](https://github.com/shadowninja108/exlaunch) (shadowninja108)
