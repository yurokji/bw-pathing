# bw-pathing 계획

이어 작업하는 사람(또는 다음 세션)은 이 파일부터 읽으면 됩니다.

## 한 줄

로스트템플에서 드라군 12기가 언덕에 꼬이는 장면을, OpenBW가 실제로 들고 있는 **점 목록·이동 상태**를 화면에 그려 보여 준다.

콘텐츠 목적: 너드 유튜브 / 해설. 원작 화보가 아니라 **엔진이 한 일**이 주인공이다.

인게임 마우스·단축키·패킷 표는 [play-ui.md](play-ui.md). 코드 전에 그 맵핑을 검토한다.

## 루트는 `bw-pathing` 하나

`dev` 바로 아래에 흩어져 있던 실행 폴더와 예전 업스트림 클론은 이 루트 안으로 옮겼다. 빌드가 보는 엔진은 `openbw\`, BWAPI는 `bwapi\` 서브모듈이다. `_upstream\` 은 그 포크와 같은 커밋의 업스트림 복제본이고, CMake가 보지 않는다.

| 경로 | 역할 | Git |
|------|------|-----|
| `bw-pathing` | 프로젝트 루트 | `yurokji/bw-pathing` |
| `openbw` | 엔진 서브모듈 | `yurokji/openbw` ← fork of OpenBW/openbw, `master` |
| `bwapi` | BWAPI 서브모듈 | `yurokji/bwapi` ← fork of OpenBW/bwapi, `develop-openbw` |
| `bwapi-run` | 실행 전용 (MPQ, 맵, ini, 런처 cwd) | **gitignore. 커밋 금지** |
| `_upstream/openbw` | 예전 업스트림 클론 | gitignore. 빌드에 안 씀 |
| `_upstream/bwapi` | 예전 업스트림 클론 | gitignore. 빌드에 안 씀 |

CMake 방향은 그대로다. `bwapi`가 `openbw`를 `-DOPENBW_DIR=../openbw` 로 가리킨다. `openbw` 안에 `bwapi`를 넣지 않는다.

## 하지 말 것

- `*.mpq`, 공식 `maps/*.scm|scx` 를 GitHub에 올리지 않는다.
- `StarCraft.mpq` / `BroodWar.mpq`(리마스터, 각 ~500MB)는 OpenBW 기본 로더가 안 쓴다. `bwapi-run`에 있어도 되지만 커밋하지 않는다.
- 고해상 인게임 화면을 손대지 않고 화보처럼 쓰지 않는다. 오버레이(화살표, 상태, 다음 점)가 주인공이다.

OpenBW가 찾는 MPQ 이름 (작업 디렉터리):

- `StarDat.mpq`
- `BrooDat.mpq`
- `Patch_rt.mpq`

이미 `bwapi-run` 에 세 파일과 `maps\(4)Lost Temple.scm`, `bwapi-data\bwapi.ini` 가 있다.

## 엔진이 하는 일 (요약)

자세한 조건·루프·시계는 `docs/path-follow-explained.html` 을 브라우저로 연다. 용어는 그 문서와 같다.

세 층이 분리되어 있다.

1. **명령** — 우클릭 목적지. 도착 여부만 본다.
2. **탐색** — 지금 위치 → 목적지. 먼 길(리전 A*) + 가까운 길(컨투어 A*). 기본은 **땅 + 서 있는 유닛**만. 걸어가는 아군은 없다.
3. **몸** — 다음 점을 향해 한 걸음. 쿵해야 남을 본다. 이 층만 follow 모드로 교체한다 (아래 Follow 절). 탐색은 그대로다.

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

## Follow 모드 — 몸만 교체

탐색(리전 A* + 컨투어 A*)은 원작. `short_path` 추종과 로컬 충돌만 모드로 바꾼다. 기본·유튜브 베이스라인은 **Original** (id 2). 규격: `docs/superpowers/specs/2026-09-04-follow-modes-design.md`. 인게임 키·HUD는 `overlay/README.md`.

UI C: 전역 기본 + 선택 오버라이드.

- **F6** — `0 orig` (원작, 대기 25) / `1 go` (같은 길, 대기 3 + 옆걸음 우선). Straight 없음.
- **Shift+F6** (또는 HUD 클릭) — 선택 유닛에 현재 전역을 적용.
- 우클릭·공격이동 명령을 낼 때 전역을 상속. 그 뒤 유닛은 그 모드를 유지. 전역만 바꾸면 이미 걷는 유닛은 안 바뀐다. 한 번도 안 지정한 유닛은 Original.
- 경로 오버레이에 모드별 색 뱃지 (`follow_mode_color`). 상태 팔레트(Follow 초록 등)와 별개.

모드 (id = 메뉴 순서, dumb → smart):

| Id | 이름 | 파일 | 동작 |
|---|---|---|---|
| 0 | Straight | `overlay/follow/follow_straight.h` | 폴리라인 무시. `move_target`으로만. wait/slide 없음 |
| 1 | Waypoint | `overlay/follow/follow_waypoint.h` | `short_path` 다음 점. wait/slide 없음 |
| 2 | Original | `overlay/follow/follow_original.h` | 원작 `UM_FollowPath` / `UM_FixCollision`. **기본값**. 재구현 금지 |
| 3 | OriginalSkip | 같은 original + `follow_common` skip | Original, 도착 반경보다 가까운 점은 스킵 |
| 4 | Carrot | `overlay/follow/follow_carrot.h` | 폴리라인 순수 추종. 충돌 FSM은 원작 |
| 5 | OriginalBlockMovers | original 파일 | Original. 다음 칸을 고를 때 걸어가는 아군도 막힘 (로컬만) |
| 6 | Separate | `overlay/follow/follow_separate.h` | 폴리라인 seek + Reynolds 분리 |
| 7 | RVO | `overlay/follow/follow_rvo.h` | Reciprocal VO. `follow_vo.h` 공유 |
| 8 | ORCA | `overlay/follow/follow_orca.h` | ORCA LP 한 스텝. `follow_vo.h` 공유 |

디스패치는 `overlay/follow/follow_dispatch.h` 한곳. Original은 `FollowActOriginal`로 기존 `execute_movement` FollowPath를 탄다.

테스트는 이원. 섞지 않는다.

| 바이너리 | 소스 | 하는 일 |
|----------|------|---------|
| `PathOverlayTests` | `overlay/tests/test_follow.cpp` 등 | 정확성. 시계 없음. 루프를 재지 않는다 |
| `FollowPerfTests` | `overlay/tests/test_follow_perf.cpp` | 성능만. 기본 테스트에 안 넣음. `mode, agents, ns/step`. env `FOLLOW_PERF=1` 또는 이 타깃 |

`overlay/build/FollowPerfTests.exe` 는 PathOverlayTests와 같이 돌리지 않는다.

## 시각화 — 구현됨 (T2–T4). T5가 빌드·런처를 확인함

점 목록은 OpenBW UI가 `unit_t::path`를 직접 그린다 (`play_draw_path_overlay`). `BW::Unit` 스냅샷 접근자도 OpenBWData에 있다. 공식 `UnitInterface` 가상함수는 추가하지 않았다.

| 그릴 것 | 데이터 | 상태 |
|--------|--------|------|
| 충돌 상자 | 위치 + 유닛 크기 | OpenBW UI, 상태 색 |
| 목적지 선 | `move_target` | 점선 + 끝 X |
| 상태 이름 | `movement_state` | 말풍선 한글 캡션. Windows `나눔고딕` TTF (`overlay/play_ttf.h`). 5x7은 한글 없음 |
| 다음 점, 가까운 점들 | `path->next`, `short_path` | 구간 선, 다음 점 큰 원+화살, S/E |
| 먼 리전 중심 | `long_path` | 흐린 다이아몬드 |
| 막힘 숫자 | `pathing_collision_counter` | 상자 옆 |
| 이전 경로 | `creation_frame` 스냅샷 | 회색 점선. 키 `O` 토글 |

로스트템플 재현: 8시 프로토스 드라군 12기 → 12시 본진 언덕 우클릭. 선택해야 경로가 보인다.

## 빌드·실행

로컬 런타임은 루트의 `bwapi-run` 이다. git에는 넣지 않는다.

```
bwapi-run\
  StarDat.mpq
  BrooDat.mpq
  Patch_rt.mpq
  maps\(4)Lost Temple.scm
  bwapi-data\bwapi.ini          (LAN 봇용, 건드리지 말 것)
  bwapi-data\bwapi-human.ini    (Linux/WSL)
  bwapi-data\bwapi-overlay.ini  (Windows 휴먼 플레이, 저장소 밖)
  BWAPILauncher                 (Linux ELF, Windows에서 실행 안 됨)
  BWAPILauncher.exe             (MinGW PE — 이걸 씀)
  libBWAPI.dll
  libOpenBWData.dll
  bwapi-data\AI\PathOverlay.dll
```

빌드 (PATH에 `C:\msys64\mingw64\bin` 필요, SDL2 포함):

```
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR="%CD%\openbw" -DOPENBW_ENABLE_UI=1 -G Ninja
cmake --build bwapi/build --config Release
```

Windows 실행 (cwd = `bwapi-run`). `enemy_count = 0` 이면 상대가 없어 밀리 승리가 바로 나고 창이 닫힌다.

```
copy bwapi\build\bin\BWAPILauncher.exe bwapi-run\
copy bwapi\build\bin\libBWAPI.dll bwapi-run\
copy bwapi\build\bin\libOpenBWData.dll bwapi-run\
:: PathOverlay.dll 은 빌드 POST_BUILD 가 bwapi-run\bwapi-data\AI 로 복사

set PATH=C:\msys64\mingw64\bin;%PATH%
set OPENBW_MPQ_PATH=%CD%\bwapi-run
set BWAPI_CONFIG_INI=%CD%\bwapi-run\bwapi-data\bwapi-overlay.ini
cd /d bwapi-run
BWAPILauncher.exe
```

ini 키는 `overlay/bwapi-overlay.ini.example` (`ai = PathOverlay.dll`, Lost Temple, Protoss, `enemy_count = 1`).

시나리오 (빌드오더 생략): `.\run-lost-temple.cmd --scenario 8to12`

8시에 가까운 스타트(로스트템플 4스타트면 서쪽)에 넥서스·프로브 + 파일런 8·게이트 3·드라군 24. 상대 없음. 이동은 직접 우클릭. F9 = 미네랄/가스/서플라이 무제한 토글 (기본 꺼짐).

`run-human.sh` 는 Linux/WSL 용.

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

시나리오 실행: 저장소 루트에서 `.\run-lost-temple.cmd --scenario 8to12` (서쪽 스타트, 상대 없음, F9 치트 기본 꺼짐). 기본 `.\run-lost-temple.cmd` 는 그대로.

T5(2026-09-01)에서 확인한 것 — 자세한 증거는 `docs/superpowers/t5-report.md`.

이미 동작 (코드 + 테스트 + Windows에서 로스트템플 창):

- `overlay/build/PathOverlayTests.exe` / `bwapi/build/bin/PathOverlayTests.exe` 전부 통과
- 성능은 `overlay/build/FollowPerfTests.exe` (PathOverlayTests에 링크하지 않음)
- Release + `OPENBW_ENABLE_UI=1`: `PathOverlay.dll`, `libOpenBWData.dll`(SDL2), `BWAPILauncher.exe`
- 선택 0x09, 우클릭 0x14, A/S/M/H/P, 그룹 0x13, 생산 0x1F, 경로 오버레이(범례·키 O)
- HUD: 미네랄/가스/인구, 빈 3×3 카드, 미니맵
- 창 제목 `OpenBW`, 정글 로스트템플, 프로토스 시작 자원 K:50

손으로 아직 안 확인 (다음 세션에서 창을 잡고):

1. 드라군 박스 선택 → 우클릭 이동이 실제로 걷는가
2. 언덕 꼬임 + 경로 선/말풍선/이전 경로 회색 점선
3. 게이트웨이 D 드라군, Ctrl+1 그룹

아직 없음 (play-ui.md 대비):

- 마법 타겟은 대부분 Move로 나감 (Rally 제외). 리서치/업글/모프/라바 선택 패킷 없음
- 캐리어/리버는 표가 Train이라 0x1F (0x27 아님)
- Idle Esc 건설/생산 취소, F2–F4, Space, Tab, 초상 그리드, 큐 클릭 취소
- Addon/Land/Load/Unload/Gather/Repair 실주문

Windows 런처는 `BWAPILauncher.exe`(PE). 폴더의 `BWAPILauncher`는 Linux ELF. MPQ는 커밋하지 않는다.
