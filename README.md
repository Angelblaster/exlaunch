# VGDD1 한국어 키보드

닌텐도 스위치판 **카드파이트!! 뱅가드 디어 데이즈**(1편)의 한국어 패치에서 **한글로 검색·입력**이 되게 하는 작업 브랜치예요.
[exlaunch](https://github.com/shadowninja108/exlaunch) 기반의 코드 주입 플러그인(subsdk9)으로 만들어요.
2편용은 [`vgdd2-ko-keyboard`](https://github.com/Angelblaster/exlaunch/tree/vgdd2-ko-keyboard) 브랜치에 있어요.

## 왜 필요한가요

한국어 패치는 게임 폰트의 한자 칸에 한글 그림을 덮어 그린 방식이에요. 그래서 화면에는 한글로 보여도 게임 데이터 속 글자는 한자 코드예요.
시스템 키보드로 진짜 한글을 입력하면 데이터와 맞지 않아서 카드 검색 결과가 나오지 않아요.

## 하는 일

- **키보드 모드**: 게임 언어가 영어(한국어 패치가 들어가는 자리)일 때, 자유 입력 키보드를 "라틴 문자 전용" 대신 "전체 언어"로 열어서 한국어 자판이 나와요. 일본어일 때는 원래대로예요.
- **키보드를 열 때**: 안내 문구와 기존 입력 내용을 한자 코드에서 진짜 한글로 바꿔서 보여 줘요.
- **키보드를 닫을 때**: 입력한 한글을 패치가 쓰는 한자 코드로 바꿔서 게임에 넘겨요.

숫자·영숫자 전용 키보드(방 번호 등)는 그대로예요.

## 대상 버전

| 항목 | 값 |
|---|---|
| 게임 | 카드파이트!! 뱅가드 디어 데이즈 (스위치) |
| 타이틀 ID | `0100097016B04000` |
| 버전 | ver 1.7.1 |
| main 빌드 ID | `F81EE61AA514F48E8B42D4241586CAAB1E1CF407` |

다른 버전에서는 플러그인이 시작할 때 명령어 서명 7곳을 확인하고, 하나라도 다르면 **게임을 전혀 건드리지 않아요.**

## 글자 대응표

`source/program/hangul_table.inc`에 들어 있어요. `tools/vgdd1_hangul_map.json`(한글 → 한자 코드)에서 `tools/gen_hangul_table.py`로 만들어요.

- 한글 2,351자(KS X 1001 완성형 2,350자 + 1자)가 한자 코드 하나씩에 1:1로 대응해요.
- 대응표에 없는 한글은 바꾸지 않고 그대로 넘겨요. 게임 폰트에 없는 글자라 화면에 나오지 않아요.
- 이 표는 1편 한국어 패치 전용이에요. 2편 한국어 패치와는 한자 배정이 달라요.

## 설치

1. Actions의 최신 빌드에서 `VGDD1-KoreanKeyboard`를 받아요. 안에 `0100097016B04000/exefs/subsdk9`가 들어 있어요.
2. 게임 원본 `main.npdm`(ver 1.7.1)에 권한 두 가지를 더해서 같은 폴더에 넣어요.
   `python3 tools/patch_npdm.py <원본 main.npdm> main.npdm 0x74,0x75`
3. `0100097016B04000` 폴더를 SD 카드의 `atmosphere/contents/`에 넣어요. 한국어 패치의 `romfs` 폴더와 나란히 `exefs` 폴더가 생기면 돼요.
   - `atmosphere/contents/0100097016B04000/exefs/subsdk9`
   - `atmosphere/contents/0100097016B04000/exefs/main.npdm`

## 제거

`atmosphere/contents/0100097016B04000/exefs` 폴더를 지우면 원래대로 돌아와요. 원본 게임 파일은 건드리지 않아요.

## 주의

- **게임을 업데이트하기 전에는 `exefs` 폴더를 지워 주세요.** 플러그인(subsdk9)은 다른 버전에서 아무것도 바꾸지 않지만, `main.npdm`은 버전과 상관없이 게임 원래 파일 대신 쓰여요.
- `main.npdm`은 원본 게임 파일에 `svcMapProcessMemory`, `svcUnmapProcessMemory` 두 가지만 추가한 버전이에요 (`tools/patch_npdm.py`). exlaunch가 코드 영역을 고칠 때 필요해요.
- 게임이 부팅 중에 멈추거나 오류가 나면 위의 `exefs` 폴더를 지우고, `atmosphere/crash_reports`의 최신 로그를 알려주세요.

## 빌드와 시험

`vgdd1-ko-keyboard` 브랜치에 푸시하면 GitHub Actions가 돌아요.

- `test`: 글자 변환 코드(`source/program/hangul_convert.hpp`)를 PC용으로 컴파일해서 대응표 전체를 양방향으로 시험해요 (`python3 tools/test_convert.py`).
- `build`: `devkitpro/devkita64`로 플러그인을 빌드해요. 결과(`deploy/`)와 로그가 `build-output`에 들어가요.
- `package`: SD 카드에 넣을 폴더를 `VGDD1-KoreanKeyboard`로 묶어요. `npdm/main.npdm.b64`(원본 `main.npdm`의 base64)가 저장소에 있으면 `main.npdm`까지 넣고, 없으면 `subsdk9`만 넣어요.

## 크레딧

- 코드 주입 프레임워크: [exlaunch](https://github.com/shadowninja108/exlaunch) (shadowninja108)
