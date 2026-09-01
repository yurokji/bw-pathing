# bw-pathing 계획

이어 작업하는 사람(또는 다음 세션)은 이 파일부터 읽으면 됩니다.

## 한 줄

로스트템플에서 드라군 12기가 언덕에 꼬이는 장면을, OpenBW가 실제로 들고 있는 **점 목록·이동 상태**를 화면에 그려 보여 준다.

콘텐츠 목적: 너드 유튜브 / 해설. 원작 화보가 아니라 **엔진이 한 일**이 주인공이다.

## 세 폴더는 합치지 않고 부모만 새로 만들었다

| 경로 | 역할 | Git |
|------|------|-----|
| `C:\Users\yurok\dev\bw-pathing` | 이 프로젝트 루트 | `yurokji/bw-pathing` |
| `bw-pathing/openbw` | 엔진 서브모듈 | `yurokji/openbw` ← fork of OpenBW/openbw, `master` |
| `bw-pathing/bwapi` | BWAPI 서브모듈 | `yurokji/bwapi` ← fork of OpenBW/bwapi, `develop-openbw` |
| `C:\Users\yurok\dev\bwapi-run` | 실행 전용 (MPQ, 맵, ini, 런처 cwd) | **저장소 밖. 커밋 금지** |
| `C:\Users\yurok\dev\openbw` | 예전 작업본 (문서 HTML 초안이 여기 untracked) | 업스트림 클론, 건드리지 않아도 됨 |
| `C:\Users\yurok\dev\bwapi` | 예전 작업본 | 업스트림 클론 |

CMake 방향은 그대로다. `bwapi`가 `openbw`를 `-DOPENBW_DIR=../openbw` 로 가리킨다. `openbw` 안에 `bwapi`를 넣지 않는다.

## 하지 말 것

- `*.mpq`, 공식 `maps/*.scm|scx` 를 GitHub에 올리지 않는다.
- `StarCraft.mpq` / `BroodWar.mpq`(리마스터, 각 ~500MB)는 OpenBW 기본 로더가 안 쓴다. `bwapi-run`에 있어도 되지만 커밋하지 않는다.
- 고해상 인게임 화면을 손대지 않고 화보처럼 쓰지 않는다. 오버레이(화살표, 상태, 다음 점)가 주인공이다.

OpenBW가 찾는 MPQ 이름 (작업 디렉터리):

- `StarDat.mpq`
- `BrooDat.mpq`
- `Patch_rt.mpq`

이미 `C:\Users\yurok\dev\bwapi-run` 에 세 파일과 `maps\(4)Lost Temple.scm`, `bwapi-data\bwapi.ini` 가 있다.

## 엔진이 하는 일 (요약)

자세한 조건·루프·시계는 `docs/path-follow-explained.html` 을 브라우저로 연다. 용어는 그 문서와 같다.

세 층이 분리되어 있다.

1. **명령** — 우클릭 목적지. 도착 여부만 본다.
2. **탐색** — 지금 위치 → 목적지. 먼 길(리전 A*) + 가까운 길(컨투어 A*). 기본은 **땅 + 서 있는 유닛**만. 걸어가는 아군은 없다.
3. **몸** — 다음 점을 향해 한 걸음. 쿵해야 남을 본다.

추종 중에는 우회가 없다. 30프레임마다 “정찰”은 길을 다시 안 짠다.

쿵 이후 (위에서 답이 나면 아래는 안 봄):

1. 목적지 유닛과 이미 겹침 → 도착 처리
2. 목적지에 가면 박은 몸과 겹침 → 도착 처리 또는 땅만 다시 짜기
3. 다음 점은 비어 있음 → 이동 중이면 기다림 / 옆 칸이면 옆걸음 / 없으면 그 한 마리를 넣고 다시 짜기
4. 다음 점도 막힘 → 땅만 다시 짜기
5. 아직 미정 → 마지막 방향이 비슷하면 기다림, 아니면 움직이는 것 전부 넣고 다시 짜기

시계:

- 기다림: 막힘 카운터 25 ≈ 1초 (점 목록 유지)
- 옆걸음 성공 후: 점 목록의 나이 150 ≈ 6.25초일 때만 목록 폐기. **잘 걸어가면 이 시계를 안 본다. 옆걸음 시작 시각이 아니다.**
- 실패 후: 카운터 10→20 ≈ 0.4초, 탐색 **한 번**, 또 실패하면 도착 처리(그 자리에 멈춤)

핵심 코드:

- 디스패치: `openbw/bwgame.h` `execute_movement` (~12085)
- 추종: `movement_UM_FollowPath` (~11465)
- 쿵 분기: `movement_UM_FixCollision` (~11741)
- 점 목록: `path_progress` / `pathfinder_find` (~10729, ~10773)
- 걸어가는 아군 무시: `pathfinder_unit_can_collide_with` (~9406)
- 상태 enum: `openbw/bwenums.h` `movement_states`, `bwapi/bwapi/BWAPI/Source/BW/UnitMovementState.h`

## 시각화 — 다음 구현

게임·키보드 입력은 예전에 `bwapi-run` 에서 이미 동작했다. 그릴 API도 BWAPI에 있다 (`drawLineMap`, `drawBoxMap`, `drawCircleMap`, `drawTextMap`).

부족한 것은 **점 목록을 봇/오버레이가 읽는 통로**다.

| 그릴 것 | 데이터 | 상태 |
|--------|--------|------|
| 충돌 상자 | 위치 + 유닛 크기 | BWAPI에 있음 |
| 목적지 선 | `move_target` | 있음 |
| 상태 이름 | `movement_state` | OpenBW `BW::Unit::movementState()` 있음. 봇 API에 공개 필요 |
| 다음 점, 가까운 점들 | `path->next`, `short_path` | 엔진에만 있음 |
| 먼 리전 중심 | `long_path` | 엔진에만 있음 |
| 막힘 숫자 | `pathing_collision_counter` | 엔진에만 있음 |

권장 순서:

1. `bwapi-run` 에서 로스트템플이 뜨는지 확인. 선택 드라군에 상자+목적지 선만 그려 보기.
2. `bwapi/bwapi/OpenBWData/BW/BWData.h` 에 path 읽기 추가. `unit_t::path` 의 `short_path`, `next`, `long_path`, `creation_frame`, `last_collision_unit`.
3. BWAPI `Unit` 또는 디버그 전용 함수로 노출. 공식 봇 API를 깨지 않으려면 `overlay/` 또는 OpenBWData 디버그 훅이 낫다.
4. 색: 추종 초록, 기다림 보라, 옆걸음 청록, 다시 짜기 주황, 도착 처리 빨강.
5. 가까운 점은 짧은 선, 먼 리전은 흐린 선, 다음 점만 크게.

구현 위치 후보:

- 봇 `onFrame`: 그리기만. 데이터가 공개된 뒤.
- `GameUpdate.cpp` / OpenBW UI (`openbw/ui`): 엔진이 바로 그리기. 공개 API 없이 먼저 검증하기 좋음.

로스트템플 재현: 8시 프로토스 드라군 12기 → 12시 본진 언덕 우클릭.

## 빌드·실행

로컬 런타임은 저장소 밖이다.

```
C:\Users\yurok\dev\bwapi-run\
  StarDat.mpq
  BrooDat.mpq
  Patch_rt.mpq
  maps\(4)Lost Temple.scm
  bwapi-data\bwapi.ini
  bwapi-data\bwapi-human.ini
  BWAPILauncher
```

이 트리에서 빌드한 `BWAPILauncher` 를 그 폴더에 넣고, 그 폴더를 cwd 로 실행한다.

```
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR="%CD%\openbw" -DOPENBW_ENABLE_UI=1
cmake --build bwapi/build --config Release
```

Windows는 SDL2가 UI에 필요하다. `-DOPENBW_ENABLE_UI=0` 이면 헤드리스.

`run-human.sh` 는 Linux/WSL 용. Windows에서는 `bwapi-data\bwapi-human.ini` 를 `BWAPI_CONFIG_INI` 로 주거나, cwd 의 `bwapi-data\bwapi.ini` 를 고친다.

맵 설정 예:

```
map = maps/(4)Lost Temple.scm
auto_menu = SINGLE_PLAYER
race = Protoss
```

## Git 작업 방식

엔진을 고치면 `openbw` 서브모듈에서 커밋·푸시 (`yurokji/openbw`).  
BWAPI를 고치면 `bwapi` 서브모듈에서 커밋·푸시 (`yurokji/bwapi`).  
부모는 서브모듈 포인터 + `overlay/` + `docs/` 만 커밋.

업스트림을 당기려면 각 서브모듈에:

```
git remote add upstream https://github.com/OpenBW/openbw.git   # openbw 쪽
git remote add upstream https://github.com/OpenBW/bwapi.git    # bwapi 쪽
```

## 다음 세션 체크리스트

1. `C:\Users\yurok\dev\bw-pathing` 를 워크스페이스로 연다.
2. `docs/path-follow-explained.html` 로 용어를 맞춘다.
3. `bwapi-run` 으로 한 판이 뜨는지 확인한다.
4. path 읽기 훅부터 붙인다. 그리기는 그 다음이다.

이 부모 저장소를 만든 시점에는 시각화 코드가 아직 없다. 알고리즘 이해와 폴더 결합만 끝났다.
