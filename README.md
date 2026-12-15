# DSTS Six Battle NX

디지몬 스토리 타임 스트레인저 **스팀판 6인 배틀 모드**를 **닌텐도 스위치판**으로 이식하는 작업 브랜치예요.
[exlaunch](https://github.com/shadowninja108/exlaunch) 기반의 코드 주입 플러그인(subsdk9)으로 만들어요.

## 현재 상태: 진단용 v0.2

- **게임 동작은 전혀 바꾸지 않아요.** 전투 셋업, HUD 패널 배치, 파티 유닛 조회가 일어날 때 그 내용을 SD 카드 로그에만 기록해요.
- 목적: PC ↔ 스위치 대응표(`docs/mapping.md`)가 실제 게임에서도 맞는지 확인하기.

## 대상 버전

| 항목 | 값 |
|---|---|
| 게임 | 디지몬 스토리 타임 스트레인저 (스위치) |
| 타이틀 ID | `010062E01FE0C000` |
| 버전 | v262144 |
| main 빌드 ID | `135C83CDEA06AEC2D858E1BC7D53D72F7257166C` |

다른 버전에서는 플러그인이 시작할 때 명령어 서명 10곳을 확인하고, 하나라도 다르면 **아무것도 후킹하지 않아요.**

## 설치

1. [Releases](../../releases)의 `dev-latest`에서 `DSTS-SixBattle-NX.zip`을 받아요.
2. SD 카드 루트에 압축을 풀어요. 아래 두 파일이 생기면 돼요.
   - `atmosphere/contents/010062E01FE0C000/exefs/subsdk9`
   - `atmosphere/contents/010062E01FE0C000/exefs/main.npdm`
3. 게임을 실행하고 전투를 1~2번 한 다음 게임을 종료해요.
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
