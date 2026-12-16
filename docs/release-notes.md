## DSTS Six Battle NX

디지몬 스토리 타임 스트레인저 **스위치판 v262144**에서 대기 멤버 3마리도 함께 싸우는 **6인 배틀** 모드예요.
스팀판 모드 *DSTS Waiting Slot Digimon Battle (Crash Collector 1.0.1)* 을 스위치로 옮겼어요.

### 설치
1. **세이브를 먼저 백업**하세요 (JKSV 등).
2. `DSTS-SixBattle-NX.zip`을 SD 카드 루트에 풀어요.
   - `atmosphere/contents/010062E01FE0C000/exefs/subsdk9`
   - `atmosphere/contents/010062E01FE0C000/exefs/main.npdm`

### 제거
`atmosphere/contents/010062E01FE0C000/exefs` 폴더를 지우면 원래대로 돌아와요.

### 알아 두면 좋은 동작
- 일반 전투에서는 배틀 멤버 3마리 + 게스트 + **대기 멤버 3마리**가 함께 싸워요. HUD는 2열로 바뀌어요.
- 보스처럼 고정 유닛이 나오는 전투는 원래 게임 그대로예요.
- 최종전처럼 **이야기 동료가 전투 중에 합류**하면, 함께 싸우던 대기 멤버 3마리는 모두 대기로 돌아가요. 그 뒤로는 원래 게임과 똑같아서 교체도 그대로 쓸 수 있어요.
- 다른 게임 버전에서는 아무것도 바꾸지 않아요 (시작할 때 명령어 서명을 확인해요).

### 문제가 생기면
- SD 카드 루트의 `dsts_six_battle_log.txt`와 `atmosphere/crash_reports`의 최신 파일을 알려 주세요.
- 자세한 기록이 필요하면 SD 카드 루트에 빈 파일 `dsts_six_battle_verbose.txt`를 만들고 게임을 다시 켜요. 이 파일은 켜고 끄는 스위치 역할만 해서 비어 있는 채로 두면 되고, 기록은 계속 `dsts_six_battle_log.txt`에 남아요. 로그 맨 위 `log: verbose`로 켜졌는지 확인할 수 있어요. 끄려면 파일을 지우고 게임을 다시 켜요.
