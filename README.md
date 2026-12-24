# VGDD2 한국어 키보드

닌텐도 스위치판 **카드파이트!! 뱅가드 디어 데이즈 2**의 비공식 한국어 패치에서 **한글로 검색·입력**이 되게 하는 작업 브랜치예요.
[exlaunch](https://github.com/shadowninja108/exlaunch) 기반의 코드 주입 플러그인(subsdk9)으로 만들어요.

## 왜 필요한가요

한국어 패치는 게임 폰트의 한자 칸에 한글 그림을 덮어 그린 방식이에요. 그래서 화면에는 한글로 보여도 게임 데이터 속 글자는 한자 코드예요.
시스템 키보드로 진짜 한글을 입력하면 데이터와 맞지 않아서 카드 검색 결과가 나오지 않아요.

## 하는 일

- **키보드 모드**: 자유 입력 키보드를 "전체 언어"로 열어서 한국어 자판이 나와요. 따로 쓰던 IPS 패치와 같은 변경이라, IPS는 빼도 되고 같이 둬도 돼요.
- **키보드를 열 때**: 안내 문구와 기존 입력 내용을 한자 코드에서 진짜 한글로 바꿔서 보여 줘요.
- **키보드를 닫을 때**: 입력한 한글을 패치가 쓰는 한자 코드로 바꿔서 게임에 넘겨요.

숫자·영문 전용 키보드(방 번호 등)는 그대로예요.

## 대상 버전

| 항목 | 값 |
|---|---|
| 게임 | 카드파이트!! 뱅가드 디어 데이즈 2 (스위치) |
| 타이틀 ID | `0100B6F01DAF6000` |
| 버전 | ver 1.7.2 |
| main 빌드 ID | `31705D2AA09326B33EED68E95193AA3C92083302` |

다른 버전에서는 플러그인이 시작할 때 명령어 서명을 확인하고, 하나라도 다르면 **게임을 전혀 건드리지 않아요.**

## 글자 대응표

`source/program/hangul_table.inc`에 들어 있어요. 원본 `fontL.tpc`와 한국어 패치의 `fontL.tpc`를 칸 단위로 비교해서 뽑았어요.

- 바뀐 한자 칸 1,711개가 한글 1,286자에 대응해요.
- 한글 425자는 한자 두 개에 중복으로 들어 있어요. 입력한 한글은 카드 텍스트에서 더 많이 쓰이는 쪽 코드로 바꿔요.
- 카드 텍스트에서 두 코드가 모두 쓰이는 글자는 56자예요. 덜 쓰이는 쪽 코드가 들어간 문장(카드 텍스트의 약 1.5%)은 그 글자로 검색하면 빠질 수 있어요. 카드 이름에는 거의 해당이 없어요.
- 사용 빈도는 스팀판 한국어 패치 1.0의 텍스트로 셌어요.

## 설치

1. Actions의 최신 빌드에서 `VGDD2-KoreanKeyboard`를 받아요.
2. 안에 있는 `0100B6F01DAF6000` 폴더를 SD 카드의 `atmosphere/contents/`에 넣어요. 한국어 패치의 `romfs` 폴더와 나란히 `exefs` 폴더가 생기면 돼요.
   - `atmosphere/contents/0100B6F01DAF6000/exefs/subsdk9`
   - `atmosphere/contents/0100B6F01DAF6000/exefs/main.npdm`

## 제거

`atmosphere/contents/0100B6F01DAF6000/exefs` 폴더를 지우면 원래대로 돌아와요. 원본 게임 파일은 건드리지 않아요.

## 주의

- **게임을 업데이트하기 전에는 `exefs` 폴더를 지워 주세요.** 플러그인(subsdk9)은 다른 버전에서 아무것도 바꾸지 않지만, `main.npdm`은 버전과 상관없이 게임 원래 파일 대신 쓰여요.
- `main.npdm`은 원본 게임 파일에 `svcMapProcessMemory`, `svcUnmapProcessMemory` 두 가지만 추가한 버전이에요 (`tools/patch_npdm.py`). exlaunch가 코드 영역을 고칠 때 필요해요.
- 게임이 부팅 중에 멈추거나 오류가 나면 위의 `exefs` 폴더를 지우고, `atmosphere/crash_reports`의 최신 로그를 알려주세요.

## 빌드

`vgdd2-ko-keyboard` 브랜치에 푸시하면 GitHub Actions(`devkitpro/devkita64`)가 빌드해요.

- `build-output`: 빌드 결과(`deploy/`)와 로그예요.
- `VGDD2-KoreanKeyboard`: SD 카드에 넣을 폴더예요. 원본 `main.npdm`(base64)이 `npdm/main.npdm.b64`에 있어야 `main.npdm`까지 들어가요.

## 크레딧

- 코드 주입 프레임워크: [exlaunch](https://github.com/shadowninja108/exlaunch) (shadowninja108)
- 한국어 패치: VGDD2 비공식 한국어 패치 제작자
